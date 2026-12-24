// conversation.cpp: the conversations as a file, read whole or refused with
// where it goes wrong, and written; the tree of entries

#include "lib/conversation.h"

#include "engine/parse.h"
#include "engine/seal.h"
#include "lib/json.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <set>
#include <stdexcept>
#include <utility>

// the marker a file opens on, naming what it holds
static const char * const MARK = "kiss";

// a role as a file names it
static const char * const USER      = "user";
static const char * const ASSISTANT = "assistant";
static const char * const CLI       = "cli";

// the root of a place named in an error
static const char * const ROOT = "file";

// a check of one value, throwing where it goes wrong
using check_t  = std::function<void(yyjson_val *, const std::string &)>;
using fields_t = std::vector<std::pair<std::string, check_t>>;

[[noreturn]] static void wrong(const std::string & at, const std::string & what) {
    throw std::runtime_error(at + ": " + what);
}

static void string(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_str(v)) {
        wrong(at, "not a string");
    }
}

static void boolean(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_bool(v)) {
        wrong(at, "not a boolean");
    }
}

static void number(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_num(v)) {
        wrong(at, "not a number");
    }
}

// a whole number, none below zero
static void count(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_uint(v) && !(yyjson_is_sint(v) && yyjson_get_sint(v) >= 0)) {
        wrong(at, "not a count");
    }
}

static void parent(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_null(v) && !yyjson_is_str(v)) {
        wrong(at, "not an id or null");
    }
}

static void record(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_obj(v)) {
        wrong(at, "not an object");
    }
}

static check_t constant(const std::string & value) {
    return [value](yyjson_val * v, const std::string & at) {
        if (!yyjson_is_str(v) || value != yyjson_get_str(v)) {
            wrong(at, "not " + value);
        }
    };
}

static void yes(yyjson_val * v, const std::string & at) {
    if (!yyjson_is_true(v)) {
        wrong(at, "not true");
    }
}

static const check_t * field(const fields_t & fields, const std::string & name) {
    for (const auto & f : fields) {
        if (f.first == name) {
            return &f.second;
        }
    }
    return nullptr;
}

// an object holding exactly its fields, those in optional when it has them
static check_t object(fields_t fields, fields_t optional = {}) {
    return [fields, optional](yyjson_val * v, const std::string & at) {
        record(v, at);
        size_t       i, n;
        yyjson_val * k;
        yyjson_val * x;
        yyjson_obj_foreach(v, i, n, k, x) {
            const std::string key = yyjson_get_str(k);
            if (!field(fields, key) && !field(optional, key)) {
                wrong(at + "." + key, "unknown");
            }
        }
        for (const auto & f : fields) {
            yyjson_val * value = yyjson_obj_get(v, f.first.c_str());
            if (!value) {
                wrong(at + "." + f.first, "missing");
            }
            f.second(value, at + "." + f.first);
        }
        for (const auto & f : optional) {
            yyjson_val * value = yyjson_obj_get(v, f.first.c_str());
            if (value) {
                f.second(value, at + "." + f.first);
            }
        }
    };
}

static check_t array(check_t check) {
    return [check](yyjson_val * v, const std::string & at) {
        if (!yyjson_is_arr(v)) {
            wrong(at, "not an array");
        }
        size_t       i, n;
        yyjson_val * x;
        yyjson_arr_foreach(v, i, n, x) {
            check(x, at + "[" + std::to_string(i) + "]");
        }
    };
}

// a round of a turn: what it streamed, its calls, each with its outcome
static const check_t & round_check() {
    static const check_t checked = [] {
        const check_t image = object({
            { "mime", string },
            { "data", string }
        });
        // a stored call ran: it holds its outcome
        const check_t call  = object(
            {
                { "id",     string  },
                { "name",   string  },
                { "args",   string  },
                { "result", string  },
                { "ok",     boolean }
        },
            { { "images", array(image) } });
        const check_t opaque = object({
            { "protocol", string        },
            { "items",    array(record) }
        });
        return object(
            {
                { "reasoning", string      },
                { "text",      string      },
                { "calls",     array(call) }
        },
            { { "opaque", opaque }, { "kept", count } });
    }();
    return checked;
}

