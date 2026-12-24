// library.cpp: the conversations of a host, held under one lock, each
// with the version of the library it last changed at, the version of its
// last change a page needs whole, and whether its file is owed

#include "lib/library.h"

#include "engine/seal.h"
#include "lib/json.h"
#include "lib/log.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <set>
#include <string_view>

// a conversation, the versions of the library it last changed and grew at,
// the entry a turn grows, its pulse, what it asks, the messages that wait
// for it, why its file is not written, and whether its file is owed
struct held {
    conversation              c;
    uint64_t                  version   = 0;
    uint64_t                  structure = 0;
    // Last change of each field, shared by every follower.
    uint64_t                  leaf      = 0;
    uint64_t                  title     = 0;
    uint64_t                  model     = 0;
    uint64_t                  scheduled = 0;
    uint64_t                  updated   = 0;
    uint64_t                  pinned    = 0;
    std::string               live;
    std::string               turn;
    std::string               asking;
    std::vector<turn_waiting> waiting;
    uint64_t                  queued = 0;
    std::string               unwritten;
    bool                      owed  = false;
    // whether its file is to be written whole, and the first round of the
    // entry a turn grows that its file may not hold as it ended
    bool                      whole = true;
    size_t                    filed = 0;
    // the entries of the file every writer of it knows: those it held when
    // it was last read, stored or taken, and those of the file being stored
    words_t                   known;
    words_t                   storing;
    // the replies a turn grew here, which no other writer holds further
    // than this one
    words_t                   grown;
};

// the ids of the entries of a conversation
static words_t entries_of(const conversation & c) {
    words_t ids;
    for (const conversation_entry & e : c.entries) {
        ids.push_back(e.id);
    }
    return ids;
}

static std::mutex              g_mutex;
static std::condition_variable g_changed;
static std::vector<held>       g_held;
static uint64_t                g_version = 0;
// how many times conversations went, so a follower looks for those gone only
// when some did
static uint64_t                g_went    = 0;
// the conversations gone whose file is still to remove
static words_t                 g_gone;
// the conversations gone whose file a host took to erase and has not told
// erased yet: owed again with whatever the library owes next
static words_t                 g_erasing;
// the secrets of the running configuration and when the pages last
// needed every conversation again
static words_t                 g_sealed;
static uint64_t                g_resealed = 0;

void library_seal(words_t secrets) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (secrets == g_sealed) {
        return;
    }
    g_sealed   = std::move(secrets);
    g_resealed = ++g_version;
    for (held & h : g_held) {
        h.whole = true;
    }
    g_changed.notify_all();
}

static std::vector<held>::iterator find_held(const std::string & id) {
    return std::find_if(g_held.begin(), g_held.end(), [&](const held & h) { return h.c.id == id; });
}

// the newest first
static void sort_held() {
    std::stable_sort(g_held.begin(), g_held.end(),
                     [](const held & a, const held & b) { return a.c.updated > b.c.updated; });
}

void library_load(std::vector<conversation> found) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (conversation & c : found) {
        held h;
        h.structure = g_version + 1;
        h.c         = std::move(c);
        h.known     = entries_of(h.c);
        g_held.push_back(std::move(h));
    }
    sort_held();
    // those that came are told to whoever follows already
    ++g_version;
    g_changed.notify_all();
}

void library_each(const std::function<void(const conversation &)> & read_one) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const held & h : g_held) {
        read_one(h.c);
    }
}

bool library_read(const std::string & id, const std::function<void(const conversation &)> & read_one) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it == g_held.end()) {
        return false;
    }
    read_one(it->c);
    return true;
}

std::string library_live(const std::string & id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    return it == g_held.end() ? "" : it->live;
}

layer library_kept(const std::string & id) {
    layer out;
    library_read(id, [&](const conversation & c) {
        if (!c.model.empty()) {
            out[CONVERSATION_MODEL] = c.model;
        }
        if (!c.title.empty()) {
            out[CONVERSATION_TITLE] = c.title;
        }
        for (const auto & m : c.scheduled) {
            out[std::string(CONVERSATION_AT) + " " + m.first] = m.second;
        }
    });
    return out;
}

