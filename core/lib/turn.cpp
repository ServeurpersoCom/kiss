// turn.cpp: one turn of the agent as it goes: each function takes what the
// host hands back, writes what it changes into the library, and leaves the
// turn awaiting the next thing

#include "lib/turn.h"

#include "engine/keychain.h"
#include "engine/parse.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "engine/seal.h"
#include "lib/compaction.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/log.h"
#include "lib/prompts-page.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>

// what a call the pages run answers once none is there
static const char * const NO_PAGE = "No page is attached";

// what a call that needs the user answers in a reply to a scheduled message
static const char * const ALONE = "Nobody is here to agree, this message was scheduled";

// the number of the last question asked, so every question of this host
// has its own and an answer names the one it settles: the moment it is asked,
// in milliseconds, or the next number free, so no question of a start
// before bore it and a page that kept one takes no other for it
static uint64_t g_asked = 0;

// the pages attached to this host
static std::atomic<size_t> g_pages{ 0 };

// One signature per endpoint, with a list for each path its protocols
// ask. The signature holds the key, so a new one replaces it.
struct model_lists {
    std::string                      signature;
    std::map<std::string, api_named> paths;
};

static std::map<std::string, model_lists> g_lists;

static const api_named & kept(const turn & t) {
    static const api_named none;
    const remote &         server = t.set.e.server;
    const auto             it     = g_lists.find(server.name);
    if (it == g_lists.end() || it->second.signature != remote_signature(server)) {
        return none;
    }
    const auto & paths = it->second.paths;
    const auto   list  = paths.find(t.set.e.speaks->models);
    return list == paths.end() ? none : list->second;
}

size_t turn_attached(int more) {
    return g_pages += more;
}

tool turn_page_tool() {
    tool t;
    t.suffix      = AGENT_CLIENT_TOOL;
    t.description = prompts_page_description(true);
    t.input       = prompts_page_input();
    return t;
}

std::string turn_explain(const std::exception & e) {
    const api_error * a = dynamic_cast<const api_error *>(&e);
    const std::string s = std::string(e.what()) + (a && !a->fix.empty() ? " -> " + a->fix : "");
    return starts_with(s, "http") ? s : capital(s);
}

// the pulse of a turn as every page following its conversation shows it
static void beat(turn & t) {
    const pulse & p = t.p;
    // A name can arrive one character at a time. Log the complete tool
    // when it runs, never its deltas.
    if (p.phase != t.reported || p.round != t.reported_round ||
        (p.phase != PHASE_CALLING && p.name != t.reported_name)) {
        const log_scope scope(turn_context(t));
        t.reported       = p.phase;
        t.reported_name  = p.name;
        t.reported_round = p.round;
        const bool named = !p.name.empty() && p.phase != PHASE_CALLING && p.phase != PHASE_RUNNING;
        log_debug("Core", "round=%d phase=%s%s%s at=%.0fms", p.round, p.phase.c_str(), named ? " name=" : "",
                  named ? p.name.c_str() : "", p.since - p.start);
    }
    library_turn(t.id, pulse_json(t.p, t.first, t.entry));
}

// the turn awaits the next thing, under a number of its own
static void await(turn & t, turn_state state) {
    t.state = state;
    t.awaited++;
}

// whether the turn awaits that thing under that number
static bool awaits(const turn & t, uint64_t n, turn_state state) {
    return t.state == state && t.awaited == n;
}

// the reply is gone, its conversation erased, which stops the turn
[[noreturn]] static void gone(turn & t) {
    t.stopped = true;
    throw api_error(TURN_STOPPED);
}

// the history, the reply last, read where the library holds it
static void reading(turn & t, const std::function<void(const std::vector<const conversation_entry *> &)> & read) {
    bool found = false;
    library_read(t.id, [&](const conversation & c) {
        const auto history = conversation_path(c, t.entry);
        found              = !history.empty();
        if (found) {
            read(history);
        }
    });
    if (!found) {
        gone(t);
    }
}

// the round the turn writes
static void round_read(turn & t, const std::function<void(const conversation_round &)> & read) {
    reading(t, [&](const std::vector<const conversation_entry *> & history) { read(history.back()->rounds[t.at]); });
}

// the call that goes, as the model wrote it
static conversation_call call_of(turn & t) {
    conversation_call out;
    round_read(t, [&](const conversation_round & r) { out = r.calls[t.call]; });
    return out;
}

// the reply grows; a reply gone, its conversation erased, stops the turn
static void grow(turn & t, const std::function<void(conversation_entry &)> & change) {
    if (!library_grow(t.id, t.entry, change)) {
        gone(t);
    }
}

// a write of a conversation that failed, told in the log, the turn going on
// with the conversation as the library holds it
static void logged(const std::string & id, const std::string & why) {
    if (!why.empty()) {
        log_error("Library", "Could not update conversation %s why=%s", conversation_shown(id).c_str(), why.c_str());
    }
}

// a question the turn asks the user, made its number and shown to every page
// following the conversation while it stands
static void ask(turn & t, double now, yyjson_mut_doc * made, const char * kind) {
    g_asked    = std::max(g_asked + 1, static_cast<uint64_t>(now));
    t.question = { kind, g_asked, now };
    yyjson_mut_obj_add_uint(made, yyjson_mut_doc_get_root(made), "question", t.question.number);
    library_asking(t.id, json_write(made));
}

// the question stands no more, the time it stood taken out of the pulse
static void withdraw(turn & t, double now) {
    library_asking(t.id, "");
    pulse_held(t.p, now - t.question.since);
    t.question = {};
    beat(t);
}

// the reply a turn writes after the entry from names, a message of the user
// it answers, or when it compacts, any entry it writes the summary of the
// history after, the reply holding so, appended with the path up to that
// entry; the message of what keeps it from it, empty once appended
static std::string reply(turn & t, double now, const std::function<std::string(conversation &)> & from) {
    return library_change(
        t.id,
        [&](conversation & c) {
            const std::string asked = from(c);
            const auto        e     = std::find_if(c.entries.begin(), c.entries.end(),
                                                   [&](const conversation_entry & x) { return x.id == asked; });
            if (e == c.entries.end() || (!t.compact && e->role != ROLE_USER)) {
                return "\"" + asked + "\" is not a message of the user";
            }
            conversation_entry r;
            r.role             = ROLE_ASSISTANT;
            r.compaction       = t.compact;
            const size_t index = conversation_append(c, asked, r, conversation_next(t.seed), now);
            t.entry            = c.entries[index].id;
            c.updated          = c.entries[index].time;
            return std::string();
        },
        LIBRARY_REPLY);
}

static void next_round(turn & t, double now, bool more);
static void next_call(turn & t, double now);
static void serve(turn & t, double now);
static void exchanged(turn & t, double now, const std::string & unanswered);
static void form(turn & t, double now, const std::string & server, const std::string & input);