// the file: the marker, then conversations, each a tree of entries, an entry
// by its role, each role its own fields beside the link of the entry
static const check_t & file() {
    static const check_t checked = [] {
        const check_t round = round_check();
        const check_t stats = object(
            {
                { "tokens",     number },
                { "generation", number },
                { "system",     number }
        },
            { { "context", number } });
        const fields_t link = {
            { "id",     string },
            { "parent", parent },
            { "time",   number }
        };
        const auto with = [&link](fields_t more) {
            fields_t all = link;
            all.insert(all.end(), more.begin(), more.end());
            return all;
        };
        const fields_t messages = {
            { USER,
             object(with({ { "role", constant(USER) }, { "text", string } }),
             { { "scheduled", string }, { "automation", number }, { "from", string }, { "hops", number } }) },
            { ASSISTANT, object(with({ { "role", constant(ASSISTANT) }, { "rounds", array(round) } }),
             { { "error", string }, { "stats", stats }, { "compaction", yes } }) },
            { CLI, object(with(
                       { { "role", constant(CLI) }, { "input", string }, { "output", string }, { "ok", boolean } })) },
        };
        const check_t entry = [messages](yyjson_val * v, const std::string & at) {
            yyjson_val *    role    = yyjson_is_obj(v) ? yyjson_obj_get(v, "role") : nullptr;
            const check_t * variant = yyjson_is_str(role) ? field(messages, yyjson_get_str(role)) : nullptr;
            if (!variant) {
                wrong(at + ".role", std::string("not one of ") + USER + " " + ASSISTANT + " " + CLI);
            }
            (*variant)(v, at);
        };
        const check_t message      = object({
            { "at",   string },
            { "text", string }
        });
        const check_t conversation = object(
            {
                { "id",      string       },
                { "title",   string       },
                { "updated", number       },
                { "leaf",    parent       },
                { "entries", array(entry) }
        },
            { { "pinned", yes }, { "model", string }, { "scheduled", array(message) } });
        return object({
            { MARK,            constant(CONVERSATIONS) },
            { "conversations", array(conversation)     }
        });
    }();
    return checked;
}

// a tree: every id once, every parent an entry before its child, so no cycle,
// and a leaf that ends a branch, none only when there is no entry
static void tree(yyjson_val * c, const std::string & at) {
    yyjson_val *          entries = yyjson_obj_get(c, "entries");
    yyjson_val *          leaf    = yyjson_obj_get(c, "leaf");
    std::set<std::string> seen;
    std::set<std::string> parents;
    size_t                i, n;
    yyjson_val *          e;
    yyjson_arr_foreach(entries, i, n, e) {
        const std::string where = at + ".entries[" + std::to_string(i) + "]";
        const std::string id    = json_text(yyjson_obj_get(e, "id"));
        yyjson_val *      p     = yyjson_obj_get(e, "parent");
        if (seen.count(id)) {
            wrong(where + ".id", "used twice");
        }
        if (yyjson_is_str(p)) {
            if (!seen.count(json_text(p))) {
                wrong(where + ".parent", "names no entry before it");
            }
            parents.insert(json_text(p));
        }
        seen.insert(id);
    }
    if (yyjson_is_null(leaf) ? n > 0 : !seen.count(json_text(leaf))) {
        wrong(at + ".leaf", "names no entry");
    }
    if (yyjson_is_str(leaf) && parents.count(json_text(leaf))) {
        wrong(at + ".leaf", "ends no branch");
    }
}

static std::string field_text(yyjson_val * o, const char * key) {
    return json_text(yyjson_obj_get(o, key));
}

static std::optional<std::string> link_of(yyjson_val * v) {
    return yyjson_is_str(v) ? std::optional<std::string>(json_text(v)) : std::nullopt;
}

