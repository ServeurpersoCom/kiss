// agent.cpp: the agent of the server, the host of the turn of each
// conversation: one thread per turn does the one thing the turn awaits, the
// tools of the MCP servers listed, a request sent, a pause, a tool run, the
// wait for the user, and hands back what came of it; what a page sends
// reaches the turn the same way

#include "lib/agent.h"

#include "lib/api.h"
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

// a turn as it runs: the turn itself, what stops the work done for it, and
// the MCP servers that failed in it, as they were named
struct running_t {
    turn                  t;
    api_stop              stop;
    std::set<std::string> down;
};

// the turn of each conversation
static std::mutex                                        g_mutex;
static std::map<std::string, std::shared_ptr<running_t>> g_turns;

// the lock every call of a turn is made under, one at a time, and what tells
// the thread of a turn that waits for the user that its turn moved
static std::mutex              g_core;
static std::condition_variable g_moved;

// a server as it is named: its name, url, headers and key
static std::string signature(const remote & r) {
    return r.name + "\n" + r.url + "\n" + r.headers + "\n" + r.value;
}

// the tools the MCP servers of a round list, those of each server in turn; a
// server that fails serves the tools it listed last, each call answering its
// error, and is not asked again in the turn, the turn holding it as it was
// named, so a new url, key or header tries it again; a failure logs once a
// turn
static std::vector<mcp_tool> list(running_t & r, const std::vector<remote> & servers) {
    std::vector<mcp_tool> listed;
    for (const remote & server : servers) {
        std::vector<mcp_tool> tools;
        if (r.down.count(signature(server))) {
            tools = mcp_kept(server);
        } else {
            try {
                tools = mcp_tools(server, r.stop);
            } catch (const std::exception & e) {
                if (r.stop.stopped) {
                    throw;
                }
                r.down.insert(signature(server));
                tools = mcp_kept(server);
                if (tools.empty()) {
                    log_error("Agent", "MCP server %s serves no tool: %s", server.name.c_str(), e.what());
                } else {
                    log_error("Agent", "MCP server %s serves the %zu tools it listed last: %s", server.name.c_str(),
                              tools.size(), e.what());
                }
            }
        }
        listed.insert(listed.end(), tools.begin(), tools.end());
    }
    return listed;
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

// the tools of the MCP servers the turn awaits, listed
static void preparing(running_t & r, uint64_t n) {
    std::vector<remote> servers;
    {
        std::lock_guard<std::mutex> lock(g_core);
        servers = r.t.set.servers;
    }
    try {
        const std::vector<mcp_tool> listed = list(r, servers);
        hand(r, [&](double now) { turn_prepared(r.t, n, now, listed); });
    } catch (const std::exception & e) {
        fail(r, n, e);
    }
}

// the request the turn awaits the answer of, sent, its answer handed as it
// comes
static void sending(running_t & r, uint64_t n) {
    turn &         t = r.t;
    remote_request sent;
    {
        std::lock_guard<std::mutex> lock(g_core);
        sent = turn_sent(t);
    }
    const std::string unanswered = api_send(
        sent, r.stop,
        [&](int status, const std::string & said, const api_headers & headers) {
            std::lock_guard<std::mutex> lock(g_core);
            return turn_head(t, n, status, said, headers);
        },
        [&](const char * piece, size_t size) {
            std::lock_guard<std::mutex> lock(g_core);
            return turn_piece(t, n, pulse_now(), piece, size);
        });
    hand(r, [&](double now) { turn_ended(t, n, now, unanswered); });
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
            case TURN_PICKING:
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