static void begin(turn & t, double now);

// the first waiting message follows the entry the turn just wrote,
// even when another writer selected a different branch
static void rest(turn & t, double now, const std::string & parent) {
    if (!t.waiting.empty()) {
        const turn_waiting next = t.waiting.front();
        t.waiting.erase(t.waiting.begin());
        t.compact = false;
        const bool enters =
            reply(t, now, [&](conversation & c) {
                return c.entries[conversation_say(c, parent, next.text, next.id, now, {}, next.automation)].id;
            }).empty();
        if (!enters) {
            t.waiting.clear();
        }
        library_waiting(t.id, t.waiting);
        if (enters) {
            t.origin = next.origin;
            begin(t, now);
            return;
        }
    }
    library_turn(t.id, "");
    await(t, TURN_DONE);
}

// the reply starts: its clock, the tokens the last request held as the last
// turn kept them, and the rounds it makes at most
static void begin(turn & t, double now) {
    const log_scope scope(turn_context(t));
    t.reported.clear();
    log_info("Core", "Reply started");
    t.p     = pulse_start(now);
    t.round = 0;
    t.asked = t.compact;
    t.context.reset();
    library_read(t.id, [&](const conversation & c) {
        for (const conversation_entry * e : conversation_path(c, t.entry)) {
            // nobody came between a scheduled message and the automation after it
            if (e->role == ROLE_USER && !e->automation) {
                t.alone = !e->scheduled.empty();
            }
            if (e->role == ROLE_ASSISTANT && e->id != t.entry) {
                t.context = e->stats ? e->stats->context : std::nullopt;
            }
        }
    });
    engine_with([&](const engine_reader & config) { t.rounds = (size_t) std::stoi(*config.get("tools max-rounds")); });
    next_round(t, now, true);
}

// the line that ran alone enters after the thread with what it printed, the
// value of every secret it writes removed; one
// that asks to compact has the summary of the history written after it, as
// the same turn of the conversation
static void lined(turn & t, double now, const std::string & output, bool ok, bool compact) {
    conversation_entry e;
    e.role   = ROLE_CLI;
    e.input  = engine_redact(t.line);
    e.output = output;
    e.ok     = ok;
    logged(t.id, library_change(
                     t.id,
                     [&](conversation & c) {
                         conversation_append(c, c.leaf, std::move(e), t.first, now);
                         return std::string();
                     },
                     LIBRARY_UPDATE));
    log_info("Core", "Command %s in %.0fms", ok ? "done" : "failed", now - t.p.start);
    t.lining  = false;
    t.compact = compact && !t.stopped;
    if (t.compact && reply(t, now, [&](conversation &) { return t.first; }).empty()) {
        begin(t, now);
        return;
    }
    rest(t, now, t.first);
}

// the automation due once the reply ended, the lowest whose number the messages
// of the user in the thread reached and that wrote none of them, its {title}
// the one of the conversation
static std::optional<turn_waiting> automation(turn & t) {
    std::map<size_t, std::string> all;
    engine_with([&](const engine_reader & config) {
        for (const std::string & count : config.names("chat")) {
            all[std::stoull(count)] = config.get("chat automation", count).value_or("");
        }
    });
    std::optional<turn_waiting> due;
    library_read(t.id, [&](const conversation & c) {
        size_t said = 0;
        for (const conversation_entry * e : conversation_path(c, t.entry)) {
            said += e->role == ROLE_USER && !e->automation;
            all.erase(e->automation);
        }
        if (!all.empty() && all.begin()->first <= said) {
            const std::string text = prompts_marked(all.begin()->second, {
                                                                             { "title", c.title }
            });
            due                    = turn_waiting{ conversation_next(t.seed), text, t.origin, all.begin()->first };
        }
    });
    return due;
}

// the reply ends: after a stop no call runs, and the reply keeps what settled
// before it, with what it spent once it streamed anything and the tokens its
// last request held; a line that ran alone ends on what went wrong, and what
// went wrong drops the messages that waited; why tells the log of an error
// that quotes what an endpoint wrote
static void finish(turn & t, double now, const std::optional<std::string> & error, const std::string & why = "") {
    const log_scope scope(turn_context(t));
    t.mcp = {};
    t.live.reset();
    if (!t.question.kind.empty()) {
        withdraw(t, now);
    }
    if (error && !t.waiting.empty()) {
        t.waiting.clear();
        library_waiting(t.id, t.waiting);
    }
    if (t.lining) {
        lined(t, now, error.value_or(""), false, false);
        return;
    }
    std::optional<conversation_stats> spent = pulse_stats(t.p, now);
    if (spent) {
        spent->context = t.context;
    }
    // a call stopped once sent keeps what it showed and the line that says it
    // stopped, within the budget of a call
    size_t output = 0;
    engine_with([&](const engine_reader & config) { output = (size_t) std::stoull(*config.get("tools max-output")); });
    logged(t.id, library_change(
                     t.id,
                     [&](conversation & c) {
                         for (conversation_entry & e : c.entries) {
                             if (e.id == t.entry) {
                                 for (conversation_round & held : e.rounds) {
                                     for (conversation_call & call : held.calls) {
                                         if (call.sent && !call.ok) {
                                             call.result = output_bounded(conversation_stopped(call.result), output);
                                             call.ok     = false;
                                         }
                                     }
                                 }
                                 // a refusal drops this round alone, earlier calls stand
                                 if (t.state == TURN_STREAMING && !t.reply.refusal.empty()) {
                                     e.rounds.pop_back();
                                 }
                                 e.rounds = conversation_settled(e.rounds);
                                 e.error  = error;
                                 if (spent) {
                                     e.stats = *spent;
                                 }
                             }
                         }
                         return std::string();
                     },
                     LIBRARY_FINISH));
    const bool failed = error && !t.stopped;
    log_at(failed ? LOG_ERROR : LOG_INFO, "Core", "Reply %s phase=%s system=%.0fms%s%s",
           t.stopped ? "stopped" :
           failed    ? "failed" :
                       "done",
           t.p.phase.c_str(), now - t.p.start, failed ? " why=" : "",
           !failed     ? "" :
           why.empty() ? error->c_str() :
                         why.c_str());
    // an automation enters as a message that waited, those of the user first
    if (!error && !t.compact && t.waiting.empty()) {
        if (const auto due = automation(t)) {
            t.waiting.push_back(*due);
        }
    }
    rest(t, now, t.entry);
}

// what the turn makes of what its host hands back: anything it throws ends
// the turn on it, a turn the user stopped on that
template <typename F> static void step(turn & t, double now, F && made) {
    const log_scope scope(turn_context(t));
    try {
        made();
    } catch (const std::exception & e) {
        finish(t, now, t.stopped ? TURN_STOPPED : turn_explain(e), api_why(e));
    }
}