static conversation_call call_of(yyjson_val * v) {
    conversation_call c{ field_text(v, "id"),     field_text(v, "name"), field_text(v, "args"),
                         field_text(v, "result"), std::nullopt,          {} };
    if (yyjson_val * ok = yyjson_obj_get(v, "ok")) {
        c.ok = yyjson_get_bool(ok);
    }
    size_t       i, n;
    yyjson_val * x;
    yyjson_arr_foreach(yyjson_obj_get(v, "images"), i, n, x) {
        c.images.push_back({ field_text(x, "mime"), field_text(x, "data") });
    }
    return c;
}

static conversation_round round_of(yyjson_val * v) {
    conversation_round r{ field_text(v, "reasoning"), field_text(v, "text"), {}, std::nullopt, std::nullopt };
    size_t             i, n;
    yyjson_val *       x;
    yyjson_arr_foreach(yyjson_obj_get(v, "calls"), i, n, x) {
        r.calls.push_back(call_of(x));
    }
    if (yyjson_val * o = yyjson_obj_get(v, "opaque")) {
        const std::string items = json_write(yyjson_obj_get(o, "items"));
        r.opaque                = conversation_opaque{ field_text(o, "protocol"), items };
    }
    if (yyjson_val * kept = yyjson_obj_get(v, "kept")) {
        r.kept = (int) yyjson_get_num(kept);
    }
    return r;
}

static conversation_entry entry_of(yyjson_val * v) {
    conversation_entry e;
    e.id                   = field_text(v, "id");
    e.parent               = link_of(yyjson_obj_get(v, "parent"));
    e.time                 = yyjson_get_num(yyjson_obj_get(v, "time"));
    const std::string role = field_text(v, "role");
    e.role                 = role == USER ? ROLE_USER : role == ASSISTANT ? ROLE_ASSISTANT : ROLE_CLI;
    size_t       i, n;
    yyjson_val * x;
    switch (e.role) {
        case ROLE_USER:
            e.text       = field_text(v, "text");
            e.scheduled  = field_text(v, "scheduled");
            e.automation = (size_t) yyjson_get_num(yyjson_obj_get(v, "automation"));
            e.from       = field_text(v, "from");
            e.hops       = (size_t) yyjson_get_num(yyjson_obj_get(v, "hops"));
            break;
        case ROLE_ASSISTANT:
            yyjson_arr_foreach(yyjson_obj_get(v, "rounds"), i, n, x) {
                e.rounds.push_back(round_of(x));
            }
            if (yyjson_val * error = yyjson_obj_get(v, "error")) {
                e.error = json_text(error);
            }
            e.compaction = yyjson_obj_get(v, "compaction") != nullptr;
            if (yyjson_val * stats = yyjson_obj_get(v, "stats")) {
                e.stats = conversation_stats{ yyjson_get_num(yyjson_obj_get(stats, "tokens")),
                                              yyjson_get_num(yyjson_obj_get(stats, "generation")),
                                              yyjson_get_num(yyjson_obj_get(stats, "system")), std::nullopt };
                if (yyjson_val * context = yyjson_obj_get(stats, "context")) {
                    e.stats->context = yyjson_get_num(context);
                }
            }
            break;
        case ROLE_CLI:
            e.input  = field_text(v, "input");
            e.output = field_text(v, "output");
            e.ok     = yyjson_get_bool(yyjson_obj_get(v, "ok"));
            break;
    }
    return e;
}

// a line a file gained: the rounds of a turn from one of them on, in place of
// those it held from there
static void grow(std::vector<conversation> & held, const std::string & line, const std::string & at) {
    static const check_t checked = object({
        { "entry",  string               },
        { "at",     count                },
        { "rounds", array(round_check()) }
    });
    const json_doc       doc     = json_read(line);
    if (!doc) {
        wrong(at, "not JSON");
    }
    yyjson_val * root = yyjson_doc_get_root(doc.get());
    checked(root, at);
    const std::string id   = field_text(root, "entry");
    const size_t      from = (size_t) yyjson_get_uint(yyjson_obj_get(root, "at"));
    for (conversation & c : held) {
        for (conversation_entry & e : c.entries) {
            if (e.id != id || e.role != ROLE_ASSISTANT) {
                continue;
            }
            if (from > e.rounds.size()) {
                wrong(at + ".at", "past the rounds of its entry");
            }
            e.rounds.resize(from);
            size_t       i, n;
            yyjson_val * x;
            yyjson_arr_foreach(yyjson_obj_get(root, "rounds"), i, n, x) {
                e.rounds.push_back(round_of(x));
            }
            return;
        }
    }
    wrong(at + ".entry", "names no turn");
}

