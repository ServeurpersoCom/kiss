// agent.cpp: the agent of the server, the host of the turn of each
// conversation: one thread per turn does the one thing the turn awaits, a
// round prepared, a request sent, a pause, a tool run, the wait for the user,
// and hands back what came of it; what a page sends reaches the turn the same
// way

#include "lib/agent.h"

#include "engine/keychain.h"
#include "engine/schema.h"
#include "lib/api.h"
#include "lib/compaction.h"
#include "lib/json.h"
#include "lib/log.h"
#include "lib/mcp.h"
#include "lib/pulse.h"
#include "lib/quit.h"
#include "lib/tools.h"
#include "lib/turn.h"

#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <set>

// what a turn met: the servers that failed, as they were named, and the
// names prefixed or left out, as logged
struct met_t {
    std::set<std::string> down;
    std::set<std::string> renamed;
};

// a turn as it runs: the turn itself, what stops the work done for it, and
// what its rounds met
struct running_t {
    turn     t;
    api_stop stop;
    met_t    met;
};

// the turn of each conversation
static std::mutex                                        g_mutex;
static std::map<std::string, std::shared_ptr<running_t>> g_turns;

// the lock every call of a turn is made under, one at a time, and what tells
// the thread of a turn that waits for the user that its turn moved
static std::mutex              g_core;
static std::condition_variable g_moved;

// what one round reads of the running configuration, as it stands when the
// round starts: the endpoints, the model chosen, the system prompt, the
// parameters of every model, numbers as numbers, the tokens that compact the
// history of a model and the steps its summary keeps, each tool of the server
// not off by its own name, then each tool of every MCP server its item does
// not turn off, by its own name or, once a tool before holds it, by its server
// and its name; a server that fails serves the tools it listed last, each call
// answering its error, and is not asked again in the turn, the turn holding it
// as it was named, so a new url, key or header tries it again, and a server no
// longer named is forgotten; a failure, a name prefixed and a tool left out log
// once a turn, a tool left out as an error
struct setup_t {
    std::vector<endpoint>            endpoints;
    std::string                      chosen;
    std::string                      system;
    std::map<std::string, api_named> parameters;
    std::map<std::string, double>    triggers;
    std::map<std::string, int>       preserves;
    std::vector<tool>                tools;
    bool                             pages = false;
    std::vector<mcp_tool>            served;
};

// a server as it is named: its name, url, headers and key
static std::string signature(const remote & r) {
    return r.name + "\n" + r.url + "\n" + r.headers + "\n" + r.value;
}