// the round as the running configuration sets it now; a server the
// configuration no longer names is forgotten
static void configure(turn & t) {
    turn_round & set = t.set;
    set              = {};
    set.taken        = { AGENT_CLIENT_TOOL };
    library_read(t.id, [&](const conversation & c) { set.chosen = c.model; });
    words_t named;
    engine_with([&](const engine_reader & config) {
        set.endpoints = models_endpoints(config);
        if (set.chosen.empty()) {
            set.chosen = config.get(CHAT_MODEL).value_or("");
        } else {
            set.chosen_by = CONVERSATION_MODEL;
        }
        set.system = config.get("chat system-prompt").value_or("");
        for (const std::string & name : config.names("mcp")) {
            set.servers.push_back(remote_of(config, "mcp", name, BEARER));
            named.push_back(name);
        }
        const engine_module * m = find_module("models");
        for (const std::string & item : config.names("models")) {
            for (const engine_key & k : m->keys) {
                const auto v = config.get("models " + k.name, item);
                if (!v) {
                    continue;
                }
                if (k.name == COMPACTION_TRIGGER) {
                    set.triggers[item] = std::stod(*v);
                } else if (k.name == COMPACTION_PRESERVE) {
                    set.preserves[item] = std::stoi(*v);
                } else {
                    set.parameters[item].emplace_back(k.name, k.kind == ENGINE_NUMBER ? *v : json_quote(*v));
                }
            }
        }
        for (tool & own : tools_list(config)) {
            set.taken.insert(own.suffix);
            if (config.get("tools use", own.suffix).value_or(USE_NEVER) != USE_NEVER) {
                set.tools.push_back(std::move(own));
            }
        }
        set.pages = turn_attached() > 0 && config.get("tools use", AGENT_CLIENT_TOOL).value_or(USE_NEVER) != USE_NEVER;
    });
    for (auto it = g_lists.begin(); it != g_lists.end();) {
        const auto names = [&](const endpoint & e) {
            return e.server.name == it->first;
        };
        it = std::none_of(set.endpoints.begin(), set.endpoints.end(), names) ? g_lists.erase(it) : std::next(it);
    }
    mcp_forget(named);
}

// the next round, rounds streamed until a round calls nothing or a message
// waits
static void next_round(turn & t, double now, bool more) {
    if (!more) {
        finish(t, now, std::nullopt);
        return;
    }
    if (t.round >= t.rounds) {
        finish(t, now, "Stopped after " + std::to_string(t.round) + " tool rounds");
        return;
    }
    t.p.round = (int) t.round + 1;
    pulse_mark(t.p, PHASE_PREPARING, "", now);
    beat(t);
    step(t, now, [&] {
        configure(t);
        serve(t, now);
    });
}

// the request of the round asked of its endpoint with these messages, written
// while the history they read stands under the library
static void asks(turn & t, std::vector<conversation_message> messages, const words_t & secrets) {
    api_request request = t.request;
    request.messages    = std::move(messages);
    t.reply             = reply_ask(t.set.e, request, secrets);
}

// All latencies in a round refer to the attempt that delivered it.
static void start_request(turn & t) {
    t.sent_at = -1;
    t.head_at = -1;
    t.body_at = -1;
    log_debug("HTTP", "Send endpoint=%s round=%d attempt=%d bytes=%zu", t.set.e.server.name.c_str(), t.p.round,
              t.reply.attempt, t.reply.sent.body.size());
    await(t, TURN_STREAMING);
}

// the round streamed into the reply, the history compacted as it stands; a
// turn that compacts wrote the summary alone
static void stream(turn & t, double now) {
    // a summary requested by a tool belongs to this reply, before
    // the next message enters
    const bool close = t.compact || (t.asked && !t.waiting.empty());
    t.asked          = false;
    t.context.reset();
    if (close) {
        finish(t, now, std::nullopt);
        return;
    }
    const endpoint & e       = t.set.e;
    const words_t    secrets = keychain_secrets();
    reading(t, [&](const std::vector<const conversation_entry *> & history) {
        asks(t, compaction_compacted(history), secrets);
    });
    log_info("Core", "round=%d endpoint=%s model=%s", t.p.round, e.server.name.c_str(), t.set.model.c_str());

    pulse_mark(t.p, PHASE_CONNECTING, e.server.name, now);
    beat(t);
    grow(t, [&](conversation_entry & x) {
        x.rounds.emplace_back();
        t.at = x.rounds.size() - 1;
    });
    t.calls.clear();
    t.usage.reset();
    t.summary = false;
    start_request(t);
}

// the summary the steps a request folds go into, streamed into a round of the
// reply that keeps the steps it does not fold
static void summarize(turn & t, double now, int kept) {
    const endpoint & e = t.set.e;
    log_info("Core", "Compacting round=%d kept=%d", t.p.round, kept);
    pulse_mark(t.p, PHASE_COMPACTING, e.server.name, now);
    beat(t);
    grow(t, [&](conversation_entry & x) {
        conversation_round r;
        r.kept    = kept;
        r.folding = true;
        x.rounds.push_back(r);
        t.at = x.rounds.size() - 1;
    });
    t.usage.reset();
    t.cut     = false;
    t.summary = true;
    start_request(t);
}

// the tools the MCP servers of the round listed, each named as the model
// sees it, those its item does not turn off served; a name prefixed and a
// tool left out log once a turn, a tool left out as an error
static void name(turn & t) {
    std::vector<mcp_tool> listed;
    listed.swap(t.set.served);
    engine_with([&](const engine_reader & config) {
        for (mcp_tool & served : listed) {
            served.served = mcp_unique(t.set.taken, served.server, served.name);
            served.item   = mcp_item(served.server, served.name);
            if (served.served != served.name) {
                const std::string told =
                    "MCP server " + served.server + ": " +
                    (served.served.empty() ? mcp_left_out(served.server, served.name) :
                                             "tool " + served.name + " served as " + served.served);
                if (t.renamed.insert(told).second) {
                    if (served.served.empty()) {
                        log_error("MCP", "Invalid tool from %s", served.server.c_str());
                    } else {
                        log_info("MCP", "%s", told.c_str());
                    }
                }
            }
            if (!served.served.empty() && config.get("tools use", served.item).value_or(USE_NEVER) != USE_NEVER) {
                t.set.served.push_back(served);
            }
        }
    });
}

