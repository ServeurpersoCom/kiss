// mcp.cpp: the MCP servers as each is asked: the era of a server, the tool
// list page by page, and a call, each answer read as JSON or as the event of
// its id in a stream of events
//
// A server that answers server/discover with the 2026-07-28 era speaks it:
// every request carries the envelope in _meta and the headers of that era,
// a call that asks the user comes again with what they answered, and a call
// names the partial results it takes while the tool runs. Any
// other server answers the initialize handshake of the 2025 era, its session
// id carried by every request after it.

#include "lib/mcp.h"

#include "engine/keychain.h"
#include "engine/run.h"
#include "engine/text.h"
#include "lib/log.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <iterator>
#include <map>
#include <mutex>

static const char * const PROTOCOL_VERSION = "2025-06-18";
static const char * const MODERN_VERSION   = "2026-07-28";
// the name this client gives of itself
static const char * const CLIENT_NAME      = "kiss";

// the first status of an answer that did not go
static const int HTTP_REFUSED = 300;

// the number of every request, one at a time on its own exchange: the answer
// to it bears that number
static const uint64_t REQUEST_ID = 1;

// whether a message a server sent answers the request of the exchange
static bool answers(yyjson_val * root) {
    yyjson_val * id = yyjson_obj_get(root, "id");
    return yyjson_is_uint(id) && yyjson_get_uint(id) == REQUEST_ID;
}

// the token of the partial results of the last call
static std::atomic<uint64_t> g_partials{ 0 };

// the session of each server, by its name
static std::mutex                         g_mutex;
static std::map<std::string, mcp_session> g_sessions;
// the last time each server was asked, by its name, every ask numbered: what
// one asked before answers late, named otherwise or the same, neither
// replaces nor closes the session of the one asked last
static std::map<std::string, uint64_t>    g_last;
static uint64_t                           g_asks = 0;

// a server that does not answer at all, as a request that reached it would
struct unreached : api_error {
    using api_error::api_error;
};

// the headers of a request of a session after its handshake: those of the
// 2026-07-28 era, the tool a call names included, or the session id and the
// version of the 2025 era
static api_headers era_headers(const mcp_session & s, const std::string & method, const std::string & name) {
    if (s.modern) {
        api_headers h{
            { MCP_VERSION_HEADER, MODERN_VERSION },
            { MCP_METHOD_HEADER,  method         }
        };
        if (!name.empty()) {
            h.emplace(MCP_NAME_HEADER, name);
        }
        return h;
    }
    if (s.id.empty()) {
        return {};
    }
    return {
        { MCP_SESSION_HEADER, s.id             },
        { MCP_VERSION_HEADER, PROTOCOL_VERSION }
    };
}

// the server awaits the answer to an exchange: a POST of a body to its url,
// with the headers of its item, then those of its era
static void post(mcp_asked & m, mcp_state awaited, const std::string & body, const api_headers & era) {
    mcp_exchange & x = m.exchange;
    x                = {};
    x.sent.method    = "POST";
    x.sent.url       = m.server.url;
    x.sent.headers   = remote_carried(m.server);
    x.sent.headers.emplace(TYPE_HEADER, JSON_TYPE);
    x.sent.headers.emplace("Accept", std::string(JSON_TYPE) + ", " + EVENTS_TYPE);
    x.sent.headers.insert(era.begin(), era.end());
    x.sent.body    = body;
    x.sent.timeout = awaited == MCP_CALLING ? m.server.timeout : std::min(m.server.timeout, LISTING_TIMEOUT);
    m.state        = awaited;
}