void library_keeps(conversation & c, const layer & kept) {
    const auto held = [&](const char * key) {
        const auto it = kept.find(key);
        return it == kept.end() ? "" : it->second.value_or("");
    };
    c.model = held(CONVERSATION_MODEL);
    c.title = held(CONVERSATION_TITLE);
    c.scheduled.clear();
    const std::string at = std::string(CONVERSATION_AT) + " ";
    for (const auto & kv : kept) {
        if (starts_with(kv.first, at) && kv.second) {
            c.scheduled[kv.first.substr(at.size())] = *kv.second;
        }
    }
}

void library_create(const conversation & c) {
    std::lock_guard<std::mutex> lock(g_mutex);
    held                        h;
    h.c         = c;
    h.version   = ++g_version;
    h.structure = h.version;
    h.owed      = true;
    g_held.push_back(std::move(h));
    sort_held();
    g_changed.notify_all();
}

std::string library_change(const std::string &                                id,
                           const std::function<std::string(conversation &)> & change,
                           library_edit                                       edit) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it == g_held.end()) {
        return "unknown conversation \"" + id + "\"";
    }
    conversation & c      = it->c;
    const size_t   count  = c.entries.size();
    const bool     update = edit == LIBRARY_UPDATE || edit == LIBRARY_REPLY;
    conversation   saved;
    if (edit == LIBRARY_CHANGE) {
        saved = c;
    } else if (update) {
        saved.title     = c.title;
        saved.model     = c.model;
        saved.scheduled = c.scheduled;
        saved.leaf      = c.leaf;
        saved.updated   = c.updated;
        saved.pinned    = c.pinned;
    }
    const std::string refused = change(edit == LIBRARY_CHANGE ? saved : c);
    if (!refused.empty()) {
        if (update) {
            c.entries.resize(count);
            c.title     = std::move(saved.title);
            c.model     = std::move(saved.model);
            c.scheduled = std::move(saved.scheduled);
            c.leaf      = std::move(saved.leaf);
            c.updated   = saved.updated;
            c.pinned    = saved.pinned;
        }
        return refused;
    }
    if (update) {
        bool       changed = count != c.entries.size();
        const auto mark    = [&](uint64_t & version, bool differs) {
            if (differs) {
                version = g_version + 1;
                changed = true;
            }
        };
        mark(it->leaf, saved.leaf != c.leaf);
        mark(it->title, saved.title != c.title);
        mark(it->model, saved.model != c.model);
        mark(it->scheduled, saved.scheduled != c.scheduled);
        mark(it->updated, saved.updated != c.updated);
        mark(it->pinned, saved.pinned != c.pinned);
        if (!changed) {
            return "";
        }
    }
    it->version = ++g_version;
    if (edit == LIBRARY_REPLY) {
        it->live  = c.entries.back().id;
        it->filed = 0;
    } else if (edit == LIBRARY_FINISH) {
        it->live.clear();
    } else if (edit == LIBRARY_CHANGE) {
        c             = std::move(saved);
        it->structure = it->version;
    }
    it->owed  = true;
    it->whole = true;
    if (edit == LIBRARY_CHANGE || it->updated == it->version) {
        sort_held();
    }
    g_changed.notify_all();
    return "";
}

void library_keep(const std::string & id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it != g_held.end()) {
        it->owed = true;
        g_changed.notify_all();
    }
}

bool library_grow(const std::string &                               id,
                  const std::string &                               entry,
                  const std::function<void(conversation_entry &)> & grow) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it == g_held.end()) {
        return false;
    }
    for (conversation_entry & e : it->c.entries) {
        if (e.id == entry) {
            grow(e);
            it->version = ++g_version;
            if (it->live != entry) {
                it->live      = entry;
                it->filed     = 0;
                it->structure = it->version;
            }
            if (std::find(it->grown.begin(), it->grown.end(), entry) == it->grown.end()) {
                it->grown.push_back(entry);
            }
            g_changed.notify_all();
            return true;
        }
    }
    return false;
}

void library_turn(const std::string & id, const std::string & pulse) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it != g_held.end()) {
        it->turn    = pulse;
        it->version = ++g_version;
        g_changed.notify_all();
    }
}

void library_asking(const std::string & id, const std::string & question) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it != g_held.end()) {
        it->asking  = question;
        it->version = ++g_version;
        g_changed.notify_all();
    }
}

void library_waiting(const std::string & id, const std::vector<turn_waiting> & messages) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it != g_held.end()) {
        it->waiting = messages;
        it->version = ++g_version;
        it->queued  = messages.empty() ? 0 : it->version;
        g_changed.notify_all();
    }
}