// the request of the round, from what it read and picked, what its endpoint
// lists of the model in it when its protocol reads it; the history first
// compacted when the last request held as many tokens as the trigger of the
// model, or when asked; a turn that compacts fails when no step lies past
// the preserved ones
static void compose(turn & t, double now) {
    const turn_round & set  = t.set;
    const std::string  item = set.e.server.name + MODEL_SEPARATOR + set.model;
    t.request               = {};
    t.request.model         = set.model;
    t.request.system        = set.system;
    if (set.e.speaks->described) {
        t.request.info = models_described(kept(t), set.model);
    }
    const auto parameters = set.parameters.find(item);
    if (parameters != set.parameters.end()) {
        t.request.parameters = parameters->second;
    }
    for (const tool & own : set.tools) {
        t.request.tools.push_back({ own.suffix, own.description, own.input });
    }
    if (set.pages) {
        const tool page = turn_page_tool();
        t.request.tools.push_back({ page.suffix, page.description, page.input });
    }
    for (const mcp_tool & served : set.served) {
        t.request.tools.push_back({ served.served, served.description, served.input });
    }
    const auto trigger  = set.triggers.find(item);
    const auto preserve = set.preserves.find(item);
    if (t.asked || (trigger != set.triggers.end() && t.context && *t.context >= trigger->second)) {
        const words_t      secrets = keychain_secrets();
        std::optional<int> kept;
        reading(t, [&](const std::vector<const conversation_entry *> & history) {
            const auto fold = compaction_folding(history, preserve == set.preserves.end() ? 0 : preserve->second);
            if (fold) {
                kept = fold->kept;
                asks(t, fold->messages, secrets);
            }
        });
        if (t.compact && !kept) {
            throw api_error("Nothing to compact");
        }
        if (kept) {
            summarize(t, now, *kept);
            return;
        }
    }
    stream(t, now);
}

// the server a round waits for before it streams, told as the configuration
// names it: mcp sandbox, endpoints prod
static void waits(turn & t, double now, const char * module, const std::string & name) {
    pulse_mark(t.p, PHASE_PREPARING, std::string(module) + " " + name, now);
    beat(t);
}

// the endpoint and the model of the round picked; the endpoint lists its
// models first when the round reads them: its one model while chat model
// names none, and what it says of the model when its protocol reads it,
// unless it listed some before
static void pick(turn & t, double now) {
    const auto named = models_pick(t.set.endpoints, t.set.chosen, t.set.chosen_by);
    t.set.e          = named.first;
    t.set.model      = named.second;
    t.models         = models_ask(t.set.e);
    if (t.set.model.empty() || (t.set.e.speaks->described && kept(t).empty())) {
        waits(t, now, "endpoints", t.set.e.server.name);
        await(t, TURN_PICKING);
        return;
    }
    compose(t, now);
}

// the models the endpoint lists came: the one it lists is
// the model of a round chat model names none for
static void picked(turn & t, double now, const std::string & unanswered) {
    api_named         models    = models_end(t.models, unanswered);
    const remote &    server    = t.set.e.server;
    model_lists &     lists     = g_lists[server.name];
    const std::string signature = remote_signature(server);
    if (lists.signature != signature) {
        lists = { signature, {} };
    }
    log_debug("Core", "Cached %zu models of %s", models.size(), server.name.c_str());
    lists.paths[t.set.e.speaks->models] = std::move(models);
    if (t.set.model.empty()) {
        t.set.model = models_only(kept(t));
    }
    compose(t, now);
}

// a server as it is named: its name, and what a request to it goes with
static std::string signature(const remote & r) {
    return r.name + "\n" + remote_signature(r);
}

// the tools a server of the round listed join those of the round
static void take(turn & t, const std::vector<mcp_tool> & tools) {
    t.set.served.insert(t.set.served.end(), tools.begin(), tools.end());
    t.set.listed++;
}

// the MCP servers of the round list their tools, one after the other: a
// server whose session stands gives them at once, one that failed in the turn
// the tools it listed last; once every server listed, its tools are named and
// the model picked
static void serve(turn & t, double now) {
    while (t.set.listed < t.set.servers.size()) {
        const remote & server = t.set.servers[t.set.listed];
        if (t.down.count(signature(server))) {
            take(t, mcp_kept(server));
            continue;
        }
        t.mcp = mcp_ask(server);
        if (t.mcp.state != MCP_DONE) {
            waits(t, now, "mcp", server.name);
            await(t, TURN_LISTING);
            return;
        }
        log_debug("MCP", "Reusing %zu tools of %s", t.mcp.tools.size(), server.name.c_str());
        take(t, t.mcp.tools);
    }
    name(t);
    pick(t, now);
}

// an exchange with the server asked for its tools ended: the next one is
// awaited, or the server listed them and the next server goes; a server that
// fails serves the tools it listed last, each call answering its error, and
// is not asked again in the turn, the turn holding it as it was named, so a
// new url, key or header tries it again; a failure logs once a turn
static void listed(turn & t, double now, const std::string & unanswered) {
    const remote & server = t.set.servers[t.set.listed];
    try {
        mcp_end(t.mcp, unanswered);
    } catch (const std::exception & e) {
        t.down.insert(signature(server));
        const std::vector<mcp_tool> last = mcp_kept(server);
        log_error("MCP", "Listing %s failed cached=%zu why=%s", server.name.c_str(), last.size(), api_why(e).c_str());
        take(t, last);
        serve(t, now);
        return;
    }
    if (t.mcp.state != MCP_DONE) {
        await(t, TURN_LISTING);
        return;
    }
    take(t, t.mcp.tools);
    serve(t, now);
}

const remote_request & turn_sent(turn & t, double now) {
    if (t.state == TURN_STREAMING && t.sent_at < 0) {
        t.sent_at = now;
    }
    switch (t.state) {
        case TURN_LISTING:
        case TURN_CALLING:
            return t.mcp.exchange.sent;
        case TURN_PICKING:
            return t.models.sent;
        default:
            return t.reply.sent;
    }
}

bool turn_head(turn & t, uint64_t n, double now, int status, const std::string & said, const api_headers & headers) {
    if (t.awaited != n) {
        return false;
    }
    if (t.state == TURN_STREAMING) {
        t.head_at = now;
    }
    switch (t.state) {
        case TURN_LISTING:
        case TURN_CALLING:
            return mcp_head(t.mcp, status, said, headers);
        case TURN_PICKING:
            models_head(t.models, status, said, headers);
            return true;
        case TURN_STREAMING:
            {
                const bool more = reply_head(t.reply, status, said, headers);
                if (more && status == HTTP_OK && !t.summary) {
                    pulse_mark(t.p, PHASE_WAITING, t.set.e.server.name, now);
                    beat(t);
                }
                return more;
            }
        default:
            return false;
    }
}

// a delta on the clock of the turn: the model begins when its endpoint tells
// it, and the delta is a chunk, one that writes something or not
static void timed(turn & t, const api_delta & d, bool token, double now) {
    if (d.begun) {
        pulse_begin(t.p, now);
    }
    pulse_chunk(t.p, token, now);
}