static setup_t setup(api_stop & stop, met_t & met) {
    setup_t               s;
    std::vector<remote>   servers;
    // every name of a tool of this server and of the pages, on or off, so the
    // name of a tool of an MCP server never depends on what the user turns off
    std::set<std::string> taken = { AGENT_CLIENT_TOOL };
    engine_with([&](const engine_reader & config) {
        s.endpoints = api_endpoints(config);
        s.chosen    = config.get("chat model").value_or("");
        s.system    = config.get("chat system-prompt").value_or("");
        for (const std::string & name : config.names("mcp")) {
            servers.push_back(remote_of(config, "mcp", name, BEARER));
        }
        const engine_module * m = find_module("models");
        for (const std::string & item : config.names("models")) {
            for (const engine_key & k : m->keys) {
                const auto v = config.get("models " + k.name, item);
                if (!v) {
                    continue;
                }
                if (k.name == COMPACTION_TRIGGER) {
                    s.triggers[item] = std::stod(*v);
                } else if (k.name == COMPACTION_PRESERVE) {
                    s.preserves[item] = std::stoi(*v);
                } else {
                    s.parameters[item].emplace_back(k.name, k.kind == ENGINE_NUMBER ? *v : json_quote(*v));
                }
            }
        }
        for (tool & t : tools_list(config)) {
            taken.insert(t.suffix);
            if (config.get("tools use", t.suffix).value_or(USE_OFF) != USE_OFF) {
                s.tools.push_back(std::move(t));
            }
        }
        s.pages = turn_attached() > 0 && config.get("tools use", AGENT_CLIENT_TOOL).value_or(USE_OFF) != USE_OFF;
    });
    words_t named;
    for (const remote & r : servers) {
        named.push_back(r.name);
    }
    mcp_forget(named);
    std::vector<mcp_tool> listed;
    for (const remote & r : servers) {
        std::vector<mcp_tool> tools;
        if (met.down.count(signature(r))) {
            tools = mcp_kept(r);
        } else {
            try {
                tools = mcp_tools(r, stop);
            } catch (const std::exception & e) {
                if (stop.stopped) {
                    throw;
                }
                met.down.insert(signature(r));
                tools = mcp_kept(r);
                if (tools.empty()) {
                    log_error("Agent", "MCP server %s serves no tool: %s", r.name.c_str(), e.what());
                } else {
                    log_error("Agent", "MCP server %s serves the %zu tools it listed last: %s", r.name.c_str(),
                              tools.size(), e.what());
                }
            }
        }
        listed.insert(listed.end(), tools.begin(), tools.end());
    }
    engine_with([&](const engine_reader & config) {
        for (mcp_tool & t : listed) {
            t.served = mcp_unique(taken, t.server, t.name);
            t.item   = mcp_item(t.server, t.name);
            const std::string told =
                "MCP server " + t.server + ": tool " + t.name +
                (t.served.empty() ? " left out, " + mcp_prefixed(t.server, t.name) + " is taken or no tool name" :
                                    " served as " + t.served);
            if (t.served != t.name && met.renamed.insert(told).second) {
                if (t.served.empty()) {
                    log_error("Agent", "%s", told.c_str());
                } else {
                    log_info("Agent", "%s", told.c_str());
                }
            }
            if (!t.served.empty() && config.get("tools use", t.item).value_or(USE_OFF) != USE_OFF) {
                s.served.push_back(t);
            }
        }
    });
    return s;
}

// one round as the turn reads it, the endpoint and the model picked, what the
// endpoint lists of the model when its protocol reads it; throws what keeps
// the round from being prepared
static turn_round prepare(running_t & r) {
    const setup_t     s    = setup(r.stop, r.met);
    const auto        pick = api_pick(s.endpoints, s.chosen, r.stop);
    const std::string item = pick.first.server.name + MODEL_SEPARATOR + pick.second;
    turn_round        made;
    made.e                = pick.first;
    made.model            = pick.second;
    made.system           = s.system;
    made.tools            = s.tools;
    made.pages            = s.pages;
    made.served           = s.served;
    const auto parameters = s.parameters.find(item);
    if (parameters != s.parameters.end()) {
        made.parameters = parameters->second;
    }
    const auto trigger = s.triggers.find(item);
    if (trigger != s.triggers.end()) {
        made.trigger = trigger->second;
    }
    const auto preserve = s.preserves.find(item);
    if (preserve != s.preserves.end()) {
        made.preserve = preserve->second;
    }
    if (made.e.speaks->described) {
        made.info = api_describe(made.e, made.model, r.stop);
    }
    return made;
}

// what the host did for the turn is over: a turn stopped meanwhile takes the
// stop, else what came of it, as fed tells the turn
static void hand(running_t & r, const std::function<void(double now)> & fed) {
    {
        std::lock_guard<std::mutex> lock(g_core);
        if (r.stop.stopped) {
            turn_stopped(r.t, pulse_now());
        } else {
            fed(pulse_now());
        }
    }
    g_moved.notify_all();
}

// what the host could not do for the turn
static void fail(running_t & r, uint64_t n, const std::exception & e) {
    const std::string why = turn_explain(e);
    hand(r, [&](double now) { turn_failed(r.t, n, now, why); });
}

// the round the turn awaits, prepared
static void preparing(running_t & r, uint64_t n) {
    try {
        const turn_round made = prepare(r);
        hand(r, [&](double now) { turn_prepared(r.t, n, now, made); });
    } catch (const std::exception & e) {
        fail(r, n, e);
    }
}

