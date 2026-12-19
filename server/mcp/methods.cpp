// methods.cpp: the methods the server answers

#include "mcp/methods.h"

#include "engine/engine.h"
#include "engine/keychain.h"
#include "lib/http.h"
#include "lib/json.h"
#include "lib/log.h"
#include "lib/mcp.h"
#include "lib/quit.h"
#include "lib/tools.h"
#include "mcp/jsonrpc.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>

static const char * const SERVER_INFO_META = "io.modelcontextprotocol/serverInfo";

// the one input a call asks for: a form the user answers, a text field per
// secret to type, a yes field per url to let
static const char * const USER_FORM = "user";

// a proxy route as a resource: its uri, the prefix and the name of the route,
// and the key of its _meta, true when the route holds a key
static const char * const ROUTE_URI        = "kiss:proxy/";
static const char * const ROUTE_KEYED_META = "kiss/keyed";

// a result the server does not keep: the tools and the routes follow the
// configuration, so a client asks again rather than caching
static const int TTL_MS = 0;

// how long a client may keep an answer, and for whom
static void cached(yyjson_mut_doc * doc, yyjson_mut_val * out) {
    yyjson_mut_obj_add_int(doc, out, "ttlMs", TTL_MS);
    yyjson_mut_obj_add_str(doc, out, "cacheScope", "private");
}

static void server_info(yyjson_mut_doc *    doc,
                        yyjson_mut_val *    info,
                        const std::string & name,
                        const std::string & version) {
    const std::string component = engine_component(name, version);
    json_put(doc, info, "name", name);
    yyjson_mut_obj_add_str(doc, info, "title", ENGINE_SYSTEM);
    json_put(doc, info, "version", version);
    json_put(doc, info, "description", component);
}

// the tools and the server hostname of one same configuration
static std::vector<tool> listed(std::string & server) {
    std::vector<tool> tools;
    engine_with([&](const engine_reader & config) {
        server = config.get("server hostname").value_or("");
        tools  = tools_list(config);
    });
    return tools;
}

void method_discover(httplib::Response & res, yyjson_val * id, const std::string & version) {
    const std::string server = engine_get("server hostname").value_or("");
    jsonrpc_result(res, id, true, [&](yyjson_mut_doc * doc, yyjson_mut_val * out) {
        yyjson_mut_val * list = yyjson_mut_obj_add_arr(doc, out, "supportedVersions");
        for (const char * v : MODERN_VERSIONS) {
            yyjson_mut_arr_add_str(doc, list, v);
        }
        yyjson_mut_val * caps = yyjson_mut_obj_add_obj(doc, out, "capabilities");
        yyjson_mut_obj_add_obj(doc, caps, "tools");
        yyjson_mut_obj_add_obj(doc, caps, "resources");
        cached(doc, out);
        yyjson_mut_val * meta = yyjson_mut_obj_add_obj(doc, out, "_meta");
        server_info(doc, yyjson_mut_obj_add_obj(doc, meta, SERVER_INFO_META), server, version);
    });
}

// a version the server does not speak gets its latest, as the protocol states
void method_initialize(httplib::Response & res, yyjson_val * id, yyjson_val * params, const std::string & version) {
    const std::string server = engine_get("server hostname").value_or("");
    yyjson_val *      asked  = yyjson_obj_get(params, "protocolVersion");
    const std::string want   = yyjson_is_str(asked) ? yyjson_get_str(asked) : "";
    std::string       chosen = ERA_2025_VERSIONS[0];
    for (const char * v : ERA_2025_VERSIONS) {
        if (want == v) {
            chosen = v;
        }
    }
    jsonrpc_result(res, id, false, [&](yyjson_mut_doc * doc, yyjson_mut_val * out) {
        json_put(doc, out, "protocolVersion", chosen);
        yyjson_mut_val * caps = yyjson_mut_obj_add_obj(doc, out, "capabilities");
        yyjson_mut_obj_add_bool(doc, yyjson_mut_obj_add_obj(doc, caps, "tools"), "listChanged", false);
        yyjson_mut_obj_add_bool(doc, yyjson_mut_obj_add_obj(doc, caps, "resources"), "listChanged", false);
        server_info(doc, yyjson_mut_obj_add_obj(doc, out, "serverInfo"), server, version);
    });
}