// a delta of the summary, written into its round
static void summarized(turn & t, double now, const api_delta & d) {
    const std::string & name = t.set.e.server.name;
    if (d.usage) {
        t.usage = d.usage;
    }
    t.cut = t.cut || d.cut;
    timed(t, d, !d.content.empty() || !d.reasoning.empty(), now);
    if (d.content.empty() && d.reasoning.empty()) {
        return;
    }
    pulse_mark(t.p, PHASE_COMPACTING, name, now);
    grow(t, [&](conversation_entry & x) {
        x.rounds[t.at].reasoning += d.reasoning;
        x.rounds[t.at].text += d.content;
    });
    beat(t);
}

// a delta of the round, written into it: its thinking, its text, the items
// its protocol needs back, and its calls piece by piece
static void streamed(turn & t, double now, const api_delta & d) {
    if (d.usage) {
        t.usage = d.usage;
    }
    if (d.context) {
        t.context = d.context;
    }
    timed(t, d, !d.content.empty() || !d.reasoning.empty() || !d.calls.empty(), now);
    // Messages and Responses tell when the model begins, before it writes
    // anything. Other protocols go straight from waiting to the first output.
    if (d.begun && t.p.phase == PHASE_WAITING) {
        pulse_mark(t.p, PHASE_GENERATING, "", now);
        beat(t);
    }
    if (d.content.empty() && d.reasoning.empty() && d.calls.empty() && d.opaque.empty()) {
        return;
    }
    if (!d.reasoning.empty()) {
        pulse_mark(t.p, PHASE_THINKING, "", now);
    }
    if (!d.content.empty()) {
        pulse_mark(t.p, PHASE_WRITING, "", now);
    }
    // the call the stream writes now
    std::string calling;
    grow(t, [&](conversation_entry & x) {
        conversation_round & round = x.rounds[t.at];
        round.reasoning += d.reasoning;
        round.text += d.content;
        if (!d.opaque.empty()) {
            // an item the protocol needs back, after those of the round
            if (!round.opaque) {
                round.opaque = conversation_opaque{ t.set.e.speaks->name, JSON_LIST };
            }
            std::string & items = round.opaque->items;
            items.insert(items.size() - 1, (items == JSON_LIST ? "" : ",") + d.opaque);
        }
        for (const api_call_piece & piece : d.calls) {
            if (!t.calls.count(piece.index)) {
                conversation_call c;
                c.id = "call-" + std::to_string(t.round) + "-" + std::to_string(piece.index);
                round.calls.push_back(c);
                t.calls[piece.index] = round.calls.size() - 1;
            }
            conversation_call & c = round.calls[t.calls[piece.index]];
            if (!piece.id.empty()) {
                c.id = piece.id;
            }
            c.name += piece.name;
            c.args += piece.args;
            calling = c.name;
        }
    });
    if (!d.calls.empty()) {
        pulse_mark(t.p, PHASE_CALLING, calling, now);
    }
    beat(t);
}

// the output of the call as it comes, in the call while it runs, so every
// page following the conversation shows it
static void show(turn & t, const std::string & shown) {
    if (!shown.empty()) {
        library_grow(t.id, t.entry, [&](conversation_entry & e) { e.rounds[t.at].calls[t.call].result += shown; });
    }
}

bool turn_piece(turn & t, uint64_t n, double now, const char * piece, size_t size) {
    if (t.awaited != n) {
        return false;
    }
    switch (t.state) {
        case TURN_LISTING:
            return mcp_piece(t.mcp, piece, size, nullptr);
        case TURN_CALLING:
            // what a tool of an MCP server gives as it runs, as whole lines, a
            // text the user typed in a form of an MCP server sealed as it
            // comes too
            return mcp_piece(t.mcp, piece, size,
                             [&](const std::string & text) { show(t, seal_text(t.live->add(text), t.mcp.typed)); });
        case TURN_PICKING:
            models_piece(t.models, piece, size);
            return true;
        case TURN_STREAMING:
            // A keepalive or a partial event can precede both the start
            // signal and the first useful delta.
            if (size && t.body_at < 0) {
                t.body_at = now;
            }
            return reply_piece(t.reply, piece, size, [&](const api_delta & d) {
                if (t.summary) {
                    summarized(t, now, d);
                } else {
                    streamed(t, now, d);
                }
            });
        default:
            return false;
    }
}

// the attempt of the reply ended: the endpoint asked again after its pause,
// or the reply whole, the summary folding the history then, or the calls of
// the round going
static void replied(turn & t, double now, const std::string & unanswered) {
    const endpoint & e     = t.set.e;
    const auto       again = reply_end(t.reply, unanswered);
    if (again) {
        // the endpoint asked again, the clock running since it first failed
        log_info("Core", "Retry endpoint=%s status=%d attempt=%d/%d pause=%.0fms", e.server.name.c_str(), again->status,
                 again->attempt, again->attempts, again->pause * 1000);
        pulse_retry(t.p, e.server.name, again->status, again->attempt, again->attempts, now);
        beat(t);
        t.pause = again->pause;
        await(t, TURN_PAUSING);
        return;
    }
    const double begun = t.p.begun;
    const double first = t.p.first;
    pulse_close(t.p, t.usage);
    if (log_enabled(LOG_INFO)) {
        const auto delay = [&](double at) -> std::string {
            return at < 0 || t.sent_at < 0 ? "-" : std::to_string((long long) std::llround(at - t.sent_at)) + "ms";
        };
        // the count of the endpoint alone, never the estimate of the pulse
        const std::string tokens = t.usage ? std::to_string(std::llround(*t.usage)) : "-";
        log_info("Core", "round=%d %s=%s/%s attempt=%d headers=%s body=%s start=%s first=%s elapsed=%s tokens=%s",
                 t.p.round, t.summary ? "summary" : "model", e.server.name.c_str(), t.set.model.c_str(),
                 t.reply.attempt, delay(t.head_at).c_str(), delay(t.body_at).c_str(), delay(begun).c_str(),
                 delay(first).c_str(), delay(now).c_str(), tokens.c_str());
    }
    // the request holds the whole history: it leaves once answered
    std::string().swap(t.reply.sent.body);
    if (!t.reply.refusal.empty()) {
        finish(t, now, t.reply.refusal, "the model refused");
        return;
    }
    if (t.summary) {
        // a summary runs no call, and one the output limit cuts, or that
        // writes nothing, fails the turn
        if (t.cut) {
            throw api_error("Endpoint " + e.server.name + " cut the summary at its output limit");
        }
        bool wrote = false;
        round_read(t, [&](const conversation_round & r) { wrote = !r.text.empty(); });
        if (!wrote) {
            throw api_error("Endpoint " + e.server.name + " wrote no summary");
        }
        grow(t, [&](conversation_entry & x) { x.rounds[t.at].folding = false; });
        stream(t, now);
        return;
    }
    round_read(t, [&](const conversation_round & r) {
        t.count = r.calls.size();
        if (!t.count && r.text.empty()) {
            const std::string why = t.reply.stop.empty() ? "" : " (" + t.reply.stop + ")";
            throw api_error("Endpoint " + e.server.name + " wrote no text or tool call" + why);
        }
    });
    t.call = 0;
    next_call(t, now);
}