// the server awaits the answer to a JSON-RPC request, its params an object,
// the envelope of the 2026-07-28 era in their _meta when the session speaks
// it: the version, the client, the forms it shows and the partial results it
// takes
static void request(mcp_asked &         m,
                    mcp_state           awaited,
                    const std::string & method,
                    const std::string & params,
                    const std::string & name = "") {
    const json_mut   doc  = json_new();
    yyjson_mut_val * root = yyjson_mut_obj(doc.get());
    yyjson_mut_doc_set_root(doc.get(), root);
    yyjson_mut_obj_add_str(doc.get(), root, "jsonrpc", "2.0");
    yyjson_mut_obj_add_uint(doc.get(), root, "id", REQUEST_ID);
    json_put(doc.get(), root, "method", method);
    yyjson_mut_val * p = json_value(doc.get(), params);
    yyjson_mut_obj_add_val(doc.get(), root, "params", p);
    if (m.session.modern) {
        const std::string version = engine_version();
        yyjson_mut_val *  held    = yyjson_mut_obj_get(p, "_meta");
        yyjson_mut_val *  meta    = held ? held : yyjson_mut_obj_add_obj(doc.get(), p, "_meta");
        yyjson_mut_obj_add_str(doc.get(), meta, MCP_VERSION_META, MODERN_VERSION);
        yyjson_mut_val * info = yyjson_mut_obj_add_obj(doc.get(), meta, MCP_CLIENT_META);
        yyjson_mut_obj_add_str(doc.get(), info, "name", CLIENT_NAME);
        json_put(doc.get(), info, "version", version);
        yyjson_mut_val * caps = yyjson_mut_obj_add_obj(doc.get(), meta, MCP_CAPABILITIES_META);
        yyjson_mut_obj_add_obj(doc.get(), yyjson_mut_obj_add_obj(doc.get(), caps, "elicitation"), MCP_FORM_MODE);
        yyjson_mut_obj_add_obj(doc.get(), caps, MCP_PARTIAL_RESULTS);
    }
    post(m, awaited, json_write(doc), era_headers(m.session, method, name));
}

// the answer of the exchange that ended, none to a notification the server
// took; throws why it holds none
static json_doc answer(const mcp_asked & m, const std::string & unanswered) {
    const mcp_exchange & x   = m.exchange;
    const std::string &  url = m.server.url;
    if (x.status == 0) {
        throw unreached(url + " does not answer: " + unanswered);
    }
    if (x.notification && x.status < HTTP_REFUSED) {
        return nullptr;
    }
    // a status that refuses holds no result, whatever its body says
    if (x.status >= HTTP_REFUSED) {
        const std::string why = url + " answers " + std::to_string(x.status);
        throw api_error(why + " " + trim(x.all), "", why);
    }
    if (x.found) {
        return x.found;
    }
    json_doc d = json_read(x.all);
    if (!d) {
        throw api_error(url + " sent an answer that does not read");
    }
    return d;
}

// the result of the request that ended, by its method; throws the error the
// server answers, and an answer that holds no result of that request, an
// object under its number, as no call went well that told nothing of it
static json_doc result(const mcp_asked & m, const std::string & method, const std::string & unanswered) {
    json_doc     d    = answer(m, unanswered);
    yyjson_val * root = yyjson_doc_get_root(d.get());
    yyjson_val * err  = yyjson_obj_get(root, "error");
    if (err) {
        yyjson_val *      message = yyjson_obj_get(err, "message");
        const std::string why     = m.server.url + " " + method + ": error";
        throw api_error(yyjson_is_str(message) ? m.server.url + " " + method + ": " + yyjson_get_str(message) : why, "",
                        why);
    }
    if (!answers(root) || !yyjson_is_obj(yyjson_obj_get(root, "result"))) {
        throw api_error(m.server.url + " " + method + ": answers no result of the request");
    }
    return d;
}

// what a server says of itself in the result that opens its session, as JSON,
// nothing when it says nothing
static std::string says(yyjson_val * opened) {
    yyjson_val * info = yyjson_obj_get(opened, "serverInfo");
    return info ? json_write(info) : "";
}

// whether a server speaks the 2026-07-28 era: its answer to server/discover
// offers it, with what the server says of itself; a server that answers
// anything else, or an error, speaks the 2025 era, while one that does not
// answer at all is not reached
static bool speaks_modern(mcp_asked & m, const std::string & unanswered) {
    json_doc d;
    try {
        d = result(m, "server/discover", unanswered);
    } catch (const unreached &) {
        throw;
    } catch (const std::exception &) {
        return false;
    }
    yyjson_val * discovered = yyjson_obj_get(yyjson_doc_get_root(d.get()), "result");
    size_t       i, n;
    yyjson_val * v;
    yyjson_arr_foreach(yyjson_obj_get(discovered, "supportedVersions"), i, n, v) {
        if (yyjson_is_str(v) && std::string(yyjson_get_str(v)) == MODERN_VERSION) {
            m.session.says = says(discovered);
            return true;
        }
    }
    return false;
}