std::vector<conversation> conversation_parse(const std::string & text) {
    const json_doc doc(yyjson_read(text.data(), text.size(), YYJSON_READ_STOP_WHEN_DONE), yyjson_doc_free);
    // what follows the conversations starts on a line of its own
    const size_t   end  = doc ? yyjson_doc_get_read_size(doc.get()) : 0;
    const size_t   rest = text.find_first_not_of(" \t\r", end);
    if (!doc || (rest != std::string::npos && text[rest] != '\n')) {
        throw std::runtime_error("not JSON");
    }
    yyjson_val * root = yyjson_doc_get_root(doc.get());
    file()(root, ROOT);
    std::vector<conversation> out;
    std::set<std::string>     seen;
    size_t                    i, n;
    yyjson_val *              c;
    yyjson_arr_foreach(yyjson_obj_get(root, "conversations"), i, n, c) {
        const std::string at = std::string(ROOT) + ".conversations[" + std::to_string(i) + "]";
        const std::string id = json_text(yyjson_obj_get(c, "id"));
        if (seen.count(id)) {
            wrong(at + ".id", "used twice");
        }
        seen.insert(id);
        tree(c, at);
        conversation got;
        got.id      = id;
        got.title   = field_text(c, "title");
        got.updated = yyjson_get_num(yyjson_obj_get(c, "updated"));
        got.pinned  = yyjson_obj_get(c, "pinned") != nullptr;
        got.leaf    = link_of(yyjson_obj_get(c, "leaf"));
        got.model   = field_text(c, "model");
        size_t       j, m;
        yyjson_val * e;
        yyjson_arr_foreach(yyjson_obj_get(c, "scheduled"), j, m, e) {
            got.scheduled[field_text(e, "at")] = field_text(e, "text");
        }
        yyjson_arr_foreach(yyjson_obj_get(c, "entries"), j, m, e) {
            got.entries.push_back(entry_of(e));
        }
        out.push_back(std::move(got));
    }
    // a line without its end is one a crash cut: it holds nothing
    size_t from = rest == std::string::npos ? text.size() : rest + 1;
    size_t line = 1;
    for (size_t eol; (eol = text.find('\n', from)) != std::string::npos; from = eol + 1) {
        const std::string gained = trim(text.substr(from, eol - from));
        line++;
        if (!gained.empty()) {
            grow(out, gained, "line " + std::to_string(line));
        }
    }
    return out;
}

// a number as a file holds it: whole as an integer, else as a float
static yyjson_mut_val * number_val(yyjson_mut_doc * d, double v) {
    const int64_t whole = (int64_t) v;
    return (double) whole == v ? yyjson_mut_sint(d, whole) : yyjson_mut_real(d, v);
}

static void add_link(yyjson_mut_doc * d, yyjson_mut_val * o, const char * key, const std::optional<std::string> & v) {
    if (v) {
        json_put(d, o, key, *v);
    } else {
        yyjson_mut_obj_add_null(d, o, key);
    }
}

// what a round holds once its turn stops: whether it streamed something, or
// wrote its summary whole, and the calls that ran or were sent
static bool settles(const conversation_call & c) {
    return c.ok || c.sent;
}

static bool settles(const conversation_round & r) {
    return r.kept ?
               !r.folding && !r.text.empty() :
               !r.reasoning.empty() || !r.text.empty() ||
                   std::any_of(r.calls.begin(), r.calls.end(), [](const conversation_call & c) { return settles(c); });
}

// a conversation as a page follows it, or as it settled, as a file holds it
enum form_t { FOLLOWED, SETTLED };