void turn_ended(turn & t, uint64_t n, double now, const std::string & unanswered) {
    if (t.awaited != n) {
        return;
    }
    step(t, now, [&] {
        switch (t.state) {
            case TURN_LISTING:
                listed(t, now, unanswered);
                break;
            case TURN_PICKING:
                picked(t, now, unanswered);
                break;
            case TURN_STREAMING:
                replied(t, now, unanswered);
                break;
            case TURN_CALLING:
                exchanged(t, now, unanswered);
                break;
            default:
                break;
        }
    });
}

void turn_woken(turn & t, uint64_t n, double now) {
    if (awaits(t, n, TURN_PAUSING)) {
        const log_scope scope(turn_context(t));
        start_request(t);
    }
}

// the outcome of the call enters it, with its arguments as the conversation
// keeps them; a tool that answers a failure did its work, why tells the one
// that could not
static void settle(turn &                                  t,
                   const std::string &                     result,
                   bool                                    ok,
                   const std::vector<conversation_image> & images,
                   const std::string &                     why = "") {
    log_at(why.empty() ? LOG_INFO : LOG_ERROR, "Tools", "%s %s bytes=%zu images=%zu%s%s",
           t.tool.item.empty() ? "unknown" : t.p.name.c_str(), ok ? "done" : "failed", result.size(), images.size(),
           why.empty() ? "" : " why=", why.c_str());
    grow(t, [&](conversation_entry & e) {
        conversation_call & x = e.rounds[t.at].calls[t.call];
        x.args                = t.tool.kept;
        x.result              = result;
        x.ok                  = ok;
        x.images              = images;
    });
}

// the call settled, the next one goes
static void called(turn & t, double now) {
    log_debug("Tools", "round=%d call=%zu elapsed=%.0fms", t.p.round, t.call + 1, now - t.p.since);
    t.call++;
    next_call(t, now);
}

// the arguments of the call as its tool reads them, none when it wrote none
// or what does not read
static yyjson_val * arguments(const turn & t, const json_doc & doc) {
    return t.tool.args.empty() || !doc ? nullptr : yyjson_doc_get_root(doc.get());
}

// the MCP server asked for the call, as it stands: an exchange with it is
// awaited, or the user is asked the input it asks for, or what it answered
// enters the call, within the budget of a call
static void calling(turn & t, double now, const std::string & why = "") {
    switch (t.mcp.state) {
        case MCP_DONE:
            settle(t, seal_text(output_bounded(t.mcp.outcome.text, t.budget), t.mcp.typed), t.mcp.outcome.ok,
                   t.mcp.outcome.images, why);
            t.mcp = {};
            t.live.reset();
            called(t, now);
            break;
        case MCP_ASKING:
            if (t.alone) {
                mcp_answered(t.mcp, std::string("{\"action\":\"") + MCP_CANCEL + "\"}");
                calling(t, now);
                break;
            }
            form(t, now, t.tool.server->name, mcp_input(t.mcp));
            await(t, TURN_FILLING);
            break;
        default:
            await(t, TURN_CALLING);
            break;
    }
}

// an exchange with the server asked for the call ended; a server that does
// not answer answers its error
static void exchanged(turn & t, double now, const std::string & unanswered) {
    std::string why;
    try {
        mcp_end(t.mcp, unanswered);
    } catch (const std::exception & e) {
        t.mcp.outcome.text = e.what();
        why                = api_why(e);
    }
    calling(t, now, why);
}

// the call goes to its tool: its arguments checked, then the call written as
// sent, the file of the conversation awaited before it runs
static void send(turn & t, double now) {
    turn_tool &       x       = t.tool;
    const json_doc    doc     = json_read(x.args);
    yyjson_val *      args    = arguments(t, doc);
    const std::string refused = x.own ? tools_check(*x.own, args) : x.paged ? tools_check(turn_page_tool(), args) : "";
    if (!refused.empty()) {
        settle(t, refused, false, {}, refused);
        called(t, now);
        return;
    }
    grow(t, [&](conversation_entry & e) { e.rounds[t.at].calls[t.call].sent = true; });
    library_keep(t.id);
    await(t, TURN_KEEPING);
}

// the file of the conversation holds the call as sent, or the call does not
// run: the pages run theirs, an MCP server is asked for its own, the host
// runs any other
static void sent(turn & t, double now) {
    turn_tool &    x    = t.tool;
    const json_doc doc  = json_read(x.args);
    yyjson_val *   args = arguments(t, doc);

    const std::string unkept = library_unwritten(t.id);
    if (!unkept.empty()) {
        logged(t.id, unkept);
        settle(t, "The conversation is not written: " + unkept, false, {});
        called(t, now);
        return;
    }
    log_info("Tools", "Running %s", call_of(t).name.c_str());
    if (x.paged) {
        // the lines of the call each attached page runs on its own
        // configuration, the first answer winning; once no page is attached
        // it answers so
        log_info("Tools", "Waiting for a page");
        if (!turn_attached()) {
            settle(t, NO_PAGE, false, {}, NO_PAGE);
            called(t, now);
            return;
        }
        const json_mut   made = json_new();
        yyjson_mut_val * q    = yyjson_mut_obj(made.get());
        yyjson_mut_doc_set_root(made.get(), q);
        yyjson_mut_obj_add_str(made.get(), q, "kind", ASK_RUN);
        json_put(made.get(), q, "lines", json_text(yyjson_obj_get(args, "lines")));
        ask(t, now, made.get(), ASK_RUN);
        await(t, TURN_PAGING);
        return;
    }
    if (x.server) {
        // whole lines, as many as the call shows, and what the model reads of
        // what the server answers, within the budget of a call
        size_t shown = 0;
        engine_with([&](const engine_reader & config) {
            t.budget = (size_t) std::stoull(*config.get("tools max-output"));
            shown    = (size_t) std::stoull(*config.get("tools max-shown"));
        });
        t.live.emplace(shown);
        t.mcp = mcp_ask(*x.server, x.bare, x.args.empty() ? JSON_OBJECT : x.args);
        calling(t, now);
        return;
    }
    x.typed = {};
    await(t, TURN_RUNNING);
}

// the arguments of a call of a config tool as the conversation keeps them:
// the value of every secret its lines write removed, so none the model wrote
// stays in the history
static std::string redacted(yyjson_val * args) {
    const json_mut   kept = json_new();
    yyjson_mut_val * root = args ? yyjson_val_mut_copy(kept.get(), args) : yyjson_mut_obj(kept.get());
    yyjson_mut_doc_set_root(kept.get(), root);
    yyjson_val * lines = yyjson_obj_get(args, "lines");
    if (yyjson_is_str(lines)) {
        const std::string safe = engine_redact(yyjson_get_str(lines));
        yyjson_mut_obj_replace(root, yyjson_mut_str(kept.get(), "lines"),
                               yyjson_mut_strncpy(kept.get(), safe.data(), safe.size()));
    }
    return json_write(kept);
}