void library_written(const std::string & id, const std::string & unwritten) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    if (it == g_held.end()) {
        // the file of a conversation gone is erased: no more owed
        if (unwritten.empty()) {
            g_erasing.erase(std::remove(g_erasing.begin(), g_erasing.end(), id), g_erasing.end());
        }
        return;
    }
    if (unwritten.empty()) {
        it->known = it->storing;
    } else {
        it->whole = true;
    }
    if (it->unwritten != unwritten) {
        it->unwritten = unwritten;
        it->version   = ++g_version;
        g_changed.notify_all();
    }
}

std::string library_unwritten(const std::string & id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = find_held(id);
    return it == g_held.end() ? "" : it->unwritten;
}

void library_remove(const words_t & ids) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const std::string & id : ids) {
        g_held.erase(std::remove_if(g_held.begin(), g_held.end(), [&](const held & h) { return h.c.id == id; }),
                     g_held.end());
        g_gone.push_back(id);
        ++g_went;
        ++g_version;
        g_changed.notify_all();
        const log_scope scope({ log_current().origin, id });
        log_info("Library", "Erased");
    }
}

library_took library_taken(std::vector<conversation>                  found,
                           const words_t &                            gone,
                           const std::map<std::string, std::string> & growing) {
    std::lock_guard<std::mutex> lock(g_mutex);
    library_took                took;
    for (const std::string & id : gone) {
        g_held.erase(std::remove_if(g_held.begin(), g_held.end(), [&](const held & h) { return h.c.id == id; }),
                     g_held.end());
        ++g_went;
        const log_scope scope({ log_current().origin, id });
        log_info("Library", "Erased elsewhere");
    }
    for (conversation & c : found) {
        const auto it = find_held(c.id);
        held       h;
        // a follower that holds the one it replaces gets this one whole
        h.structure = g_version + 1;
        h.c         = std::move(c);
        h.known     = entries_of(h.c);
        const log_scope scope({ log_current().origin, h.c.id });
        log_info("Library", "Stored elsewhere");
        if (it == g_held.end()) {
            g_held.push_back(std::move(h));
            continue;
        }
        const auto filed = [&] {
            return conversation_file({ &h.c }, g_sealed);
        };
        const std::string             stored = filed();
        const std::set<std::string>   known(it->known.begin(), it->known.end());
        std::map<std::string, size_t> theirs;
        for (size_t i = 0; i < h.c.entries.size(); i++) {
            theirs[h.c.entries[i].id] = i;
        }
        // the replies this writer answers for: the one its turn writes, and
        // those a turn grew here
        const auto            turn = growing.find(h.c.id);
        std::set<std::string> replies(it->grown.begin(), it->grown.end());
        if (turn != growing.end()) {
            replies.insert(turn->second);
        }
        bool added = false;
        for (conversation_entry & mine : it->c.entries) {
            const auto there = theirs.find(mine.id);
            if (there != theirs.end()) {
                if (replies.count(mine.id)) {
                    h.c.entries[there->second] = std::move(mine);
                }
            } else if (!known.count(mine.id) && (!mine.parent || theirs.count(*mine.parent))) {
                // an entry that entered here since the file both knew, the
                // one it follows still standing: one the other writer took
                // away was known, and stays away
                theirs[mine.id] = h.c.entries.size();
                h.c.entries.push_back(std::move(mine));
                added = true;
            }
        }
        if (added) {
            // the thread ends where it ended here, on what entered here
            if (it->c.leaf && theirs.count(*it->c.leaf)) {
                h.c.leaf = it->c.leaf;
            }
            h.c.updated = std::max(h.c.updated, it->c.updated);
        }
        h.live  = it->live;
        h.grown = it->grown;
        if (turn != growing.end() && (turn->second.empty() || theirs.count(turn->second))) {
            h.turn    = it->turn;
            h.asking  = it->asking;
            h.waiting = it->waiting;
            h.queued  = it->queued;
            took.going.push_back(h.c.id);
        }
        // owed only for what this writer holds that the other did not store,
        // as its file would hold it: two writers that owed each other what
        // both hold would store it forever; what is owed is not written yet,
        // as its host said before
        h.owed      = filed() != stored;
        h.unwritten = h.owed ? it->unwritten : "";
        if (h.owed) {
            took.owed.push_back(h.c.id);
        }
        *it = std::move(h);
    }
    sort_held();
    ++g_version;
    g_changed.notify_all();
    return took;
}

