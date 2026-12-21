// mcp.cpp: the laws of the client of the MCP servers, run as the build ends
// against servers of the test: a server of the 2025 era gets the session it
// opens, its id and the version of the protocol on every request, the tool
// list comes page by page, a stream of events reads whatever its line ends,
// a call gives its text, its images and its error flag; a server of the
// 2026-07-28 era gets its envelope and headers, and a call it asks the user
// about comes again with their response, unless KiSS answers no such input;
// a server that answers what does not read serves nothing; a server that
// fails keeps the tools it listed last, each call failing

#include "httplib.h"
#include "lib/api.h"
#include "tests/laws.h"
#include "yyjson.h"

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// what the server of the test saw: the session id and protocol version of
// every request after the handshake, and the arguments of the last call
static bool              g_session = true;
// whether the server of the 2025 era fails every request
static bool              g_gone    = false;
static std::string       g_args;
// the gated server reached its list, and the law lets it answer
static std::atomic<bool> g_gated{ false };
static std::atomic<bool> g_gate{ false };
// the server listed twice was asked its first list, and the law lets it answer
static std::atomic<bool> g_twice{ false };
static std::atomic<bool> g_again{ false };
// whether every request of the 2026-07-28 era carried its envelope and headers
static bool              g_modern = true;

// an answer as one event, its lines ending in CR LF
static std::string event(const std::string & json) {
    return "event: message\r\ndata: " + json + "\r\n\r\n";
}

// what the user answers an input a server asks for before a call goes on
using mcp_answer = std::function<std::string(const std::string & input)>;

// a call of a tool driven as a host drives it, until it is done: each
// exchange it awaits sent, the user answering each input it asks them, the
// partial results it gives taken as they come; throws why it fails
static mcp_outcome mcp_call(const remote &       r,
                            const std::string &  name,
                            const std::string &  args,
                            api_stop &           stop,
                            const mcp_answer &   answer,
                            const tool_partial & partial) {
    mcp_asked m = mcp_ask(r, name, args);
    while (m.state != MCP_DONE) {
        if (m.state == MCP_ASKING) {
            mcp_answered(m, answer(mcp_input(m)));
            continue;
        }
        mcp_end(m, api_send(
                       m.exchange.sent, stop,
                       [&](int status, const std::string & said, const api_headers & headers) {
                           return mcp_head(m, status, said, headers);
                       },
                       [&](const char * piece, size_t n) { return mcp_piece(m, piece, n, partial); }));
    }
    return m.outcome;
}