void method_tools_list(httplib::Response & res, yyjson_val * id, bool modern) {
    std::string             server;
    const std::vector<tool> tools = listed(server);
    jsonrpc_result(res, id, modern, [&](yyjson_mut_doc * doc, yyjson_mut_val * out) {
        yyjson_mut_val * list = yyjson_mut_obj_add_arr(doc, out, "tools");
        for (const tool & t : tools) {
            const std::string name = tools_served(server, t);
            yyjson_mut_val *  item = yyjson_mut_arr_add_obj(doc, list);
            json_put(doc, item, "name", name);
            json_put(doc, item, "description", t.description);
            const json_doc schema = json_read(t.input);
            yyjson_mut_obj_add_val(doc, item, "inputSchema",
                                   yyjson_val_mut_copy(doc, yyjson_doc_get_root(schema.get())));
        }
        if (modern) {
            cached(doc, out);
        }
    });
}

// every proxy route as a resource kiss:proxy/<name>, named after the route,
// telling whether it holds a key, so a client that sends a server through a
// route sees the route and its key before it does
void method_resources_list(httplib::Response & res, yyjson_val * id, bool modern) {
    std::vector<std::pair<std::string, bool>> routes;
    engine_with([&](const engine_reader & config) {
        for (const std::string & name : config.names("proxies")) {
            routes.emplace_back(name, config.get("proxies key", name).has_value());
        }
    });
    jsonrpc_result(res, id, modern, [&](yyjson_mut_doc * doc, yyjson_mut_val * out) {
        yyjson_mut_val * list = yyjson_mut_obj_add_arr(doc, out, "resources");
        for (const auto & [name, keyed] : routes) {
            const std::string uri  = std::string(ROUTE_URI) + name;
            yyjson_mut_val *  item = yyjson_mut_arr_add_obj(doc, list);
            json_put(doc, item, "uri", uri);
            json_put(doc, item, "name", name);
            yyjson_mut_obj_add_bool(doc, yyjson_mut_obj_add_obj(doc, item, "_meta"), ROUTE_KEYED_META, keyed);
        }
        if (modern) {
            cached(doc, out);
        }
    });
}

// a call that asks the user: an input_required result whose one form has a
// text field per secret and a yes field per url, by stored key, the call
// coming again with the answers
static std::string asked_json(yyjson_val * id, const tool_outcome & r) {
    return jsonrpc_input_required_json(id, [&](yyjson_mut_doc * doc, yyjson_mut_val * out) {
        tools_form(doc, yyjson_mut_obj_add_obj(doc, yyjson_mut_obj_add_obj(doc, out, "inputRequests"), USER_FORM), r);
    });
}

// the result of a tool call, its text filtered of every secret of the server,
// so a tool that shows a log or a file never hands a key on
static std::string call_json(yyjson_val * id, bool modern, const tool_outcome & r) {
    if (!r.asks.empty()) {
        return asked_json(id, r);
    }
    return jsonrpc_result_json(id, modern, [&](yyjson_mut_doc * doc, yyjson_mut_val * out) {
        yyjson_mut_val * content = yyjson_mut_obj_add_arr(doc, out, "content");
        if (!r.text.empty() || r.image.empty()) {
            const std::string text  = seal_text(r.text, keychain_known());
            yyjson_mut_val *  block = yyjson_mut_arr_add_obj(doc, content);
            yyjson_mut_obj_add_str(doc, block, "type", "text");
            json_put(doc, block, "text", text);
        }
        if (!r.image.empty()) {
            yyjson_mut_val * block = yyjson_mut_arr_add_obj(doc, content);
            yyjson_mut_obj_add_str(doc, block, "type", "image");
            json_put(doc, block, "data", r.image);
            json_put(doc, block, "mimeType", r.mime);
        }
        yyjson_mut_obj_add_bool(doc, out, "isError", !r.ok);
    });
}

// a text on one line, its line breaks made spaces
static std::string one_line(std::string s) {
    for (char & c : s) {
        if (c == '\n' || c == '\r') {
            c = ' ';
        }
    }
    return s;
}