// whether a file is owed, under the lock
static bool owing() {
    return !g_gone.empty() || std::any_of(g_held.begin(), g_held.end(), [](const held & h) { return h.owed; });
}

bool library_owing(int wait_ms) {
    std::unique_lock<std::mutex> lock(g_mutex);
    // an erase its host could not make wakes no one: it is owed again once
    // the wait is over, so its host tries it again at that pace
    return g_changed.wait_for(lock, std::chrono::milliseconds(wait_ms), owing) || !g_erasing.empty();
}

std::vector<library_file> library_owed(bool gains) {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<library_file>   out;
    // a conversation gone is owed until its host tells its file erased; one
    // that came back under its id is written instead
    words_t                     erasing;
    for (const words_t * gone : { &g_erasing, &g_gone }) {
        for (const std::string & id : *gone) {
            if (find_held(id) == g_held.end() && std::find(erasing.begin(), erasing.end(), id) == erasing.end()) {
                erasing.push_back(id);
                out.push_back({ id, std::nullopt });
            }
        }
    }
    g_erasing = erasing;
    g_gone.clear();
    for (held & h : g_held) {
        if (h.owed) {
            const auto live = std::find_if(h.c.entries.begin(), h.c.entries.end(),
                                           [&](const conversation_entry & e) { return e.id == h.live; });
            const bool line = gains && !h.whole && live != h.c.entries.end();
            out.push_back(
                { h.c.id, line ? conversation_gained(*live, h.filed, g_sealed) : conversation_file({ &h.c }, g_sealed),
                  line });
            // a round another one follows ended
            h.filed   = live == h.c.entries.end() || live->rounds.empty() ? 0 : live->rounds.size() - 1;
            h.whole   = false;
            h.owed    = false;
            h.storing = entries_of(h.c);
        }
    }
    return out;
}

// the value, which may be a whole conversation, moves into its event
static std::string set_event(const std::string & path, std::string value) {
    value.insert(0, "{\"set\":[" + path + "],\"value\":");
    value += "}\n";
    return value;
}

static std::string add_value(const std::string & path, const std::string & value) {
    return "{\"add\":[" + path + "],\"value\":" + value + "}\n";
}

// A secret that straddles the last event and this one changes text already
// sent. Look back at most a secret's length and replace just that field.
static std::string add_text(const std::string & path,
                            const std::string & text,
                            size_t &            seen,
                            const words_t &     secrets) {
    const size_t from = seen;
    seen              = text.size();
    for (const std::string & secret : secrets) {
        const size_t left = std::min(from, secret.size() - 1);
        if (left && std::string_view(text).substr(from - left, left + secret.size() - 1).find(secret) < left) {
            return set_event(path, json_quote(seal_text(text, secrets)));
        }
    }
    return "{\"add\":[" + path + "],\"text\":" + json_quote(seal_text(text.substr(from), secrets)) + "}\n";
}

// the items the protocol of a round keeps, as the round writes them
static std::string opaque_json(const conversation_round & r, const words_t & secrets) {
    const std::string json = conversation_round_json(r, secrets);
    const json_doc    doc  = json_read(json);
    return json_write(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "opaque"));
}

// the shape of a round, and of an entry, as they stand
static size_t opaque_of(const conversation_round & r) {
    return r.opaque ? r.opaque->items.size() : 0;
}

static library_shape::round round_shape(const conversation_round & r) {
    library_shape::round s{ r.reasoning.size(), r.text.size(), opaque_of(r), {} };
    for (const conversation_call & c : r.calls) {
        s.calls.push_back({ c.name.size(), c.args.size(), c.result.size(), c.ok.has_value() });
    }
    return s;
}

static library_shape shape_of(const conversation_entry & e, size_t index) {
    library_shape s;
    s.entry = index;
    for (const conversation_round & r : e.rounds) {
        s.rounds.push_back(round_shape(r));
    }
    return s;
}