// a call, its outcome once it ran, the output it gave so far while it runs
static yyjson_mut_val * call_val(yyjson_mut_doc * d, const conversation_call & c, form_t form) {
    yyjson_mut_val * call = yyjson_mut_obj(d);
    json_ref(d, call, "id", c.id);
    json_ref(d, call, "name", c.name);
    json_ref(d, call, "args", c.args);
    if (!c.ok && form == SETTLED) {
        json_put(d, call, "result", conversation_stopped(c.result));
        yyjson_mut_obj_add_false(d, call, "ok");
    } else if (c.ok || !c.result.empty()) {
        json_ref(d, call, "result", c.result);
    }
    if (c.ok) {
        yyjson_mut_obj_add_bool(d, call, "ok", *c.ok);
    }
    if (!c.images.empty()) {
        yyjson_mut_val * images = yyjson_mut_obj_add_arr(d, call, "images");
        for (const conversation_image & i : c.images) {
            yyjson_mut_val * image = yyjson_mut_arr_add_obj(d, images);
            json_ref(d, image, "mime", i.mime);
            json_ref(d, image, "data", i.data);
        }
    }
    return call;
}

static yyjson_mut_val * round_val(yyjson_mut_doc * d, const conversation_round & r, form_t form) {
    yyjson_mut_val * o = yyjson_mut_obj(d);
    json_ref(d, o, "reasoning", r.reasoning);
    json_ref(d, o, "text", r.text);
    yyjson_mut_val * calls = yyjson_mut_obj_add_arr(d, o, "calls");
    for (const conversation_call & c : r.calls) {
        if (form == FOLLOWED || settles(c)) {
            yyjson_mut_arr_append(calls, call_val(d, c, form));
        }
    }
    if (r.opaque) {
        yyjson_mut_val * opaque = yyjson_mut_obj_add_obj(d, o, "opaque");
        json_ref(d, opaque, "protocol", r.opaque->protocol);
        const json_doc items = json_read(r.opaque->items);
        yyjson_mut_obj_add_val(d, opaque, "items", yyjson_val_mut_copy(d, yyjson_doc_get_root(items.get())));
    }
    if (r.kept) {
        yyjson_mut_obj_add_int(d, o, "kept", *r.kept);
    }
    return o;
}

// a message, the fields of its role
static yyjson_mut_val * message_val(yyjson_mut_doc * d, const conversation_entry & e, form_t form) {
    yyjson_mut_val * o = yyjson_mut_obj(d);
    switch (e.role) {
        case ROLE_USER:
            yyjson_mut_obj_add_str(d, o, "role", USER);
            json_ref(d, o, "text", e.text);
            if (!e.scheduled.empty()) {
                json_ref(d, o, "scheduled", e.scheduled);
            }
            if (e.automation) {
                yyjson_mut_obj_add_uint(d, o, "automation", e.automation);
            }
            if (!e.from.empty()) {
                json_put(d, o, "from", e.from);
                yyjson_mut_obj_add_uint(d, o, "hops", e.hops);
            }
            break;
        case ROLE_ASSISTANT:
            {
                yyjson_mut_obj_add_str(d, o, "role", ASSISTANT);
                yyjson_mut_val * rounds = yyjson_mut_obj_add_arr(d, o, "rounds");
                for (const conversation_round & r : e.rounds) {
                    if (form == FOLLOWED || settles(r)) {
                        yyjson_mut_arr_append(rounds, round_val(d, r, form));
                    }
                }
                if (e.error) {
                    json_ref(d, o, "error", *e.error);
                }
                if (e.compaction) {
                    yyjson_mut_obj_add_true(d, o, "compaction");
                }
                if (e.stats) {
                    yyjson_mut_val * stats = yyjson_mut_obj_add_obj(d, o, "stats");
                    yyjson_mut_obj_add_val(d, stats, "tokens", number_val(d, e.stats->tokens));
                    yyjson_mut_obj_add_val(d, stats, "generation", number_val(d, e.stats->generation));
                    yyjson_mut_obj_add_val(d, stats, "system", number_val(d, e.stats->system));
                    if (e.stats->context) {
                        yyjson_mut_obj_add_val(d, stats, "context", number_val(d, *e.stats->context));
                    }
                }
                break;
            }
        case ROLE_CLI:
            yyjson_mut_obj_add_str(d, o, "role", CLI);
            json_ref(d, o, "input", e.input);
            json_ref(d, o, "output", e.output);
            yyjson_mut_obj_add_bool(d, o, "ok", e.ok);
            break;
    }
    return o;
}