// the request of the reply the turn awaits, sent, its answer handed as it
// comes
static void sending(running_t & r, uint64_t n) {
    turn &      t = r.t;
    reply_asked asked;
    {
        std::lock_guard<std::mutex> lock(g_core);
        asked = t.reply;
    }
    try {
        const std::string unanswered = api_post(
            asked, r.stop,
            [&](int status, const std::string & said, const std::string & type) {
                std::lock_guard<std::mutex> lock(g_core);
                return turn_head(t, n, status, said, type);
            },
            [&](const char * piece, size_t size) {
                std::lock_guard<std::mutex> lock(g_core);
                return turn_piece(t, n, pulse_now(), piece, size);
            });
        hand(r, [&](double now) { turn_ended(t, n, now, unanswered); });
    } catch (const std::exception & e) {
        fail(r, n, e);
    }
}

// the pause the turn awaits, waited
static void pausing(running_t & r, uint64_t n) {
    double seconds = 0;
    {
        std::lock_guard<std::mutex> lock(g_core);
        seconds = r.t.pause;
    }
    api_pause(r.stop, seconds);
    hand(r, [&](double now) { turn_woken(r.t, n, now); });
}

// the tool the turn awaits, run: its output handed as it comes, then what it
// answers; a tool of an MCP server gets what the user answers each time it
// asks them
static void running(running_t & r, uint64_t n) {
    turn &      t = r.t;
    turn_tool   x;
    std::string id;
    {
        std::lock_guard<std::mutex> lock(g_core);
        x  = t.tool;
        id = t.id;
    }
    const tool_partial partial = [&](const std::string & text) {
        std::lock_guard<std::mutex> lock(g_core);
        turn_partial(t, n, text);
    };
    if (x.server) {
        const mcp_answer answer = [&](const std::string & input) {
            std::unique_lock<std::mutex> lock(g_core);
            turn_asks(t, n, pulse_now(), input);
            g_moved.wait(lock, [&] { return t.state != TURN_FILLING || t.awaited != n; });
            if (t.awaited != n) {
                throw api_error(TURN_STOPPED);
            }
            return t.response;
        };
        // a server that does not answer answers its error
        mcp_outcome out;
        try {
            out = mcp_call(*x.server, x.bare, x.args.empty() ? JSON_OBJECT : x.args, r.stop, answer, partial);
        } catch (const std::exception & e) {
            out.text = e.what();
        }
        hand(r, [&](double now) { turn_served(t, n, now, out); });
        return;
    }
    const tool_tick tick = [&r] {
        return !r.stop.stopped;
    };
    const json_doc doc  = json_read(x.args);
    yyjson_val *   args = x.args.empty() || !doc ? nullptr : yyjson_doc_get_root(doc.get());
    try {
        // the config tool of this server runs its batch in the conversation
        const tool_outcome out = x.own->suffix == TOOL_CONFIG ? tools_config(args, x.typed, id, tick) :
                                                                x.own->run(args, x.typed, tick, partial);
        hand(r, [&](double now) { turn_ran(t, n, now, out); });
    } catch (const std::exception & e) {
        fail(r, n, e);
    }
}

// the turn of a conversation given back
static void leave(const std::string & id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_turns.erase(id);
}

// the thread of a turn: the one thing the turn awaits, done, until it awaits
// nothing; a turn that awaits the user waits here until what a page sends
// moves it
static void drive(const std::shared_ptr<running_t> & r) {
    turn & t = r->t;
    for (;;) {
        uint64_t   n = 0;
        turn_state state;
        {
            std::unique_lock<std::mutex> lock(g_core);
            n     = t.awaited;
            state = t.state;
            if (state == TURN_GRANTING || state == TURN_FILLING || state == TURN_PAGING) {
                g_moved.wait(lock, [&] { return t.awaited != n; });
                continue;
            }
        }
        switch (state) {
            case TURN_PREPARING:
                preparing(*r, n);
                break;
            case TURN_STREAMING:
                sending(*r, n);
                break;
            case TURN_PAUSING:
                pausing(*r, n);
                break;
            case TURN_RUNNING:
                running(*r, n);
                break;
            default:
                leave(t.id);
                return;
        }
    }
}