// what an entry grew by since its shape, the shape grown with it; at is the
// path of the entry
static std::string grown(const conversation_entry & e,
                         library_shape &            s,
                         const std::string &        at,
                         const words_t &            secrets) {
    std::string out;
    for (size_t r = 0; r < e.rounds.size(); r++) {
        const conversation_round & round = e.rounds[r];
        const std::string          rp    = at + ",\"rounds\"," + std::to_string(r);
        if (r == s.rounds.size()) {
            out += add_value(at + ",\"rounds\"", conversation_round_json(round, secrets));
            s.rounds.push_back(round_shape(round));
            continue;
        }
        library_shape::round & sr = s.rounds[r];
        if (round.reasoning.size() > sr.reasoning) {
            out += add_text(rp + ",\"reasoning\"", round.reasoning, sr.reasoning, secrets);
        }
        if (round.text.size() > sr.text) {
            out += add_text(rp + ",\"text\"", round.text, sr.text, secrets);
        }
        if (opaque_of(round) != sr.opaque) {
            out += set_event(rp + ",\"opaque\"", opaque_json(round, secrets));
            sr.opaque = opaque_of(round);
        }
        for (size_t c = 0; c < round.calls.size(); c++) {
            const conversation_call & call = round.calls[c];
            const std::string         cp   = rp + ",\"calls\"," + std::to_string(c);
            if (c == sr.calls.size()) {
                out += add_value(rp + ",\"calls\"", conversation_call_json(call, secrets));
                sr.calls.push_back({ call.name.size(), call.args.size(), call.result.size(), call.ok.has_value() });
                continue;
            }
            library_shape::call & sc = sr.calls[c];
            if (call.ok && !sc.done) {
                out += set_event(cp, conversation_call_json(call, secrets));
                sc = { call.name.size(), call.args.size(), call.result.size(), true };
                continue;
            }
            if (call.name.size() > sc.name) {
                out += add_text(cp + ",\"name\"", call.name, sc.name, secrets);
            }
            if (call.args.size() > sc.args) {
                out += add_text(cp + ",\"args\"", call.args, sc.args, secrets);
            }
            if (call.result.size() > sc.result) {
                out += add_text(cp + ",\"result\"", call.result, sc.result, secrets);
            }
        }
    }
    return out;
}

// what a follower holds of a conversation sent whole
static library_held whole(const held & h) {
    library_held out{ h.version, h.structure, h.c.entries.size(), "", "", 0, "", {} };
    for (size_t i = 0; i < h.c.entries.size(); ++i) {
        if (h.c.entries[i].id == h.live) {
            out.shape = shape_of(h.c.entries[i], i);
            break;
        }
    }
    return out;
}

// the messages that wait for a turn as a page reads them, sealed with the
// secrets configured when it does
static std::string waiting_json(const held & h) {
    if (h.waiting.empty()) {
        return "null";
    }
    const json_mut   made = json_new();
    yyjson_mut_val * list = yyjson_mut_arr(made.get());
    yyjson_mut_doc_set_root(made.get(), list);
    for (const turn_waiting & w : h.waiting) {
        yyjson_mut_val * one = yyjson_mut_arr_add_obj(made.get(), list);
        json_put(made.get(), one, "id", w.id);
        json_put(made.get(), one, "text", seal_text(w.text, g_sealed));
    }
    return json_write(made);
}

// what a follower is told of the turn of a conversation and of its file,
// each part once it differs from what the follower holds: its pulse, what it
// asks, the messages that wait for it, why its file is not written
static std::string turn_of(const held & h, library_held & mine) {
    std::string out;
    if (mine.turn != h.turn) {
        out += set_event(json_quote(h.c.id) + ",\"turn\"", h.turn.empty() ? "null" : h.turn);
        mine.turn = h.turn;
    }
    if (mine.asking != h.asking) {
        out += set_event(json_quote(h.c.id) + ",\"asking\"", h.asking.empty() ? "null" : h.asking);
        mine.asking = h.asking;
    }
    if (mine.waiting != h.queued) {
        out += set_event(json_quote(h.c.id) + ",\"waiting\"", waiting_json(h));
        mine.waiting = h.queued;
    }
    if (mine.unwritten != h.unwritten) {
        out += set_event(json_quote(h.c.id) + ",\"unwritten\"", h.unwritten.empty() ? "null" : json_quote(h.unwritten));
        mine.unwritten = h.unwritten;
    }
    return out;
}