// the server is asked the page of its tool list its cursor names
static void list(mcp_asked & m) {
    request(m, MCP_LISTING, "tools/list", m.cursor.empty() ? JSON_OBJECT : "{\"cursor\":" + m.cursor + "}");
}

// the server is asked the call: the tool, its arguments, the token of its
// partial results in the 2026-07-28 era, and once the user answered what the
// server asked them, their responses with the state it gave
static void call(mcp_asked & m) {
    const json_mut   doc  = json_new();
    yyjson_mut_val * root = yyjson_mut_obj(doc.get());
    yyjson_mut_doc_set_root(doc.get(), root);
    json_put(doc.get(), root, "name", m.name);
    const json_doc parsed = json_read(m.args);
    yyjson_mut_obj_add_val(
        doc.get(), root, "arguments",
        parsed ? yyjson_val_mut_copy(doc.get(), yyjson_doc_get_root(parsed.get())) : yyjson_mut_obj(doc.get()));
    if (m.session.modern) {
        yyjson_mut_obj_add_uint(doc.get(), yyjson_mut_obj_add_obj(doc.get(), root, "_meta"), MCP_PARTIAL_TOKEN,
                                m.token);
    }
    if (!m.responses.empty()) {
        yyjson_mut_val * responses = yyjson_mut_obj_add_obj(doc.get(), root, "inputResponses");
        for (const auto & r : m.responses) {
            yyjson_mut_obj_add(responses, yyjson_mut_strncpy(doc.get(), r.first.data(), r.first.size()),
                               json_value(doc.get(), r.second));
        }
    }
    if (!m.held.empty()) {
        yyjson_mut_obj_add_val(doc.get(), root, "requestState", json_value(doc.get(), m.held));
    }
    request(m, MCP_CALLING, "tools/call", json_write(doc), m.name);
}

// the session stands: the call goes, or the request read as it is, or the
// tools of the server are there
static void opened(mcp_asked & m) {
    if (m.calls) {
        call(m);
        return;
    }
    if (!m.method.empty()) {
        request(m, MCP_READING, m.method, JSON_OBJECT);
        return;
    }
    m.tools = m.session.tools;
    m.state = MCP_DONE;
}

// the session of the server, when it stands as the server is named now; else
// one opens, the server first asked which era it speaks, as that era asks
static void start(mcp_asked & m) {
    const std::string signature = remote_signature(m.server);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_last[m.server.name] = m.asked = ++g_asks;
        const auto it                   = g_sessions.find(m.server.name);
        if (it != g_sessions.end() && it->second.open && it->second.signature == signature) {
            m.session = it->second;
            opened(m);
            return;
        }
    }
    m.session = { signature, true, true, "", "", {} };
    request(m, MCP_DISCOVERING, "server/discover", JSON_OBJECT);
}

// the session of a server stops standing, its tools kept, with why it did not
// open or list, a call or a request that fails telling nothing of that
static void drop(const mcp_asked & m, const std::string & why) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_last[m.server.name] != m.asked) {
        return;
    }
    mcp_session & held = g_sessions[m.server.name];
    if (held.signature != m.session.signature) {
        held           = {};
        held.signature = m.session.signature;
    }
    held.open = false;
    if (m.state != MCP_CALLING && m.state != MCP_READING) {
        held.why = why;
    }
}

// between the server and its tool in the item that sets the tool:
// exa/web_search_exa
static const char * const TOOL_SEPARATOR   = "/";
// between the server and its tool in the name the model sees a tool by once
// one before holds its own: exa_search
static const char * const SERVED_SEPARATOR = "_";

std::string mcp_item(const std::string & server, const std::string & name) {
    return server + TOOL_SEPARATOR + name;
}

std::string mcp_prefixed(const std::string & server, const std::string & name) {
    return server + SERVED_SEPARATOR + name;
}

std::string mcp_unique(std::set<std::string> & taken, const std::string & server, const std::string & name) {
    const std::string served = taken.count(name) ? mcp_prefixed(server, name) : name;
    const bool        valid  = !served.empty() && served.size() <= TOOL_NAME_MAX &&
                       std::all_of(served.begin(), served.end(),
                                   [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; });
    return valid && taken.insert(served).second ? served : "";
}