// a call of the round: it reaches a tool not off as the configuration stands
// when it goes, with arguments it reads as an object, kept as the
// conversation keeps them; a tool set to ask asks the user first
static void call(turn & t, double now) {
    const conversation_call made = call_of(t);
    turn_tool &             x    = t.tool;
    std::string             use;
    const bool              pages = turn_attached() > 0;
    x                             = {};
    x.args                        = made.args;
    engine_with([&](const engine_reader & config) {
        for (tool & own : tools_list(config)) {
            const std::string u = config.get("tools use", own.suffix).value_or(USE_NEVER);
            if (own.suffix == made.name && u != USE_NEVER) {
                x.item = own.suffix;
                x.own  = std::move(own);
                use    = u;
            }
        }
        const std::string paging = config.get("tools use", AGENT_CLIENT_TOOL).value_or(USE_NEVER);
        if (!x.own && pages && made.name == AGENT_CLIENT_TOOL && paging != USE_NEVER) {
            x.paged = true;
            x.item  = AGENT_CLIENT_TOOL;
            use     = paging;
        }
        for (const mcp_tool & served : t.set.served) {
            const std::string u = config.get("tools use", served.item).value_or(USE_NEVER);
            if (!x.own && !x.paged && !x.server && served.served == made.name && u != USE_NEVER &&
                config.get("mcp url", served.server)) {
                x.server = remote_of(config, "mcp", served.server, BEARER);
                x.item   = served.item;
                x.bare   = served.name;
                use      = u;
            }
        }
    });
    const json_doc doc   = json_read(x.args);
    const bool     known = x.own || x.paged || x.server;
    if (!known || (!x.args.empty() && !yyjson_is_obj(arguments(t, doc)))) {
        x.kept                = JSON_OBJECT;
        const std::string why = known ? "The arguments are not a JSON object" : "Unknown tool \"" + made.name + "\"";
        settle(t, why, false, {}, why);
        called(t, now);
        return;
    }
    x.kept = (x.own && x.own->suffix == TOOL_CONFIG) || x.paged ? redacted(arguments(t, doc)) : x.args;
    // a page asks its user what the lines it runs need
    if (t.alone && (use != USE_ALWAYS || x.paged)) {
        settle(t, ALONE, false, {}, ALONE);
        called(t, now);
        return;
    }
    if (use != USE_ALWAYS) {
        const json_mut   asked = json_new();
        yyjson_mut_val * q     = yyjson_mut_obj(asked.get());
        yyjson_mut_doc_set_root(asked.get(), q);
        yyjson_mut_obj_add_str(asked.get(), q, "kind", ASK_CALL);
        json_put(asked.get(), q, "tool", made.name);
        json_put(asked.get(), q, "args", x.kept);
        log_info("Tools", "Waiting for approval of %s", made.name.c_str());
        ask(t, now, asked.get(), ASK_CALL);
        await(t, TURN_GRANTING);
        return;
    }
    send(t, now);
}

// the next call of the round, the next round once every call ran
static void next_call(turn & t, double now) {
    if (t.call == t.count) {
        t.round++;
        next_round(t, now, t.count > 0 && (t.waiting.empty() || t.asked));
        return;
    }
    pulse_mark(t.p, PHASE_RUNNING, call_of(t).name, now);
    // each call has its own clock, one after another of the same tool too
    t.p.since = now;
    beat(t);
    call(t, now);
}

// the tool of the call turned on for good, as the line of an administrator
// that says so: the batch asks what the tools serve, and the turn answers the
// one item it holds, that of the call, which its round served
static void always(const turn & t) {
    const std::string line = "set tools use " + quote(t.tool.item) + " " + USE_ALWAYS;
    engine_answers    answers;
    engine_wants      wants;
    engine_attempt(line, ENGINE_ADMIN, {}, "", {}, answers, wants);
    if (wants.sources.empty()) {
        return;
    }
    for (const engine_asked & asked : wants.sources) {
        answers.groups[asked] = {
            { "", { t.tool.item }, "" }
        };
    }
    wants = {};
    engine_attempt(line, ENGINE_ADMIN, {}, "", {}, answers, wants);
}

// the verdict of the user on the call: once, always, which sets the tool to
// always, or refuse; a tool set to never while the question stood is refused, whatever
// the answer
static void granted(turn & t, double now, const std::string & verdict) {
    bool off = false;
    engine_with([&](const engine_reader & config) {
        off = config.get("tools use", t.tool.item).value_or(USE_NEVER) == USE_NEVER;
    });
    if (verdict == VERDICT_REFUSE || off) {
        settle(t, "The user refused the call", false, {});
        called(t, now);
        return;
    }
    if (verdict == VERDICT_ALWAYS) {
        always(t);
    }
    send(t, now);
}

// what a tool of this host answered, or that the user answered nothing to
// what it asked: it enters the call, or the line that ran alone; whether its
// batch asks the conversation to compact
static void answered(turn & t, double now, const tool_outcome & out) {
    if (t.lining) {
        lined(t, now, out.text, out.ok, out.compact);
        return;
    }
    std::vector<conversation_image> images;
    if (!out.image.empty()) {
        images.push_back({ out.mime, out.image });
    }
    settle(t, out.text, out.ok, images, out.level == LOG_ERROR ? out.outcome : "");
    t.asked = out.compact || t.asked;
    called(t, now);
}

// a form the turn asks the user to fill, an MCP input request, shown under
// the name of the server that asks
static void form(turn & t, double now, const std::string & server, const std::string & input) {
    const json_doc   in   = json_read(input);
    const json_mut   made = json_new();
    yyjson_mut_val * q    = yyjson_mut_obj(made.get());
    yyjson_mut_doc_set_root(made.get(), q);
    yyjson_mut_obj_add_str(made.get(), q, "kind", ASK_FORM);
    json_put(made.get(), q, "server", server);
    yyjson_mut_obj_add_val(made.get(), q, "input", yyjson_val_mut_copy(made.get(), yyjson_doc_get_root(in.get())));
    log_info("MCP", "Waiting for a form from %s", server.c_str());
    ask(t, now, made.get(), ASK_FORM);
}