std::string library_follow(library_follower & f, int wait_ms, double now) {
    std::unique_lock<std::mutex> lock(g_mutex);
    if (f.started && wait_ms > 0) {
        g_changed.wait_for(lock, std::chrono::milliseconds(wait_ms), [&] { return g_version != f.seen; });
    }
    // nothing changed since the follower last asked: nothing to tell, whatever
    // the library holds
    if (f.started && f.seen == g_version) {
        return "";
    }
    if (f.seen < g_resealed) {
        f = {};
    }
    f.seen                  = g_version;
    const words_t & secrets = g_sealed;
    std::string     out;
    // write the conversations straight into the first event, the turns after it
    if (!f.started) {
        f.started = true;
        out       = "{\"set\":[],\"value\":{\"protocol\":" + std::to_string(LIBRARY_PROTOCOL) +
              ",\"now\":" + std::to_string((int64_t) now) + ",\"conversations\":[";
        std::string turns;
        for (size_t i = 0; i < g_held.size(); i++) {
            const held & h = g_held[i];
            if (i != 0) {
                out += ',';
            }
            out += conversation_json(h.c, secrets);
            f.held[h.c.id] = whole(h);
            turns += turn_of(h, f.held[h.c.id]);
        }
        out += "]}}\n";
        out += turns;
        return out;
    }
    for (const held & h : g_held) {
        const auto it = f.held.find(h.c.id);
        if (it == f.held.end() || it->second.structure != h.structure) {
            std::string event = set_event(json_quote(h.c.id), conversation_json(h.c, secrets));
            out               = out.empty() ? std::move(event) : out + event;
            f.held[h.c.id]    = whole(h);
            out += turn_of(h, f.held[h.c.id]);
            continue;
        }
        library_held & mine = it->second;
        if (mine.version == h.version) {
            continue;
        }
        const uint64_t seen = mine.version;
        mine.version        = h.version;
        out += turn_of(h, mine);
        // A reply may have ended and another begun since the page read.
        // Its index stands until a change that sends the conversation whole.
        if (mine.shape.entry) {
            const size_t               i  = *mine.shape.entry;
            const conversation_entry & e  = h.c.entries[i];
            const std::string          at = json_quote(h.c.id) + ",\"entries\"," + std::to_string(i);
            if (e.id == h.live) {
                out += grown(e, mine.shape, at, secrets);
            } else {
                out += set_event(at, conversation_entry_json(e, secrets));
                mine.shape = {};
            }
        }
        if (mine.entries < h.c.entries.size()) {
            const std::string id = json_quote(h.c.id);
            for (; mine.entries < h.c.entries.size(); ++mine.entries) {
                const conversation_entry & e = h.c.entries[mine.entries];
                out += add_value(id + ",\"entries\"", conversation_entry_json(e, secrets));
                if (e.id == h.live) {
                    mine.shape = shape_of(e, mine.entries);
                }
            }
        }
        if (h.leaf > seen && h.c.leaf) {
            out += set_event(json_quote(h.c.id) + ",\"leaf\"", json_quote(seal_text(*h.c.leaf, secrets)));
        }
        if (h.title > seen) {
            out += set_event(json_quote(h.c.id) + ",\"title\"", json_quote(seal_text(h.c.title, secrets)));
        }
        if (h.model > seen) {
            out += set_event(json_quote(h.c.id) + ",\"model\"",
                             h.c.model.empty() ? "null" : json_quote(seal_text(h.c.model, secrets)));
        }
        if (h.scheduled > seen) {
            out += set_event(json_quote(h.c.id) + ",\"scheduled\"",
                             h.c.scheduled.empty() ? "null" : conversation_scheduled_json(h.c, secrets));
        }
        if (h.updated > seen) {
            out += set_event(json_quote(h.c.id) + ",\"updated\"", std::to_string((int64_t) h.c.updated));
        }
        if (h.pinned > seen) {
            out += set_event(json_quote(h.c.id) + ",\"pinned\"", h.c.pinned ? "true" : "null");
        }
    }
    // the conversations gone, looked for only once one went since the follower
    // last asked, each found by its id among those held
    if (f.gone != g_went) {
        f.gone = g_went;
        std::set<std::string> here;
        for (const held & h : g_held) {
            here.insert(h.c.id);
        }
        for (auto it = f.held.begin(); it != f.held.end();) {
            if (here.count(it->first)) {
                ++it;
                continue;
            }
            out += set_event(json_quote(it->first), "null");
            it = f.held.erase(it);
        }
    }
    return out;
}
