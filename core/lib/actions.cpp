// actions.cpp: the actions of the user of a page on the conversations, each
// checked against its body, the conversation and the turn, in that order,
// then applied to the library and the turns

#include "lib/actions.h"

#include "engine/moment.h"
#include "engine/schema.h"
#include "engine/text.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/mcp.h"
#include "lib/prompts-page.h"
#include "lib/turns.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

// what keeps an action from being applied: the status that tells why, none
// once applied
struct refusal {
    int         status = 0;
    std::string why;
};

static const int MALFORMED = ACTION_MALFORMED;
static const int UNKNOWN   = ACTION_UNKNOWN;
static const int CONFLICT  = ACTION_CONFLICT;
static const int FAILED    = ACTION_FAILED;

// a string field of the body, false when it has none
static bool text_field(yyjson_val * body, const char * key, std::string & out) {
    yyjson_val * v = yyjson_obj_get(body, key);
    if (!yyjson_is_str(v)) {
        return false;
    }
    out = json_text(v);
    return true;
}

static const conversation_entry * entry_of(const conversation & c, const std::string & id) {
    for (const conversation_entry & e : c.entries) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

// whether the library holds a conversation
static bool known(const std::string & id) {
    bool found = false;
    library_each([&](const conversation & c) { found = found || c.id == id; });
    return found;
}

// a conversation changed as change says, change refusing with its own status;
// one gone is unknown
static refusal changed(const std::string &                            id,
                       library_edit                                   edit,
                       const std::function<refusal(conversation &)> & change) {
    refusal           r;
    const std::string why = library_change(
        id,
        [&](conversation & c) {
            r = change(c);
            return r.why;
        },
        edit);
    if (why.empty()) {
        return {};
    }
    return r.status ? r : refusal{ UNKNOWN, why };
}

// nothing kept an action from being applied, or the status that tells why
static refusal unless(const std::string & why, int status) {
    return why.empty() ? refusal{} : refusal{ status, why };
}

// what keeps a turn from being taken: one that runs, else that it does not
// start
static refusal taken(const std::string & why) {
    return unless(why, why == AGENT_BUSY ? CONFLICT : FAILED);
}

// an action as it runs: its body, the moment it runs at, the seed its ids
// come of, the conversation it names, when it names one, and the entry it
// names; what it hands back, the conversation a line went in
struct acting {
    yyjson_val * body = nullptr;
    double       now  = 0;
    uint64_t     seed = 0;
    std::string  id;
    bool         named = false;
    std::string  entry;
    std::string  target;
    std::string  created;
};

// the model answers, in the conversation of an action, the message of the
// user that user names, writing it first when it enters with the turn, the
// ids of the turn coming of the seed past those the action took
static refusal answer(acting & a, const std::function<std::string(conversation &)> & user, bool compact = false) {
    return taken(turns_answer(a.id, user, compact, a.now, a.seed));
}

// a message of the user entering the conversation of an action after the
// entry parent names, else after the thread, the model answering it; the
// conversation takes its title from it while it has none; automation is the
// number of the one whose message it rewrites, which wrote it still, where one
// another conversation sent becomes the user's
static refusal say(acting &                                          a,
                   const std::string &                               text,
                   const std::optional<std::optional<std::string>> & parent     = std::nullopt,
                   size_t                                            automation = 0) {
    const std::string entry = conversation_next(a.seed);
    return answer(a, [&](conversation & c) {
        return c.entries[conversation_say(c, parent ? *parent : c.leaf, text, entry, a.now, {}, { automation })].id;
    });
}

// a response to a form: accept with its content, or cancel
static bool a_response(yyjson_val * response) {
    const std::string a = json_text(yyjson_obj_get(response, "action"));
    return (a == MCP_ACCEPT && yyjson_is_obj(yyjson_obj_get(response, "content"))) || a == MCP_CANCEL;
}

// what a line that scheduled a message says once its moment went by
static const char * const MISSED = "% missed, KiSS was not running";

// whether the user wrote an entry: a message, but one that came due, of an
// automation or of another conversation, or a line, but the trace of one missed
static bool written(const conversation_entry & e) {
    return e.role == ROLE_USER ? e.scheduled.empty() && !e.automation && e.from.empty() :
                                 e.role == ROLE_CLI && e.output != MISSED;
}

// the model of the conversation the user last wrote in, a message or a line,
// empty when it has none of its own
static std::string last_model() {
    std::string model;
    double      last = -1;
    library_each([&](const conversation & c) {
        const auto wrote = std::find_if(c.entries.rbegin(), c.entries.rend(), written);
        if (wrote != c.entries.rend() && wrote->time > last) {
            last  = wrote->time;
            model = c.model;
        }
    });
    return model;
}

// a line entering a conversation, opened by it when the page named none: a
// message of the user, which waits for the turn of its conversation while
// one goes, or a line the host runs as its config tool does
static refusal enter(acting & a, const char * field, const char * missing, bool message) {
    std::string line;
    if (!text_field(a.body, field, line) || trim(line).empty()) {
        return { MALFORMED, missing };
    }
    if (a.named && turns_busy(a.id)) {
        return message ? taken(turns_wait(a.id, conversation_next(a.seed), line)) : refusal{ CONFLICT, AGENT_BUSY };
    }
    if (!a.named) {
        // a conversation the line opens, on the model of the one the user last
        // wrote in, without a title until a message names it
        conversation c;
        c.id      = conversation_next(a.seed);
        c.updated = std::floor(a.now);
        c.model   = last_model();
        library_create(c);
        a.id = c.id;
        const log_scope scope({ log_current().origin, a.id });
        log_info("Library", "Created conversation");
    }
    a.created = a.id;
    return message ? say(a, line) : taken(turns_command(a.id, line, a.now, a.seed));
}

static refusal send(acting & a) {
    return enter(a, "text", "the body holds no text", true);
}

static refusal command(acting & a) {
    return enter(a, "input", "the body holds no input", false);
}

void actions_due(double now, uint64_t seed) {
    const std::string here = moment_of(now);
    std::string       id, at, text;
    library_each([&](const conversation & c) {
        if (id.empty() && !c.scheduled.empty() && c.scheduled.begin()->first <= here && !turns_busy(c.id)) {
            id   = c.id;
            at   = c.scheduled.begin()->first;
            text = c.scheduled.begin()->second;
        }
    });
    if (id.empty()) {
        return;
    }
    const log_scope scope({ log_current().origin, id });
    log_info("Core", "Scheduled message of %s enters", at.c_str());
    const std::string entry = conversation_next(seed);
    const std::string why   = turns_answer(
        id,
        [&](conversation & c) {
            c.scheduled.erase(at);
            return c.entries[conversation_say(c, c.leaf, text, entry, now, at)].id;
        },
        false, now, seed);
    if (!why.empty()) {
        log_error("Core", "Scheduled message of %s does not enter why=%s", at.c_str(), why.c_str());
    }
}

void actions_missed(double now, uint64_t seed) {
    const std::string here = moment_of(now);
    words_t           late;
    library_each([&](const conversation & c) {
        if (!c.scheduled.empty() && c.scheduled.begin()->first <= here) {
            late.push_back(c.id);
        }
    });
    for (const std::string & id : late) {
        const log_scope scope({ log_current().origin, id });
        library_change(
            id,
            [&](conversation & c) {
                while (!c.scheduled.empty() && c.scheduled.begin()->first <= here) {
                    const auto         missed = c.scheduled.begin();
                    conversation_entry e;
                    e.role   = ROLE_CLI;
                    e.input  = set_line(std::string(CONVERSATION_AT) + " " + missed->first, missed->second);
                    e.output = MISSED;
                    log_info("Core", "Scheduled message of %s missed", missed->first.c_str());
                    conversation_append(c, c.leaf, std::move(e), conversation_next(seed), now);
                    c.scheduled.erase(missed);
                }
                return std::string();
            },
            LIBRARY_UPDATE);
    }
}

void actions_erased(const words_t & ids, double now) {
    words_t gone;
    for (const std::string & id : ids) {
        if (known(id)) {
            turns_stop(id, now);
            gone.push_back(id);
        }
    }
    library_remove(gone);
}

// a conversation starts on the thread of another, each entry under an id of its
// own; in the reply that goes on, the call that copies it answers that this is
// the copy, and what had not settled stays out
static void copied(conversation & c, const conversation & of, const std::string & live, uint64_t & seed) {
    for (const conversation_entry * e : conversation_path(of, live.empty() ? of.leaf.value_or("") : live)) {
        conversation_entry x = *e;
        if (x.id == live) {
            for (conversation_round & r : x.rounds) {
                for (conversation_call & call : r.calls) {
                    if (call.sent && !call.ok) {
                        call.result = prompts_copy();
                        call.ok     = true;
                    }
                }
            }
            x.rounds = conversation_settled(x.rounds);
        }
        const std::string id = conversation_next(seed);
        x.id                 = id;
        x.parent             = c.leaf;
        c.leaf               = id;
        c.entries.push_back(std::move(x));
    }
}

engine_told actions_sent(const engine_message & m, double now, uint64_t seed) {
    std::string id = m.to;
    if (id.empty()) {
        const std::string live = library_live(m.source);
        conversation      c;
        c.id      = conversation_next(seed);
        c.updated = std::floor(now);
        if (!library_read(m.source, [&](const conversation & of) {
                c.model = of.model;
                if (m.copy) {
                    copied(c, of, live, seed);
                }
            })) {
            c.model = last_model();
        }
        c.model = m.model.empty() ? c.model : m.model;
        library_create(c);
        id = c.id;
    } else if (!known(id)) {
        return { false, ERROR_PREFIX + std::string("unknown conversation \"") + id + "\"" };
    }
    const log_scope scope({ log_current().origin, id });
    log_info("Library", "%s from=%s", m.to.empty() ? "Created conversation" : "Message sent",
             m.source.empty() ? "-" : conversation_shown(m.source).c_str());
    const std::string         entry = conversation_next(seed);
    const conversation_writer by    = { 0, m.source };
    const std::string         why =
        turns_busy(id) ?
                    turns_wait(id, entry, m.text, by) :
                    turns_answer(
                id,
                [&](conversation & c) { return c.entries[conversation_say(c, c.leaf, m.text, entry, now, {}, by)].id; },
                false, now, seed);
    if (!why.empty()) {
        return { false, ERROR_PREFIX + why };
    }
    std::string title;
    library_read(id, [&](const conversation & c) { title = conversation_titled(c.title); });
    const std::string shown = conversation_shown(id) + (title.empty() ? "" : ", titled" + title);
    return { true, comment((m.to.empty() ? "message sent to the new conversation " : "message sent to conversation ") +
                           shown) };
}

library_took actions_taken(std::vector<conversation> found, const words_t & gone, double now) {
    std::map<std::string, std::string> growing;
    for (const std::shared_ptr<turn> & t : turns_all()) {
        if (t->state != TURN_DONE) {
            growing[t->id] = t->entry;
        }
    }
    for (const std::string & id : gone) {
        turns_stop(id, now);
    }
    std::vector<std::string> taken;
    for (const conversation & c : found) {
        taken.push_back(c.id);
    }
    const library_took took = library_taken(std::move(found), gone, growing);
    for (const std::string & id : taken) {
        if (std::find(took.going.begin(), took.going.end(), id) == took.going.end()) {
            turns_stop(id, now);
        }
    }
    return took;
}

static refusal erase(acting & a) {
    yyjson_val * ids = yyjson_obj_get(a.body, "ids");
    if (!yyjson_is_arr(ids)) {
        return { MALFORMED, "the body names no ids" };
    }
    words_t      gone;
    size_t       i, n;
    yyjson_val * v;
    yyjson_arr_foreach(ids, i, n, v) {
        const std::string one = json_text(v);
        if (!known(one)) {
            return { UNKNOWN, "unknown conversation \"" + one + "\"" };
        }
        gone.push_back(one);
    }
    actions_erased(gone, a.now);
    return {};
}

static refusal stop(acting & a) {
    turns_stop(a.id, a.now);
    return {};
}

// the answer to the question a turn asks: what a page that ran a call
// answers, the response of the user to a form, or their verdict on a call
static refusal answered(acting & a) {
    yyjson_val * number = yyjson_obj_get(a.body, "question");
    if (!yyjson_is_uint(number)) {
        return { MALFORMED, "the body names no question" };
    }
    const uint64_t question = yyjson_get_uint(number);
    yyjson_val *   response = yyjson_obj_get(a.body, "response");
    yyjson_val *   ok       = yyjson_obj_get(a.body, "ok");
    std::string    verdict, output;
    if (text_field(a.body, "output", output)) {
        if (!yyjson_is_bool(ok)) {
            return { MALFORMED, "the body holds an output without ok" };
        }
        return unless(turns_ran(a.id, question, output, yyjson_get_bool(ok), a.now), CONFLICT);
    }
    if (response) {
        if (!a_response(response)) {
            return { MALFORMED, "the response is neither accept with its content nor cancel" };
        }
        return unless(turns_answered(a.id, ASK_FORM, question, json_write(response), a.now), CONFLICT);
    }
    if (!text_field(a.body, "verdict", verdict)) {
        return { MALFORMED, "the body names no verdict, no response and no output" };
    }
    if (std::find_if(std::begin(AGENT_VERDICTS), std::end(AGENT_VERDICTS),
                     [&](const char * v) { return verdict == v; }) == std::end(AGENT_VERDICTS)) {
        return { MALFORMED,
                 "\"" + verdict + "\" is not " + VERDICT_ONCE + ", " + VERDICT_ALWAYS + " or " + VERDICT_REFUSE };
    }
    return unless(turns_answered(a.id, ASK_CALL, question, verdict, a.now), CONFLICT);
}

static refusal pin(acting & a) {
    yyjson_val * pinned = yyjson_obj_get(a.body, "pinned");
    if (!yyjson_is_bool(pinned)) {
        return { MALFORMED, "the body holds no pinned" };
    }
    return changed(a.id, LIBRARY_UPDATE, [&](conversation & c) {
        c.pinned = yyjson_get_bool(pinned);
        return refusal{};
    });
}

// the entry an action names as the conversation holds it, a copy
static refusal held(const acting & a, conversation_entry & out) {
    bool found = false;
    library_each([&](const conversation & c) {
        const conversation_entry * e = c.id == a.id ? entry_of(c, a.entry) : nullptr;
        if (e) {
            out   = *e;
            found = true;
        }
    });
    return found ? refusal{} : refusal{ UNKNOWN, "unknown entry \"" + a.entry + "\"" };
}

// a message that waits for the turn says the text instead; one the
// conversation holds takes a version beside it, which a turn answers
static refusal edit(acting & a) {
    std::string text;
    if (!text_field(a.body, "text", text) || trim(text).empty()) {
        return { MALFORMED, "the body holds no text" };
    }
    if (!a.target.empty()) {
        return turns_reword(a.id, a.entry, text) ? refusal{} : refusal{ CONFLICT, "the message no longer waits" };
    }
    conversation_entry e;
    const refusal      r = held(a, e);
    if (r.status) {
        return r;
    }
    if (e.role != ROLE_USER) {
        return { MALFORMED, "\"" + a.entry + "\" is not a message of the user" };
    }
    return e.text == text ? refusal{} : say(a, text, e.parent, e.automation);
}

static refusal retry(acting & a) {
    conversation_entry e;
    const refusal      r = held(a, e);
    if (r.status) {
        return r;
    }
    if (e.role == ROLE_CLI) {
        return { MALFORMED, "\"" + a.entry + "\" is not a message of the user nor an answer" };
    }
    // an answer whose command was dismissed at the root follows no entry
    if (e.role == ROLE_ASSISTANT && !e.parent) {
        return { MALFORMED, "\"" + a.entry + "\" follows no entry" };
    }
    // a summary writes itself again after the entry it follows, whatever
    // that entry is now
    const std::string user = e.role == ROLE_ASSISTANT ? *e.parent : a.entry;
    return answer(a, [&](conversation &) { return user; }, e.compaction);
}

// a change of the tree at an entry, the conversation leaving with its last
// one: a turn taken before it refuses it, one taken after it starts from it, as
// a turn is taken before it writes its entry, under the lock of the change
static refusal moved(const acting & a, library_edit edit, const std::function<refusal(conversation &)> & move) {
    bool          empty = false;
    const refusal r     = changed(a.id, edit, [&](conversation & c) {
        if (!entry_of(c, a.entry)) {
            return refusal{ UNKNOWN, "unknown entry \"" + a.entry + "\"" };
        }
        if (turns_busy(a.id)) {
            return refusal{ CONFLICT, AGENT_BUSY };
        }
        const refusal kept = move(c);
        empty              = c.entries.empty();
        return kept;
    });
    if (!r.status && empty) {
        library_remove({ a.id });
    }
    return r;
}

static refusal browse(acting & a) {
    return moved(a, LIBRARY_UPDATE, [&](conversation & c) {
        c.leaf = conversation_latest(c, a.entry);
        return refusal{};
    });
}

// a message that waits for the turn leaves it, a command its conversation
static refusal drop(acting & a) {
    if (!a.target.empty()) {
        return turns_unwait(a.id, a.entry) ? refusal{} : refusal{ CONFLICT, "the message no longer waits" };
    }
    return moved(a, LIBRARY_CHANGE, [&](conversation & c) {
        if (entry_of(c, a.entry)->role != ROLE_CLI) {
            return refusal{ MALFORMED, "\"" + a.entry + "\" is not a command" };
        }
        conversation_drop(c, a.entry);
        return refusal{};
    });
}

// a message of the user leaves with all that follows it, never an answer
// alone, which would leave two messages of the user in a row
static refusal prune(acting & a) {
    return moved(a, LIBRARY_CHANGE, [&](conversation & c) {
        if (entry_of(c, a.entry)->role != ROLE_USER) {
            return refusal{ MALFORMED, "\"" + a.entry + "\" is not a message of the user" };
        }
        conversation_prune(c, a.entry);
        return refusal{};
    });
}

// an action a page sends: its name, what it does, and what its body names, a
// conversation, one of its entries
struct action_t {
    const char * name;
    refusal (*run)(acting &);
    bool id;
    bool entry;
};

static const action_t ACTIONS[] = {
    { "send",    send,     false, false },
    { "command", command,  false, false },
    { "erase",   erase,    false, false },
    { "stop",    stop,     true,  false },
    { "answer",  answered, true,  false },
    { "pin",     pin,      true,  false },
    { "edit",    edit,     true,  true  },
    { "retry",   retry,    true,  true  },
    { "browse",  browse,   true,  true  },
    { "drop",    drop,     true,  true  },
    { "prune",   prune,    true,  true  },
};

std::string actions_names() {
    std::string out;
    for (const action_t & a : ACTIONS) {
        out += (out.empty() ? "" : "|") + std::string(a.name);
    }
    return out;
}

// what the action does, what keeps it from it as the body, the conversation
// and the turn stand, in that order
static refusal act(const action_t & action, acting & a) {
    a.named = text_field(a.body, "id", a.id);
    if (a.named && !known(a.id)) {
        return { UNKNOWN, "unknown conversation \"" + a.id + "\"" };
    }
    if (action.id && !a.named) {
        return { MALFORMED, "the body names no id" };
    }
    if (action.entry && !text_field(a.body, "entry", a.entry)) {
        return { MALFORMED, "the body names no entry" };
    }
    // The host serializes this check with the action. An edit of a
    // waiting message can only reach the queue of the turn it named.
    if (action.run == stop || yyjson_obj_get(a.body, "turn")) {
        if (!a.named || !text_field(a.body, "turn", a.target) || a.target.empty()) {
            return { MALFORMED, "the action needs a conversation and a turn" };
        }
        if (!turns_matches(a.id, a.target)) {
            return { CONFLICT, "the turn no longer runs" };
        }
    }
    const log_scope scope(turns_actor(a.id));
    log_info("Sync", "Action %s", action.name);
    return action.run(a);
}

action_done actions_run(const std::string & name, const std::string & body, double now, uint64_t seed) {
    const action_t * action =
        std::find_if(std::begin(ACTIONS), std::end(ACTIONS), [&](const action_t & x) { return name == x.name; });
    const json_doc doc = json_read(body);
    acting         a;
    a.body          = doc ? yyjson_doc_get_root(doc.get()) : nullptr;
    a.now           = now;
    a.seed          = seed;
    const refusal r = action == std::end(ACTIONS) ? refusal{ UNKNOWN, "unknown action \"" + name + "\"" } :
                      !yyjson_is_obj(a.body)      ? refusal{ MALFORMED, "the body is not a JSON object" } :
                                                    act(*action, a);
    if (r.status) {
        const log_scope scope(turns_actor(known(a.id) ? a.id : ""));
        log_error("Sync", "Rejected %s status=%d why=%s", action == std::end(ACTIONS) ? "action" : action->name,
                  r.status, r.why.c_str());
    }
    return { r.status, r.why, a.created };
}