engine_group mcp_group(const std::string & server, const std::vector<mcp_tool> & tools, const std::string & error) {
    engine_group g{ "mcp " + server, {}, error };
    for (const mcp_tool & t : tools) {
        g.names.push_back(mcp_item(server, t.name));
    }
    return g;
}

std::string mcp_left_out(const std::string & server, const std::string & name) {
    return "tool " + name + " left out, " + mcp_prefixed(server, name) + " is taken or no tool name";
}

void mcp_forget(const words_t & named) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto it = g_sessions.begin(); it != g_sessions.end();) {
        it = std::find(named.begin(), named.end(), it->first) == named.end() ? g_sessions.erase(it) : std::next(it);
    }
    for (auto it = g_last.begin(); it != g_last.end();) {
        it = std::find(named.begin(), named.end(), it->first) == named.end() ? g_last.erase(it) : std::next(it);
    }
}

// the session KiSS remembers of a server while its url, key and headers stay
static std::optional<mcp_session> remembered(const remote & r) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = g_sessions.find(r.name);
    return it != g_sessions.end() && it->second.signature == remote_signature(r) ? std::optional(it->second) :
                                                                                   std::nullopt;
}

std::vector<mcp_tool> mcp_kept(const remote & r) {
    return remembered(r).value_or(mcp_session{}).tools;
}

std::string mcp_said(const remote & r) {
    return remembered(r).value_or(mcp_session{}).says;
}

std::optional<std::string> mcp_why(const remote & r) {
    const auto held = remembered(r);
    return held ? std::optional(held->why) : std::nullopt;
}

std::vector<engine_group> mcp_known(const engine_reader & config) {
    std::vector<engine_group> out;
    for (const std::string & name : config.names("mcp")) {
        const remote r = remote_of(config, "mcp", name, BEARER);
        engine_group g = mcp_group(name, mcp_kept(r), mcp_why(r).value_or(ENGINE_UNASKED));
        // the tools set stand under their server until it lists its own
        for (const std::string & item : !g.error.empty() && g.names.empty() ? config.names("tools") : words_t{}) {
            if (starts_with(item, mcp_item(name, ""))) {
                g.names.push_back(item);
            }
        }
        out.push_back(g);
    }
    return out;
}

// why KiSS does not answer an input a server asks for, empty when it does: a
// form whose fields are text or yes
static std::string unanswerable(yyjson_val * input) {
    yyjson_val *      params = yyjson_obj_get(input, "params");
    const std::string method = json_text(yyjson_obj_get(input, "method"));
    const std::string mode   = json_text(yyjson_obj_get(params, "mode"));
    if (method != MCP_ELICITATION || (!mode.empty() && mode != MCP_FORM_MODE)) {
        return "asks for " + method + " " + mode + ", which KiSS does not answer";
    }
    yyjson_val * fields = yyjson_obj_get(yyjson_obj_get(params, "requestedSchema"), "properties");
    if (!yyjson_obj_size(fields)) {
        return "asks for a form with no field";
    }
    size_t       i, n;
    yyjson_val * key;
    yyjson_val * field;
    yyjson_obj_foreach(fields, i, n, key, field) {
        const std::string type = json_text(yyjson_obj_get(field, "type"));
        if (type != MCP_TEXT_FIELD && type != MCP_YES_FIELD) {
            return std::string("asks for ") + yyjson_get_str(key) + ", a field KiSS does not answer: only text or yes";
        }
    }
    return "";
}