// the response of the user to the form: an MCP server takes it as it is,
// every text typed in it sealed out of the results of this call; a tool of
// this host runs again with what they typed and let, one they cancel
// answering nothing
static void filled(turn & t, double now, const std::string & response) {
    const json_doc answer = json_read(response);
    yyjson_val *   root   = yyjson_doc_get_root(answer.get());
    if (t.tool.server) {
        size_t       i, n;
        yyjson_val * key;
        yyjson_val * value;
        yyjson_obj_foreach(yyjson_obj_get(root, "content"), i, n, key, value) {
            if (yyjson_is_str(value) && yyjson_get_len(value)) {
                t.mcp.typed.push_back(json_text(value));
            }
        }
        keychain_order(t.mcp.typed);
        mcp_answered(t.mcp, response);
        calling(t, now);
        return;
    }
    if (!tools_typed(root, t.tool.typed)) {
        answered(t, now, { false, "The user answered nothing" });
        return;
    }
    await(t, TURN_RUNNING);
}

// what the pages answer the lines of the call
static void paged(turn & t, double now, const std::string & answer) {
    const json_doc doc  = json_read(answer);
    yyjson_val *   root = yyjson_doc_get_root(doc.get());
    settle(t, json_text(yyjson_obj_get(root, "output")), yyjson_get_bool(yyjson_obj_get(root, "ok")), {});
    called(t, now);
}

void turn_kept(turn & t, uint64_t n, double now) {
    if (awaits(t, n, TURN_KEEPING)) {
        step(t, now, [&] { sent(t, now); });
    }
}

void turn_partial(turn & t, uint64_t n, const std::string & text) {
    if (awaits(t, n, TURN_RUNNING) && !t.lining) {
        show(t, text);
    }
}

void turn_ran(turn & t, uint64_t n, double now, const tool_outcome & out) {
    if (!awaits(t, n, TURN_RUNNING)) {
        return;
    }
    step(t, now, [&] {
        if (out.asks.empty()) {
            answered(t, now, out);
            return;
        }
        if (t.alone) {
            answered(t, now, { false, ALONE });
            return;
        }
        // what the tool asks the user before it runs again with it: a secret
        // to type, a url to let
        const json_mut   made  = json_new();
        yyjson_mut_val * input = yyjson_mut_obj(made.get());
        yyjson_mut_doc_set_root(made.get(), input);
        tools_form(made.get(), input, out);
        form(t, now, engine_get("server hostname").value_or(""), json_write(made));
        await(t, TURN_FILLING);
    });
}

void turn_held(turn & t, uint64_t n, double ms) {
    if (awaits(t, n, TURN_RUNNING)) {
        pulse_held(t.p, ms);
        beat(t);
    }
}

void turn_failed(turn & t, uint64_t n, double now, const std::string & why) {
    if (t.state != TURN_DONE && t.awaited == n) {
        finish(t, now, why);
    }
}

std::string turn_answered(turn & t, const std::string & kind, uint64_t number, const std::string & answer, double now) {
    const std::string & stands = t.question.kind;
    if (stands.empty()) {
        return "nothing is asked in this conversation";
    }
    if (t.question.number != number) {
        return "question " + std::to_string(number) + " is not the one asked";
    }
    if (stands != kind) {
        return stands == ASK_CALL ? "the question awaits a verdict" :
               stands == ASK_FORM ? "the question awaits a response" :
                                    "the question awaits an output";
    }
    {
        const log_scope actor({ log_current().origin, t.id, t.first, t.entry });
        log_info("Sync", "Answered %s question=%llu%s%s", kind.c_str(), (unsigned long long) number,
                 kind == ASK_CALL ? " verdict=" : "", kind == ASK_CALL ? answer.c_str() : "");
    }
    step(t, now, [&] {
        const turn_state asked = t.state;
        withdraw(t, now);
        switch (asked) {
            case TURN_GRANTING:
                granted(t, now, answer);
                break;
            case TURN_FILLING:
                filled(t, now, answer);
                break;
            case TURN_PAGING:
                paged(t, now, answer);
                break;
            default:
                break;
        }
    });
    return "";
}

bool turn_waits(turn & t, const std::string & id, const std::string & text) {
    if (t.state == TURN_DONE) {
        return false;
    }
    t.waiting.push_back({ id, text, log_current().origin });
    log_info("Core", "Queued message=%s position=%zu", id.c_str(), t.waiting.size());
    library_waiting(t.id, t.waiting);
    return true;
}

// the message that waits under an id, the end of those that wait when none
// does
static std::vector<turn_waiting>::iterator waiting_under(turn & t, const std::string & id) {
    return std::find_if(t.waiting.begin(), t.waiting.end(), [&](const turn_waiting & w) { return w.id == id; });
}

bool turn_rewords(turn & t, const std::string & id, const std::string & text) {
    const auto w = waiting_under(t, id);
    if (w == t.waiting.end()) {
        return false;
    }
    w->text = text;
    library_waiting(t.id, t.waiting);
    return true;
}

bool turn_unwaits(turn & t, const std::string & id) {
    const auto w = waiting_under(t, id);
    if (w == t.waiting.end()) {
        return false;
    }
    t.waiting.erase(w);
    library_waiting(t.id, t.waiting);
    return true;
}

void turn_left(turn & t, double now) {
    if (t.state != TURN_PAGING) {
        return;
    }
    step(t, now, [&] {
        withdraw(t, now);
        settle(t, NO_PAGE, false, {}, NO_PAGE);
        called(t, now);
    });
}

void turn_stopped(turn & t, double now) {
    if (t.state == TURN_DONE) {
        return;
    }
    t.stopped = true;
    finish(t, now, TURN_STOPPED);
}

std::string turn_answer(turn &                                             t,
                        const std::string &                                id,
                        const std::function<std::string(conversation &)> & user,
                        bool                                               compact,
                        double                                             now,
                        uint64_t                                           seed) {
    t.origin              = log_current().origin;
    t.id                  = id;
    t.seed                = seed;
    t.compact             = compact;
    const std::string why = reply(t, now, user);
    if (why.empty()) {
        t.first = t.entry;
        begin(t, now);
    }
    return why;
}

void turn_command(turn & t, const std::string & id, const std::string & input, double now, uint64_t seed) {
    t.origin = log_current().origin;
    t.id     = id;
    t.seed   = seed;
    t.first  = conversation_next(t.seed);
    const log_scope scope(turn_context(t));
    log_info("Core", "Command started");
    t.line   = input;
    t.lining = true;
    t.p      = pulse_start(now);
    pulse_mark(t.p, PHASE_RUNNING, TOOL_CONFIG, now);
    beat(t);
    engine_with([&](const engine_reader & config) {
        for (tool & own : tools_list(config)) {
            if (own.suffix == TOOL_CONFIG) {
                t.tool.own = std::move(own);
            }
        }
    });
    const json_mut   made = json_new();
    yyjson_mut_val * args = yyjson_mut_obj(made.get());
    yyjson_mut_doc_set_root(made.get(), args);
    json_put(made.get(), args, "lines", input);
    t.tool.args = json_write(made);
    await(t, TURN_RUNNING);
}