int main() {
    laws_of("mcp_test");
    httplib::Server server;
    server.Post("/mcp", [](const httplib::Request & req, httplib::Response & res) {
        if (g_gone) {
            res.status = 503;
            return;
        }
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        yyjson_val *                      root   = yyjson_doc_get_root(doc.get());
        const std::string                 method = yyjson_get_str(yyjson_obj_get(root, "method"));
        if (method == "server/discover") {
            res.set_content(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"error\":{\"code\":-32601,\"message\":\"no such "
                "method\"}}",
                "application/json");
            return;
        }
        if (method == "initialize") {
            res.set_header("Mcp-Session-Id", "s1");
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"protocolVersion\":\"2025-06-18\"}}",
                            "application/json");
            return;
        }
        g_session = g_session && req.get_header_value("Mcp-Session-Id") == "s1" &&
                    req.get_header_value("MCP-Protocol-Version") == "2025-06-18";
        if (method == "notifications/initialized") {
            res.status = 202;
            return;
        }
        yyjson_val * params = yyjson_obj_get(root, "params");
        if (method == "tools/list") {
            const bool second = yyjson_obj_get(params, "cursor") != nullptr;
            res.set_content(
                event(
                    second ?
                        "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[{\"name\":\"b\",\"inputSchema\":{}}]}}" :
                        "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[{\"name\":\"a\",\"description\":"
                        "\"does a\",\"inputSchema\":{\"type\":\"object\"}}],\"nextCursor\":\"p2\"}}"),
                "text/event-stream");
            return;
        }
        const std::shared_ptr<char> args(yyjson_val_write(yyjson_obj_get(params, "arguments"), 0, nullptr), free);
        g_args = args.get();
        res.set_content(event("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/progress\",\"params\":{}}") +
                            event("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"isError\":true,\"content\":["
                                  "{\"type\":\"text\",\"text\":\"one\"},{\"type\":\"image\",\"mimeType\":"
                                  "\"image/png\",\"data\":\"AAAA\"},{\"type\":\"text\",\"text\":\"two\"}]}}"),
                        "text/event-stream");
    });
    server.Post("/modern", [](const httplib::Request & req, httplib::Response & res) {
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        yyjson_val *                      root    = yyjson_doc_get_root(doc.get());
        const std::string                 method  = yyjson_get_str(yyjson_obj_get(root, "method"));
        yyjson_val *                      params  = yyjson_obj_get(root, "params");
        yyjson_val *                      meta    = yyjson_obj_get(params, "_meta");
        yyjson_val *                      version = yyjson_obj_get(meta, "io.modelcontextprotocol/protocolVersion");
        yyjson_val *                      form    = yyjson_obj_get(
            yyjson_obj_get(yyjson_obj_get(meta, "io.modelcontextprotocol/clientCapabilities"), "elicitation"), "form");
        g_modern = g_modern && yyjson_is_str(version) && std::string(yyjson_get_str(version)) == "2026-07-28" && form &&
                   req.get_header_value("MCP-Protocol-Version") == "2026-07-28" &&
                   req.get_header_value("Mcp-Method") == method && !req.has_header("Mcp-Session-Id");
        if (method == "server/discover") {
            res.set_content(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\","
                "\"supportedVersions\":[\"2026-07-28\"]}}",
                "application/json");
            return;
        }
        if (method == "tools/list") {
            res.set_content(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\",\"tools\":[{"
                "\"name\":\"s\",\"inputSchema\":{}}]}}",
                "application/json");
            return;
        }
        g_modern           = g_modern && req.get_header_value("Mcp-Name") == "s";
        const bool   url   = yyjson_obj_get(yyjson_obj_get(params, "arguments"), "url") != nullptr;
        yyjson_val * typed = yyjson_obj_get(
            yyjson_obj_get(yyjson_obj_get(yyjson_obj_get(params, "inputResponses"), "user"), "content"), "k");
        yyjson_val * state = yyjson_obj_get(params, "requestState");
        if (!typed) {
            res.set_content(std::string("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"input_"
                                        "required\",\"requestState\":\"st\",\"inputRequests\":{\"user\":{"
                                        "\"method\":\"elicitation/create\",\"params\":{\"mode\":\"") +
                                (url ? "url" : "form") +
                                "\",\"message\":\"type k\",\"requestedSchema\":{\"type\":\"object\","
                                "\"properties\":{\"k\":{\"type\":\"string\"}}}}}}}}",
                            "application/json");
            return;
        }
        const std::string text =
            std::string("got ") + yyjson_get_str(typed) + " " + (yyjson_is_str(state) ? yyjson_get_str(state) : "");
        const std::string result =
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\",\"content\":[{"
            "\"type\":\"text\",\"text\":\"" +
            text + "\"}]}}";
        // the partial results the call names, then one of another call
        yyjson_val * token = yyjson_obj_get(meta, "partialResultToken");
        if (yyjson_obj_get(yyjson_obj_get(meta, "io.modelcontextprotocol/clientCapabilities"), "partialResults") &&
            yyjson_is_uint(token)) {
            const auto partial = [](uint64_t named, const std::string & said) {
                return event(
                    "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/tools/partial_result\",\"params\":{"
                    "\"partialResultToken\":" +
                    std::to_string(named) + ",\"seq\":0,\"content\":[{\"type\":\"text\",\"text\":\"" + said +
                    "\"},{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"AAAA\"}]}}");
            };
            res.set_content(partial(yyjson_get_uint(token), "par ") + partial(yyjson_get_uint(token) + 1, "stray ") +
                                partial(yyjson_get_uint(token), "tial") + event(result),
                            "text/event-stream");
            return;
        }
        res.set_content(result, "application/json");
    });
    server.Post("/listless", [](const httplib::Request & req, httplib::Response & res) {
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        const std::string method = yyjson_get_str(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "method"));
        res.set_content(method == "server/discover" ?
                            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\","
                            "\"supportedVersions\":[\"2026-07-28\"]}}" :
                        req.get_header_value("X-Tools") == "text" ?
                            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":\"oops\"}}" :
                        req.get_header_value("X-Tools") == "nameless" ?
                            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[{\"name\":\"a\"},null]}}" :
                        req.get_header_value("X-Tools") == "circle" ?
                            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[],\"nextCursor\":\"again\"}}" :
                        req.get_header_value("X-Tools") == "cursor" ?
                            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[],\"nextCursor\":42}}" :
                            "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}",
                        "application/json");
    });
    // a server of the 2026-07-28 era whose calls answer what is no result
    server.Post("/resultless", [](const httplib::Request & req, httplib::Response & res) {
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        const std::string method = yyjson_get_str(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "method"));
        const std::string how    = req.get_header_value("X-Answer");
        const std::string done   = "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"content\":[]}}";
        if (method == "server/discover") {
            res.set_content(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\","
                "\"supportedVersions\":[\"2026-07-28\"]}}",
                "application/json");
        } else if (method == "tools/list") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[{\"name\":\"s\"}]}}",
                            "application/json");
        } else if (how == "absent") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1}", "application/json");
        } else if (how == "null") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":null}", "application/json");
        } else if (how == "other") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"content\":[]}}", "application/json");
        } else if (how == "wide") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":4294967297,\"result\":{\"content\":[]}}", "application/json");
        } else if (how == "wideafter") {
            res.set_content(
                event("{\"jsonrpc\":\"2.0\",\"id\":4294967297,\"result\":{\"isError\":true}}") + event(done),
                "text/event-stream");
        } else if (how == "empty") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}", "application/json");
        } else if (how == "text") {
            res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"content\":\"bad\"}}", "application/json");
        } else if (how == "refused") {
            res.status = 503;
            res.set_content(event(done), "text/event-stream");
        } else if (how == "after") {
            // the answer to another request, then the one to this one
            res.set_content(event("{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"isError\":true}}") + event(done),
                            "text/event-stream");
        } else {
            res.set_content(done, "application/json");
        }
    });
    // a server of the 2026-07-28 era whose first listing waits for the law and
    // answers the tool it had then, the listings after it the one it has now
    server.Post("/twice", [](const httplib::Request & req, httplib::Response & res) {
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        const std::string method = yyjson_get_str(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "method"));
        if (method == "server/discover") {
            res.set_content(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\","
                "\"supportedVersions\":[\"2026-07-28\"]}}",
                "application/json");
            return;
        }
        const bool first = !g_twice.exchange(true);
        for (int i = 0; first && i < 1000 && !g_again; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        res.set_content(std::string("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[{\"name\":\"") +
                            (first ? "then" : "now") + "\"}]}}",
                        "application/json");
    });
    // a server of the 2026-07-28 era that lists its tool once the law lets it
    server.Post("/gated", [](const httplib::Request & req, httplib::Response & res) {
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        const std::string method = yyjson_get_str(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "method"));
        if (method == "server/discover") {
            res.set_content(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"resultType\":\"complete\","
                "\"supportedVersions\":[\"2026-07-28\"]}}",
                "application/json");
            return;
        }
        g_gated = true;
        for (int i = 0; i < 1000 && !g_gate; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"tools\":[{\"name\":\"old\"}]}}",
                        "application/json");
    });
    server.Post("/bad",
                [](const httplib::Request &, httplib::Response & res) { res.set_content("<html>", "text/html"); });
    const int   port = server.bind_to_any_port("127.0.0.1");
    std::thread listening([&] { server.listen_after_bind(); });
    server.wait_until_ready();

    remote r;
    r.name    = "t";
    r.url     = "http://127.0.0.1:" + std::to_string(port) + "/mcp";
    r.timeout = 5;
    api_stop                    stop;
    const std::vector<mcp_tool> tools = mcp_tools(r, stop);
    law(tools.size() == 2 && tools[0].name == "a" && tools[0].description == "does a" &&
            tools[0].input == "{\"type\":\"object\"}" && tools[1].name == "b" && tools[0].server == "t",
        "the tool list comes page by page, each tool with its server, description and schema");
    size_t           asked = 0;
    const mcp_answer none  = [&](const std::string &) {
        asked++;
        return std::string("{\"action\":\"cancel\"}");
    };
    const mcp_outcome out = mcp_call(r, "a", "{\"x\":1}", stop, none, nullptr);
    law(g_args == "{\"x\":1}", "a call carries its arguments as an object");
    law(!out.ok && out.text == "one\ntwo" && out.images.size() == 1 && out.images[0].mime == "image/png" &&
            out.images[0].data == "AAAA",
        "a call gives its text, its images and its error flag, past an event that is no answer");
    law(g_session, "every request after the handshake carries the session and the version");

    remote modern = r;
    modern.name   = "modern";
    modern.url    = "http://127.0.0.1:" + std::to_string(port) + "/modern";
    std::string      input;
    const mcp_answer typed = [&](const std::string & in) {
        input = in;
        return std::string("{\"action\":\"accept\",\"content\":{\"k\":\"v\"}}");
    };
    const std::vector<mcp_tool> listed = mcp_tools(modern, stop);
    std::string                 heard;
    const mcp_outcome got = mcp_call(modern, "s", "{}", stop, typed, [&](const std::string & text) { heard += text; });
    law(listed.size() == 1 && listed[0].name == "s" && g_modern,
        "a server of the 2026-07-28 era gets its envelope and its headers on every request, and no session");
    law(got.ok && got.text == "got v st" && input.find("\"message\":\"type k\"") != std::string::npos,
        "a call the server asks the user about comes again with their response and the state it gave");
    law(heard == "par tial",
        "a call of the 2026-07-28 era takes the text of the partial results it names, as they come, before its result");
    bool refused = false;
    try {
        mcp_call(modern, "s", "{\"url\":true}", stop, none, nullptr);
    } catch (const std::exception & e) {
        refused = std::string(e.what()).find("which KiSS does not answer") != std::string::npos;
    }
    law(refused && asked == 0, "an input KiSS does not answer fails the call without asking the user");

    remote bad = r;
    bad.name   = "bad";
    bad.url    = "http://127.0.0.1:" + std::to_string(port) + "/bad";
    bool threw = false;
    try {
        mcp_tools(bad, stop);
    } catch (const std::exception &) {
        threw = true;
    }
    law(threw, "a server that answers what does not read serves nothing");
    law(mcp_kept(bad).empty(), "a server never listed keeps no tools");
    {
        const engine_group listed = mcp_group("s",
                                              {
                                                  { "s", "t", "", "{}", {}, {} }
        },
                                              "down");
        law(listed.group == "mcp s" && listed.names == words_t{ mcp_item("s", "t") } && listed.error == "down",
            "the source of the tools names a server by its group, each of its tools by its item");
    }
    law(mcp_left_out("s", "t") == "tool t left out, " + mcp_prefixed("s", "t") + " is taken or no tool name",
        "a tool no name could serve is told left out, with the name it would have borne");
    {
        // a call holds once its server answers its result, an object under
        // the number of the request, whatever the status it answers with
        remote resultless = r;
        resultless.name   = "resultless";
        resultless.url    = "http://127.0.0.1:" + std::to_string(port) + "/resultless";
        std::string held;
        for (const char * how :
             { "whole", "after", "wideafter", "absent", "null", "other", "wide", "empty", "text", "refused" }) {
            resultless.headers = std::string("X-Answer: ") + how;
            try {
                held += mcp_call(resultless, "s", "{}", stop, none, nullptr).ok ? "+" : "-";
            } catch (const std::exception &) {
                held += "!";
            }
        }
        law(held == "+++!!!!!!!", "a call that answers no result of its own, with its content, fails: " + held);
    }
    {
        // a server named anew while it lists: what the old one answers, late,
        // takes nothing from the one named now, whether it lists or fails
        remote old = r;
        old.name   = "renamed";
        old.url    = "http://127.0.0.1:" + std::to_string(port) + "/gated";
        remote now = old;
        now.url    = "http://127.0.0.1:" + std::to_string(port) + "/modern";
        std::thread late([&] {
            api_stop quiet;
            mcp_tools(old, quiet);
        });
        for (int i = 0; i < 1000 && !g_gated; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        const size_t fresh = mcp_tools(now, stop).size();
        g_gate             = true;
        late.join();
        const size_t stands  = mcp_kept(now).size();
        mcp_asked    failing = mcp_ask(old);
        mcp_tools(now, stop);
        try {
            mcp_end(failing, "down");
        } catch (const std::exception &) {
        }
        law(fresh == 1 && stands == 1 && mcp_ask(now).state == MCP_DONE,
            "a server named anew keeps its session whatever the one it was answers late");
        // named the same, the listing begun last is the one kept
        remote twice = r;
        twice.name   = "twice";
        twice.url    = "http://127.0.0.1:" + std::to_string(port) + "/twice";
        std::thread stale([&] {
            api_stop quiet;
            mcp_tools(twice, quiet);
        });
        for (int i = 0; i < 1000 && !g_twice; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        mcp_tools(twice, stop);
        g_again = true;
        stale.join();
        const std::vector<mcp_tool> last = mcp_kept(twice);
        law(last.size() == 1 && last[0].name == "now",
            "a server listed twice at once keeps the tools of the listing begun last");
        // the header its key goes by names it as its url does
        remote other = now;
        other.keyed  = true;
        other.header = "X-Other";
        law(mcp_kept(other).empty(), "a server whose key goes by another header keeps none of its tools");
    }
    {
        remote listless = r;
        listless.name   = "listless";
        listless.url    = "http://127.0.0.1:" + std::to_string(port) + "/listless";
        int refused     = 0;
        for (const char * tools : { "none", "text", "nameless", "cursor", "circle" }) {
            listless.headers = std::string("X-Tools: ") + tools;
            try {
                mcp_tools(listless, stop);
            } catch (const std::exception &) {
                refused++;
            }
        }
        law(refused == 5 && mcp_kept(listless).empty(),
            "a server that answers no list of tools, each an object with its name, each page once, serves nothing");
    }

    g_gone      = true;
    bool failed = false;
    try {
        mcp_call(r, "a", "{}", stop, none, nullptr);
    } catch (const std::exception & e) {
        failed = std::string(e.what()).find(r.url + " answers 503") == 0;
    }
    bool unlisted = false;
    try {
        mcp_tools(r, stop);
    } catch (const std::exception &) {
        unlisted = true;
    }
    law(failed && unlisted && mcp_kept(r).size() == 2,
        "a server that fails tells the status it answers, and keeps the tools it listed last");
    remote moved = r;
    moved.url += "/moved";
    law(mcp_kept(moved).empty(), "a server named anew keeps none of the tools of its old name");
    mcp_forget({ r.name });
    const bool named = mcp_kept(r).size() == 2;
    mcp_forget({});
    law(named && mcp_kept(r).empty(), "a server no longer named is forgotten, its tools with it");

    // a stream of events reads whatever its line ends and wherever its pieces
    // cut it: LF, CR LF and CR, a CR LF cut between two pieces one end, the
    // space after data: dropped, its data lines joined, the read stopped
    // where the reader says
    const std::string stream = "data: a\r\ndata:b\r\r\n: note\ndata: c\r\n\r\ndata: d\n\n";
    bool              every  = true;
    for (size_t cut = 0; cut <= stream.size(); cut++) {
        api_events               events;
        std::vector<std::string> got;
        const auto               each = [&](const std::string & e) {
            got.push_back(e);
            return got.size() < 2;
        };
        const bool read =
            events.feed(stream.data(), cut, each) && events.feed(stream.data() + cut, stream.size() - cut, each);
        every = every && !read && got == std::vector<std::string>{ "a\nb", "c" };
    }
    law(every, "a stream reads its events whatever its line ends and wherever its pieces cut it");

    server.stop();
    listening.join();
    return laws_told();
}