// the page of the tool list the server answered: its tools, then the next
// page while it names one, else the session opened is kept; an answer that
// holds no list, a tool that is no object with its name, or a next page a
// string does not name or that it named before, is none, as whatever answers
// there is no MCP server
static void listed(mcp_asked & m, yyjson_val * page) {
    yyjson_val * tools = yyjson_obj_get(page, "tools");
    yyjson_val * next  = yyjson_obj_get(page, "nextCursor");
    if (!yyjson_is_arr(tools)) {
        throw api_error(m.server.url + " tools/list: answers no list of tools");
    }
    if (next && !yyjson_is_str(next) && !yyjson_is_null(next)) {
        throw api_error(m.server.url + " tools/list: names its next page by no string");
    }
    size_t       i, n;
    yyjson_val * t;
    yyjson_arr_foreach(tools, i, n, t) {
        if (json_text(yyjson_obj_get(t, "name")).empty()) {
            throw api_error(m.server.url + " tools/list: lists a tool with no name");
        }
        yyjson_val * schema = yyjson_obj_get(t, "inputSchema");
        m.session.tools.push_back({ m.server.name,
                                    json_text(yyjson_obj_get(t, "name")),
                                    json_text(yyjson_obj_get(t, "description")),
                                    schema ? json_write(schema) : JSON_OBJECT,
                                    {},
                                    {} });
    }
    if (yyjson_is_str(next)) {
        m.cursor = json_write(next);
        // a page named twice would be asked without end
        if (!m.pages.insert(m.cursor).second) {
            throw api_error(m.server.url + " tools/list: names again a page it gave");
        }
        list(m);
        return;
    }
    log_info("MCP", "Server %s serves %zu tools in the %s era", m.server.name.c_str(), m.session.tools.size(),
             m.session.modern ? MODERN_VERSION : PROTOCOL_VERSION);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_last[m.server.name] == m.asked) {
            g_sessions[m.server.name] = m.session;
        }
    }
    opened(m);
}

// what the server answered the call: the inputs it asks the user for first,
// each one KiSS answers, with the state it wants back, or its text, its
// images and its error flag
static void called(mcp_asked & m, yyjson_val * answered) {
    if (json_text(yyjson_obj_get(answered, "resultType")) == "input_required") {
        yyjson_val * inputs = yyjson_obj_get(answered, "inputRequests");
        if (!yyjson_obj_size(inputs)) {
            throw api_error(m.server.url + " asks for input and names none");
        }
        m.inputs.clear();
        m.responses.clear();
        size_t       i, n;
        yyjson_val * key;
        yyjson_val * input;
        yyjson_obj_foreach(inputs, i, n, key, input) {
            const std::string why = unanswerable(input);
            if (!why.empty()) {
                throw api_error(m.server.url + " " + why);
            }
            m.inputs.emplace_back(json_text(key), json_write(input));
        }
        yyjson_val * state = yyjson_obj_get(answered, "requestState");
        m.held             = state ? json_write(state) : "";
        m.state            = MCP_ASKING;
        return;
    }
    // a result tells what the call gave in its content, a list, empty or not
    yyjson_val * content = yyjson_obj_get(answered, "content");
    if (!yyjson_is_arr(content)) {
        throw api_error(m.server.url + " tools/call: answers no content");
    }
    m.outcome.ok = !yyjson_is_true(yyjson_obj_get(answered, "isError"));
    size_t       i, n;
    yyjson_val * part;
    yyjson_arr_foreach(content, i, n, part) {
        const std::string type = json_text(yyjson_obj_get(part, "type"));
        if (type == "text") {
            m.outcome.text += (m.outcome.text.empty() ? "" : "\n") + json_text(yyjson_obj_get(part, "text"));
        } else if (type == "image") {
            m.outcome.images.push_back(
                { json_text(yyjson_obj_get(part, "mimeType")), json_text(yyjson_obj_get(part, "data")) });
        }
    }
    m.state = MCP_DONE;
}

// what the exchange that ended leads to, by what the server awaited
static void follow(mcp_asked & m, const std::string & unanswered) {
    switch (m.state) {
        case MCP_DISCOVERING:
            m.session.modern = speaks_modern(m, unanswered);
            if (m.session.modern) {
                list(m);
                break;
            }
            request(m, MCP_INITIALIZING, "initialize",
                    std::string("{\"protocolVersion\":\"") + PROTOCOL_VERSION +
                        "\",\"capabilities\":{},\"clientInfo\":{\"name\":\"" + CLIENT_NAME + "\",\"version\":\"" +
                        engine_version() + "\"}}");
            break;
        case MCP_INITIALIZING:
            {
                const json_doc d = result(m, "initialize", unanswered);
                m.session.says   = says(yyjson_obj_get(yyjson_doc_get_root(d.get()), "result"));
                m.session.id     = m.exchange.given;
            }
            post(m, MCP_INITIALIZED, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}",
                 era_headers(m.session, "", ""));
            m.exchange.notification = true;
            break;
        case MCP_INITIALIZED:
            answer(m, unanswered);
            list(m);
            break;
        case MCP_LISTING:
            {
                const json_doc d = result(m, "tools/list", unanswered);
                listed(m, yyjson_obj_get(yyjson_doc_get_root(d.get()), "result"));
                break;
            }
        case MCP_CALLING:
            {
                const json_doc d = result(m, "tools/call", unanswered);
                called(m, yyjson_obj_get(yyjson_doc_get_root(d.get()), "result"));
                break;
            }
        case MCP_READING:
            {
                const json_doc d = result(m, m.method, unanswered);
                m.result         = json_write(yyjson_obj_get(yyjson_doc_get_root(d.get()), "result"));
                m.state          = MCP_DONE;
                break;
            }
        default:
            break;
    }
}