// the turn of a conversation taken, none while one runs
static std::shared_ptr<running_t> take(const std::string & id) {
    const auto                  r = std::make_shared<running_t>();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_turns.count(id)) {
        return nullptr;
    }
    g_turns[id] = r;
    return r;
}

// the turn that runs in a conversation, none when none does
static std::shared_ptr<running_t> turn_of(const std::string & id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = g_turns.find(id);
    return it == g_turns.end() ? nullptr : it->second;
}

// every turn that runs
static std::vector<std::shared_ptr<running_t>> turns() {
    std::vector<std::shared_ptr<running_t>> all;
    std::lock_guard<std::mutex>             lock(g_mutex);
    for (const auto & t : g_turns) {
        all.push_back(t.second);
    }
    return all;
}

// the answer to the question a conversation asks, handed to its turn
static std::string answer(const std::string & id, const char * kind, uint64_t question, const std::string & said) {
    const auto r = turn_of(id);
    if (!r) {
        return "nothing is asked in this conversation";
    }
    std::string why;
    {
        std::lock_guard<std::mutex> lock(g_core);
        why = turn_answered(r->t, kind, question, said, pulse_now());
    }
    g_moved.notify_all();
    return why;
}

std::string agent_grant(const std::string & id, uint64_t question, const std::string & verdict) {
    return answer(id, ASK_CALL, question, verdict);
}

std::string agent_fill(const std::string & id, uint64_t question, const std::string & response) {
    return answer(id, ASK_FORM, question, response);
}

std::string agent_ran(const std::string & id, uint64_t question, const std::string & output, bool ok) {
    const json_mut   made = json_new();
    yyjson_mut_val * out  = yyjson_mut_obj(made.get());
    yyjson_mut_doc_set_root(made.get(), out);
    json_put(made.get(), out, "output", output);
    yyjson_mut_obj_add_bool(made.get(), out, "ok", ok);
    return answer(id, ASK_RUN, question, json_write(made));
}

void agent_attach() {
    log_info("Agent", "A page attaches, %zu attached", turn_attached(1));
}

void agent_detach() {
    const size_t pages = turn_attached(-1);
    log_info("Agent", "A page detaches, %zu attached", pages);
    if (pages) {
        return;
    }
    for (const auto & r : turns()) {
        std::lock_guard<std::mutex> lock(g_core);
        turn_left(r->t, pulse_now());
    }
    g_moved.notify_all();
}

bool agent_busy(const std::string & id) {
    return turn_of(id) != nullptr;
}

// a turn stops: the turn first, so it ends on the stop, then the work done
// for it, which ends at whatever step it stands
static void stop(running_t & r) {
    {
        std::lock_guard<std::mutex> lock(g_core);
        turn_stopped(r.t, pulse_now());
    }
    r.stop.stop();
    g_moved.notify_all();
}

void agent_stop(const std::string & id) {
    if (const auto r = turn_of(id)) {
        stop(*r);
    }
}

void agent_quit() {
    for (const auto & r : turns()) {
        stop(*r);
    }
}

std::string agent_command(const std::string & id, const std::string & input) {
    const auto r = take(id);
    if (!r) {
        return AGENT_BUSY;
    }
    {
        std::lock_guard<std::mutex> lock(g_core);
        turn_command(r->t, id, input, pulse_now());
    }
    quit_thread([r] { drive(r); });
    return "";
}

std::string agent_answer(const std::string &                                id,
                         const std::function<std::string(conversation &)> & user,
                         bool                                               compact) {
    const auto r = take(id);
    if (!r) {
        return AGENT_BUSY;
    }
    std::string why;
    {
        std::lock_guard<std::mutex> lock(g_core);
        why = turn_answer(r->t, id, user, compact, pulse_now());
    }
    if (!why.empty()) {
        leave(id);
        return why;
    }
    quit_thread([r] { drive(r); });
    return "";
}