// a call as the log tells it: its why as it starts and, in detail, every
// other argument, a text by its first line; then how it ended, in how long
struct call_log {
    std::string                           tool;
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();

    void start(yyjson_val * args) const {
        yyjson_val * why = yyjson_obj_get(args, "description");
        log_info("MCP", "Call %s: %s", tool.c_str(), one_line(yyjson_get_str(why)).c_str());
        size_t       i, n;
        yyjson_val * key;
        yyjson_val * value;
        yyjson_obj_foreach(args, i, n, key, value) {
            if (value == why) {
                continue;
            }
            std::string shown;
            if (yyjson_is_str(value)) {
                const std::string text  = yyjson_get_str(value);
                const size_t      lines = (size_t) std::count(text.begin(), text.end(), '\n') + 1;
                shown = text.substr(0, text.find('\n')) + (lines > 1 ? " (" + std::to_string(lines) + " lines)" : "");
            } else {
                shown = json_write(value);
            }
            log_debug("MCP", "Call %s: %s %s", tool.c_str(), yyjson_get_str(key), shown.c_str());
        }
    }

    long long ms() const {
        return (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
            .count();
    }

    void end(const tool_outcome & r, const char * how) const {
        const std::string outcome = !r.outcome.empty() ? r.outcome : r.ok ? "done" : "failed";
        if (r.level == LOG_ERROR) {
            log_error("MCP", "Call %s: %s in %lld ms", tool.c_str(), outcome.c_str(), ms());
        } else {
            log_info("MCP", "Call %s: %s in %lld ms", tool.c_str(), outcome.c_str(), ms());
        }
        const size_t bytes = r.image.empty() ? r.text.size() : r.image.size();
        log_debug("MCP", "Call %s: %zu bytes back %s", tool.c_str(), bytes, how);
    }

    void gone() const { log_info("MCP", "Call %s: cancelled in %lld ms, the client is gone", tool.c_str(), ms()); }
};

// the token of the partial results a call of the 2026-07-28 era takes, as its
// _meta names it, when its client declares partialResults; null otherwise
static yyjson_val * partial_token(yyjson_val * params) {
    yyjson_val * meta = yyjson_obj_get(params, "_meta");
    yyjson_val * caps = yyjson_obj_get(meta, MCP_CAPABILITIES_META);
    return yyjson_obj_get(caps, MCP_PARTIAL_RESULTS) ? yyjson_obj_get(meta, MCP_PARTIAL_TOKEN) : nullptr;
}

// a partial result of a call as an SSE event: its token, its number, the text
// filtered of every secret of the server, as the result is
static std::string partial_event(yyjson_val * token, uint64_t seq, const std::string & text) {
    const json_mut   doc  = json_new();
    yyjson_mut_val * root = yyjson_mut_obj(doc.get());
    yyjson_mut_doc_set_root(doc.get(), root);
    yyjson_mut_obj_add_str(doc.get(), root, "jsonrpc", "2.0");
    yyjson_mut_obj_add_str(doc.get(), root, "method", MCP_PARTIAL_RESULT);
    yyjson_mut_val * params = yyjson_mut_obj_add_obj(doc.get(), root, "params");
    yyjson_mut_obj_add_val(doc.get(), params, MCP_PARTIAL_TOKEN, yyjson_val_mut_copy(doc.get(), token));
    yyjson_mut_obj_add_uint(doc.get(), params, "seq", seq);
    yyjson_mut_val * block = yyjson_mut_arr_add_obj(doc.get(), yyjson_mut_obj_add_arr(doc.get(), params, "content"));
    yyjson_mut_obj_add_str(doc.get(), block, "type", "text");
    json_put(doc.get(), block, "text", seal_text(text, keychain_known()));
    return "event: message\ndata: " + json_write(doc) + "\n\n";
}

// whether a client of the 2026-07-28 era shows a form to the user, as the
// capabilities of its request declare: elicitation with form, or with no mode
static bool takes_forms(yyjson_val * params) {
    yyjson_val * caps        = yyjson_obj_get(yyjson_obj_get(params, "_meta"), MCP_CAPABILITIES_META);
    yyjson_val * elicitation = yyjson_obj_get(caps, "elicitation");
    return elicitation && (yyjson_obj_get(elicitation, MCP_FORM_MODE) || !yyjson_obj_get(elicitation, "url"));
}

// what the user answered to the form of an earlier call, when the call comes
// again with it: the secrets typed, the urls let; false when they answered
// nothing
static bool answered(yyjson_val * params, engine_typed & typed) {
    yyjson_val * form = yyjson_obj_get(yyjson_obj_get(params, "inputResponses"), USER_FORM);
    return !form || tools_typed(form, typed);
}

// a client that takes SSE gets a comment every tick while the tool runs, the
// output as it comes when its call of the 2026-07-28 era takes partial
// results, then the result as one event; the first write that fails ends the
// tool. Any other client gets the result as JSON, the tool ending once its
// socket closes.
// Either ends as the process does. The stream outlives the handler, so it
// holds the request document. A call that asks the user for secrets comes
// again with them in its inputResponses.
void method_tools_call(const httplib::Request &            req,
                       httplib::Response &                 res,
                       const std::shared_ptr<yyjson_doc> & body,
                       yyjson_val *                        id,
                       bool                                modern,
                       yyjson_val *                        params) {
    yyjson_val *      name   = yyjson_obj_get(params, "name");
    const std::string called = yyjson_is_str(name) ? yyjson_get_str(name) : "";
    yyjson_val *      args   = yyjson_obj_get(params, "arguments");
    std::string       server;
    for (const tool & t : listed(server)) {
        if (called != tools_served(server, t)) {
            continue;
        }
        const std::string refused = tools_check(t, args);
        if (!refused.empty()) {
            log_error("MCP", "Call %s: refused, %s", called.c_str(), refused.c_str());
            res.set_content(call_json(id, modern, { false, refused }), JSON_TYPE);
            return;
        }
        engine_typed typed;
        const bool   given = answered(params, typed);
        const bool   forms = modern && takes_forms(params);
        yyjson_val * token = modern ? partial_token(params) : nullptr;
        const auto   run   = [t, args, typed, given, forms](const tool_tick &    tick,
                                                        const tool_partial & partial) -> tool_outcome {
            if (!given) {
                return { false, "The user answered nothing" };
            }
            const tool_outcome r = t.run(args, typed, tick, partial);
            if (!r.asks.empty() && !forms) {
                return {
                    false,
                    "This client shows the user no form: a secret or a url it asks goes in the startup-config or on "
                        "the console of the server"
                };
            }
            return r;
        };
        const call_log log{ called };
        log.start(args);
        if (req.get_header_value("Accept").find(EVENTS_TYPE) == std::string::npos) {
            const tool_outcome r = run([&req]() { return !req.is_connection_closed() && !quit_ending(); }, nullptr);
            if (req.is_connection_closed()) {
                log.gone();
                return;
            }
            log.end(r, "as JSON");
            res.set_content(call_json(id, modern, r), JSON_TYPE);
            return;
        }
        res.set_header("Cache-Control", "no-cache");
        res.set_chunked_content_provider(
            EVENTS_TYPE, [body, run, log, id, modern, token](size_t, httplib::DataSink & sink) {
                bool               gone    = false;
                uint64_t           seq     = 0;
                const tool_partial partial = [&](const std::string & text) {
                    const std::string event = partial_event(token, seq++, text);
                    gone                    = gone || !sink.write(event.data(), event.size());
                };
                const tool_outcome r = run(
                    [&]() {
                        gone = gone || !sink.write(":\n\n", 3);
                        return !gone && !quit_ending();
                    },
                    token ? partial : nullptr);
                if (gone) {
                    log.gone();
                    return false;
                }
                log.end(r, "by SSE");
                const std::string event = "event: message\ndata: " + call_json(id, modern, r) + "\n\n";
                sink.write(event.data(), event.size());
                sink.done();
                return true;
            });
        return;
    }
    log_error("MCP", "Call %s: refused, no such tool", called.c_str());
    jsonrpc_error(res, httplib::StatusCode::OK_200, id, JSONRPC_INVALID_PARAMS, "Unknown tool \"" + called + "\"");
}