mcp_asked mcp_ask(const remote & r) {
    mcp_asked m;
    m.server = r;
    start(m);
    return m;
}

mcp_asked mcp_list(const remote & r) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto                  it = g_sessions.find(r.name);
        if (it != g_sessions.end()) {
            it->second.open = false;
        }
    }
    return mcp_ask(r);
}

mcp_asked mcp_ask(const remote & r, const std::string & name, const std::string & args) {
    mcp_asked m;
    m.server = r;
    m.calls  = true;
    m.name   = name;
    m.args   = args;
    m.token  = ++g_partials;
    start(m);
    return m;
}

mcp_asked mcp_read(const remote & r, const std::string & method) {
    mcp_asked m;
    m.server = r;
    m.method = method;
    start(m);
    return m;
}

bool mcp_head(mcp_asked & m, int status, const std::string &, const api_headers & headers) {
    mcp_exchange & x = m.exchange;
    x.status         = status;
    x.given          = api_header(headers, MCP_SESSION_HEADER);
    x.streamed       = starts_with(lower(api_header(headers, TYPE_HEADER)), EVENTS_TYPE);
    return !(x.notification && status < HTTP_REFUSED);
}

// a notification a stream gives before the answer: the text blocks of a
// partial result of the call, when it names the token of the call
static void heard(const mcp_asked & m, const std::string & method, yyjson_val * params, const tool_partial & partial) {
    yyjson_val * named = yyjson_obj_get(params, MCP_PARTIAL_TOKEN);
    if (!partial || method != MCP_PARTIAL_RESULT || !yyjson_is_uint(named) || yyjson_get_uint(named) != m.token) {
        return;
    }
    size_t       i, n;
    yyjson_val * part;
    yyjson_arr_foreach(yyjson_obj_get(params, "content"), i, n, part) {
        if (json_text(yyjson_obj_get(part, "type")) == "text") {
            partial(json_text(yyjson_obj_get(part, "text")));
        }
    }
}

bool mcp_piece(mcp_asked & m, const char * piece, size_t n, const tool_partial & partial) {
    mcp_exchange & x = m.exchange;
    if (!x.streamed) {
        x.all.append(piece, n);
        return true;
    }
    return x.events.feed(piece, n, [&](const std::string & event) {
        json_doc     d      = json_read(event);
        yyjson_val * root   = d ? yyjson_doc_get_root(d.get()) : nullptr;
        yyjson_val * method = yyjson_obj_get(root, "method");
        if (answers(root) && (yyjson_obj_get(root, "result") || yyjson_obj_get(root, "error"))) {
            x.found = d;
        } else if (m.state == MCP_CALLING && yyjson_is_str(method) && !yyjson_obj_get(root, "id")) {
            heard(m, yyjson_get_str(method), yyjson_obj_get(root, "params"), partial);
        }
        return !x.found;
    });
}

void mcp_end(mcp_asked & m, const std::string & unanswered) {
    try {
        follow(m, unanswered);
    } catch (const std::exception & e) {
        drop(m, e.what());
        m.state = MCP_DONE;
        throw;
    }
}

const std::string & mcp_input(const mcp_asked & m) {
    return m.inputs[m.responses.size()].second;
}

void mcp_answered(mcp_asked & m, const std::string & response) {
    m.responses.emplace_back(m.inputs[m.responses.size()].first, response);
    if (m.responses.size() == m.inputs.size()) {
        call(m);
    }
}
