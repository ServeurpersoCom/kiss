// agent.cpp: the agent of the server, the host of the turn of each
// conversation: one thread per turn does the one thing the turn awaits, a
// request sent, a pause, the file of the conversation written, a tool of this
// server run, the wait for the user, and hands back what came of it; what a
// page sends reaches the turn the same way

#include "lib/agent.h"

#include "engine/keychain.h"
#include "lib/api.h"
#include "lib/clock.h"
#include "lib/json.h"
#include "lib/log.h"
#include "lib/pulse.h"
#include "lib/quit.h"
#include "lib/random.h"
#include "lib/store.h"
#include "lib/tools.h"
#include "lib/turn.h"

#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>

// a turn as it runs: the turn itself, and what stops the work done for it
struct running_t {
    turn     t;
    api_stop stop;
};

// the turn of each conversation
static std::mutex                                        g_mutex;
static std::map<std::string, std::shared_ptr<running_t>> g_turns;

// the lock every call of a turn is made under, one at a time, and what tells
// the thread of a turn that waits for the user that its turn moved
static std::mutex              g_core;
static std::condition_variable g_moved;

// what the host did for the turn is over: a turn stopped meanwhile takes the
// stop, else what came of it, as fed tells the turn
static void hand(running_t & r, const std::function<void(double now)> & fed) {
    {
        std::lock_guard<std::mutex> lock(g_core);
        if (r.stop.stopped) {
            turn_stopped(r.t, clock_now());
        } else {
            fed(clock_now());
        }
    }
    g_moved.notify_all();
}

// what the host could not do for the turn
static void fail(running_t & r, uint64_t n, const std::exception & e) {
    const std::string why = turn_explain(e);
    hand(r, [&](double now) { turn_failed(r.t, n, now, why); });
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
            return turn_piece(t, n, clock_now(), piece, size);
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

// the file of the conversation the turn awaits, written
static void keeping(running_t & r, uint64_t n) {
    std::string id;
    {
        std::lock_guard<std::mutex> lock(g_core);
        id = r.t.id;
    }
    const std::string unkept = store_kept(id, keychain_known());
    hand(r, [&](double now) { turn_kept(r.t, n, now, unkept); });
}

// the tool of this server the turn awaits, run: its output handed as it
// comes, then what it answers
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
            case TURN_LISTING:
            case TURN_PICKING:
            case TURN_STREAMING:
            case TURN_CALLING:
                sending(*r, n);
                break;
            case TURN_PAUSING:
                pausing(*r, n);
                break;
            case TURN_KEEPING:
                keeping(*r, n);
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
        why = turn_answered(r->t, kind, question, said, clock_now());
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
        turn_left(r->t, clock_now());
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
        turn_stopped(r.t, clock_now());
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
        turn_command(r->t, id, input, clock_now(), random_seed());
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
        why = turn_answer(r->t, id, user, compact, clock_now(), random_seed());
    }
    if (!why.empty()) {
        leave(id);
        return why;
    }
    quit_thread([r] { drive(r); });
    return "";
}