// an entry, its message then where it sits in the tree
static yyjson_mut_val * entry_val(yyjson_mut_doc * d, const conversation_entry & e, form_t form) {
    yyjson_mut_val * o = message_val(d, e, form);
    json_ref(d, o, "id", e.id);
    add_link(d, o, "parent", e.parent);
    yyjson_mut_obj_add_val(d, o, "time", number_val(d, e.time));
    return o;
}

static yyjson_mut_val * scheduled_val(yyjson_mut_doc * d, const conversation & c) {
    yyjson_mut_val * list = yyjson_mut_arr(d);
    for (const auto & m : c.scheduled) {
        yyjson_mut_val * o = yyjson_mut_arr_add_obj(d, list);
        json_ref(d, o, "at", m.first);
        json_ref(d, o, "text", m.second);
    }
    return list;
}

static yyjson_mut_val * conversation_val(yyjson_mut_doc * d, const conversation & c, form_t form) {
    yyjson_mut_val * o = yyjson_mut_obj(d);
    json_ref(d, o, "id", c.id);
    json_ref(d, o, "title", c.title);
    yyjson_mut_obj_add_val(d, o, "updated", number_val(d, c.updated));
    if (c.pinned) {
        yyjson_mut_obj_add_true(d, o, "pinned");
    }
    if (!c.model.empty()) {
        json_ref(d, o, "model", c.model);
    }
    if (!c.scheduled.empty()) {
        yyjson_mut_obj_add_val(d, o, "scheduled", scheduled_val(d, c));
    }
    add_link(d, o, "leaf", c.leaf);
    yyjson_mut_val * entries = yyjson_mut_obj_add_arr(d, o, "entries");
    for (const conversation_entry & e : c.entries) {
        yyjson_mut_arr_append(entries, entry_val(d, e, form));
    }
    return o;
}

// a value written as JSON, every secret sealed as decoded
static std::string sealed(yyjson_mut_doc * d, yyjson_mut_val * root, const words_t & secrets) {
    yyjson_mut_doc_set_root(d, root);
    seal_doc(d, secrets);
    return json_write(d);
}

std::string conversation_json(const conversation & c, const words_t & secrets) {
    const json_mut doc = json_new();
    return sealed(doc.get(), conversation_val(doc.get(), c, FOLLOWED), secrets);
}

std::string conversation_scheduled_json(const conversation & c, const words_t & secrets) {
    const json_mut doc = json_new();
    return sealed(doc.get(), scheduled_val(doc.get(), c), secrets);
}

std::string conversation_entry_json(const conversation_entry & e, const words_t & secrets) {
    const json_mut doc = json_new();
    return sealed(doc.get(), entry_val(doc.get(), e, FOLLOWED), secrets);
}

std::string conversation_round_json(const conversation_round & r, const words_t & secrets) {
    const json_mut doc = json_new();
    return sealed(doc.get(), round_val(doc.get(), r, FOLLOWED), secrets);
}

std::string conversation_call_json(const conversation_call & c, const words_t & secrets) {
    const json_mut doc = json_new();
    return sealed(doc.get(), call_val(doc.get(), c, FOLLOWED), secrets);
}

std::string conversation_file(const std::vector<const conversation *> & conversations, const words_t & secrets) {
    const json_mut   doc  = json_new();
    yyjson_mut_val * root = yyjson_mut_obj(doc.get());
    yyjson_mut_obj_add_str(doc.get(), root, MARK, CONVERSATIONS);
    yyjson_mut_val * list = yyjson_mut_obj_add_arr(doc.get(), root, "conversations");
    for (const conversation * c : conversations) {
        yyjson_mut_arr_append(list, conversation_val(doc.get(), *c, SETTLED));
    }
    return sealed(doc.get(), root, secrets) + "\n";
}

std::string conversation_gained(const conversation_entry & e, size_t from, const words_t & secrets) {
    const json_mut   doc  = json_new();
    yyjson_mut_doc * d    = doc.get();
    yyjson_mut_val * root = yyjson_mut_obj(d);
    const auto       at   = e.rounds.begin() + (std::ptrdiff_t) from;
    json_ref(d, root, "entry", e.id);
    yyjson_mut_obj_add_uint(
        d, root, "at",
        (uint64_t) std::count_if(e.rounds.begin(), at, [](const conversation_round & r) { return settles(r); }));
    yyjson_mut_val * rounds = yyjson_mut_obj_add_arr(d, root, "rounds");
    for (auto r = at; r != e.rounds.end(); ++r) {
        if (settles(*r)) {
            yyjson_mut_arr_append(rounds, round_val(d, *r, SETTLED));
        }
    }
    return sealed(d, root, secrets) + "\n";
}

std::string conversation_stopped(const std::string & output) {
    return output.empty() ? STOPPED : output + (output.back() == '\n' ? "" : "\n") + STOPPED;
}

std::vector<conversation_round> conversation_settled(const std::vector<conversation_round> & rounds) {
    std::vector<conversation_round> out;
    for (const conversation_round & held : rounds) {
        if (!settles(held)) {
            continue;
        }
        conversation_round r = held;
        r.calls.erase(
            std::remove_if(r.calls.begin(), r.calls.end(), [](const conversation_call & c) { return !settles(c); }),
            r.calls.end());
        for (conversation_call & c : r.calls) {
            if (!c.ok) {
                c.result = conversation_stopped(c.result);
                c.ok     = false;
            }
        }
        out.push_back(std::move(r));
    }
    return out;
}

std::string conversation_uuid(uint64_t high, uint64_t low) {
    unsigned char b[16];
    for (int i = 0; i < 8; i++) {
        b[i]     = (unsigned char) (high >> (8 * i));
        b[8 + i] = (unsigned char) (low >> (8 * i));
    }
    // the bits that say it is random, version 4, variant 10
    b[6]                          = (unsigned char) ((b[6] & 0x0f) | 0x40);
    b[8]                          = (unsigned char) ((b[8] & 0x3f) | 0x80);
    static const char * const HEX = "0123456789abcdef";
    std::string               out;
    for (int i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10) {
            out += '-';
        }
        out += HEX[b[i] >> 4];
        out += HEX[b[i] & 15];
    }
    return out;
}

// the 64 bits a seed gives, the seed moving on: SplitMix64
static uint64_t drawn(uint64_t & seed) {
    seed += 0x9e3779b97f4a7c15ull;
    uint64_t z = seed;
    z          = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z          = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

std::string conversation_next(uint64_t & seed) {
    const uint64_t high = drawn(seed);
    return conversation_uuid(high, drawn(seed));
}

size_t conversation_append(conversation &                     c,
                           const std::optional<std::string> & parent,
                           conversation_entry                 e,
                           const std::string &                id,
                           double                             now) {
    e.id     = id;
    e.parent = parent;
    e.time   = std::floor(now);
    c.leaf   = e.id;
    c.entries.push_back(std::move(e));
    return c.entries.size() - 1;
}

size_t conversation_say(conversation &                     c,
                        const std::optional<std::string> & parent,
                        const std::string &                text,
                        const std::string &                id,
                        double                             now,
                        const std::string &                scheduled,
                        const conversation_writer &        by) {
    if (c.title.empty()) {
        c.title = conversation_cut(text, TITLE_LENGTH);
    }
    conversation_entry e;
    e.role       = ROLE_USER;
    e.text       = text;
    e.scheduled  = scheduled;
    e.automation = by.automation;
    e.from       = by.from;
    e.hops       = by.hops;
    return conversation_append(c, parent, std::move(e), id, now);
}

size_t conversation_hops(const conversation & c, const std::string & id) {
    size_t hops = 0;
    for (const conversation_entry * e : conversation_path(c, id)) {
        if (e->role == ROLE_USER && !e->automation && e->scheduled.empty()) {
            hops = e->hops;
        }
    }
    return hops;
}

// an entry follows one that stands before it, so one walk over the entries
// meets a whole branch, from its end up or from its start down
std::vector<const conversation_entry *> conversation_path(const conversation & c, const std::string & id) {
    std::vector<const conversation_entry *> out;
    std::optional<std::string>              next = id;
    for (auto e = c.entries.rbegin(); next && e != c.entries.rend(); ++e) {
        if (e->id == *next) {
            out.push_back(&*e);
            next = e->parent;
        }
    }
    std::reverse(out.begin(), out.end());
    return out;
}

std::string conversation_latest(const conversation & c, const std::string & id) {
    std::set<std::string> under{ id };
    std::string           last = id;
    for (const conversation_entry & e : c.entries) {
        if (e.parent && under.count(*e.parent)) {
            under.insert(e.id);
            last = e.id;
        }
    }
    return last;
}

void conversation_drop(conversation & c, const std::string & id) {
    std::optional<std::string> parent;
    for (const conversation_entry & e : c.entries) {
        if (e.id == id) {
            parent = e.parent;
        }
    }
    c.entries.erase(
        std::remove_if(c.entries.begin(), c.entries.end(), [&](const conversation_entry & e) { return e.id == id; }),
        c.entries.end());
    for (conversation_entry & e : c.entries) {
        if (e.parent == id) {
            e.parent = parent;
        }
    }
    if (c.leaf == id) {
        c.leaf = parent;
    }
}

// entries leave, the thread ending on leaf; a title one of them gave is taken
// of the first message that stays, so nothing tells of them
static void leave(conversation & c, const std::set<std::string> & gone, const std::optional<std::string> & leaf) {
    bool named = false;
    c.entries.erase(
        std::remove_if(c.entries.begin(), c.entries.end(),
                       [&](const conversation_entry & e) {
                           if (!gone.count(e.id)) {
                               return false;
                           }
                           named = named || (e.role == ROLE_USER && c.title == conversation_cut(e.text, TITLE_LENGTH));
                           return true;
                       }),
        c.entries.end());
    c.leaf = leaf;
    if (named) {
        c.title.clear();
        for (const conversation_entry * e : conversation_path(c, c.leaf.value_or(""))) {
            if (e->role == ROLE_USER) {
                c.title = conversation_cut(e->text, TITLE_LENGTH);
                break;
            }
        }
    }
}

void conversation_prune(conversation & c, const std::string & id) {
    const auto at =
        std::find_if(c.entries.begin(), c.entries.end(), [&](const conversation_entry & e) { return e.id == id; });
    if (at == c.entries.end()) {
        return;
    }
    // the version that shows in its place: the one before it, else after
    std::optional<std::string> next;
    std::set<std::string>      gone{ id };
    for (const conversation_entry & e : c.entries) {
        if (e.parent == at->parent && e.id != id && (!next || &e < &*at)) {
            next = e.id;
        }
        if (e.parent && gone.count(*e.parent)) {
            gone.insert(e.id);
        }
    }
    const std::optional<std::string> shown = next ? conversation_latest(c, *next) : at->parent;
    leave(c, gone, c.leaf && !gone.count(*c.leaf) ? c.leaf : shown);
}

void conversation_keep(conversation & c, const std::string & id) {
    std::set<std::string> gone;
    for (const conversation_entry & e : c.entries) {
        gone.insert(e.id);
    }
    for (const conversation_entry * e : conversation_path(c, id)) {
        gone.erase(e->id);
    }
    leave(c, gone, id);
}

std::string conversation_shown(const std::string & id) {
    return id.substr(0, ID_SHOWN);
}

std::string conversation_cut(const std::string & text, size_t characters) {
    size_t i = 0;
    for (size_t n = 0; i < text.size(); i++) {
        if (((unsigned char) text[i] & 0xC0) != 0x80 && n++ == characters) {
            break;
        }
    }
    return text.substr(0, i);
}

std::string conversation_titled(const std::string & title) {
    return title.empty() ? "" : " " + quote(title);
}
