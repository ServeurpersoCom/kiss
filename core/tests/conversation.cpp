// conversation.cpp: the laws of the conversations as files, run as the build
// ends: a file reads whole or is refused with the very place that breaks it,
// and writes back as it was written; the tree comes
// back to a branch as it was last written in and closes over an entry that
// leaves; the library holds one conversation per file named by its id, leaves
// out a file that does not read, writes a change whole, never a secret, and
// tells a follower every conversation, then what changed and each one
// gone; every follower, through any run of changes, read at any pace, holds
// what a new follower gets

#include "lib/changes.h"
#include "lib/file.h"
#include "lib/library.h"
#include "lib/store.h"
#include "tests/laws.h"
#include "yyjson.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>

namespace fs = std::filesystem;

// a conversation holding one turn of each kind, as a file holds it
// the moment the laws give the library and the entries they append
static const double NOW = 1000.5;

static const char * const DEMO = R"({
    "kiss": "conversations",
    "conversations": [{
        "id": "c", "title": "Demo", "updated": 1760000000000, "pinned": true, "leaf": "e3",
        "model": "e/m", "scheduled": [{ "at": "2026-12-24T09:00", "text": "look" }],
        "entries": [
            { "role": "user", "text": "translate hi", "scheduled": "2025-10-09T08:53", "automation": 2, "from": "d", "hops": 3,
              "id": "e1", "parent": null, "time": 1760000000000 },
            { "role": "assistant", "rounds": [
                { "reasoning": "think", "text": "first", "calls": [
                    { "id": "a", "name": "bash", "args": "{\"c\":\"ls\"}", "result": "out", "ok": true,
                      "images": [{ "mime": "image/png", "data": "AAAA" }] }] },
                { "reasoning": "again", "text": "", "calls": [],
                  "opaque": { "protocol": "messages", "items": [{ "type": "thinking", "signature": "s" }] } },
                { "reasoning": "", "text": "salut", "calls": [] }],
              "error": "stopped", "stats": { "tokens": 3, "generation": 20, "system": 50 },
              "id": "e2", "parent": "e1", "time": 1760000000001 },
            { "role": "cli", "input": "show title", "output": "title Demo", "ok": true,
              "id": "e3", "parent": "e2", "time": 1760000000002 }]
    }]
})";

// the conversations as a page holds them, by id, every event it got applied
// in order as sync.ts applies them, and the protocol the first one named
struct page_t {
    std::shared_ptr<yyjson_mut_doc> doc{ yyjson_mut_doc_new(nullptr), yyjson_mut_doc_free };
    yyjson_mut_val *                all      = nullptr;
    int64_t                         protocol = 0;
    bool                            lost     = false;

    page_t() {
        all = yyjson_mut_obj(doc.get());
        yyjson_mut_doc_set_root(doc.get(), all);
    }
};

static yyjson_mut_val * child(yyjson_mut_val * node, yyjson_val * key) {
    return yyjson_is_str(key) ? yyjson_mut_obj_get(node, yyjson_get_str(key)) :
                                yyjson_mut_arr_get(node, yyjson_get_uint(key));
}

// the value under key of node replaced
static void put(yyjson_mut_doc * doc, yyjson_mut_val * node, yyjson_val * key, yyjson_mut_val * value) {
    if (yyjson_is_str(key)) {
        yyjson_mut_obj_remove_key(node, yyjson_get_str(key));
        if (value) {
            yyjson_mut_obj_add(node, yyjson_mut_strcpy(doc, yyjson_get_str(key)), value);
        }
    } else {
        yyjson_mut_arr_replace(node, yyjson_get_uint(key), value);
    }
}

// the events of a stream applied: set replaces what its path names, null
// removing it, the empty path setting every conversation; add appends text to
// a string or a value to a list
static void take(page_t & p, const std::string & events) {
    yyjson_mut_doc * doc = p.doc.get();
    for (size_t at = 0, end; (end = events.find('\n', at)) != std::string::npos; at = end + 1) {
        const std::string                 line = events.substr(at, end - at);
        const std::shared_ptr<yyjson_doc> e(yyjson_read(line.data(), line.size(), 0), yyjson_doc_free);
        yyjson_val *                      root  = yyjson_doc_get_root(e.get());
        yyjson_val *                      set   = yyjson_obj_get(root, "set");
        yyjson_val *                      path  = set ? set : yyjson_obj_get(root, "add");
        yyjson_val *                      value = yyjson_obj_get(root, "value");
        const size_t                      n     = yyjson_arr_size(path);
        if (set && n == 0) {
            p.protocol = yyjson_get_sint(yyjson_obj_get(value, "protocol"));
            yyjson_mut_obj_clear(p.all);
            size_t       i, m;
            yyjson_val * c;
            yyjson_arr_foreach(yyjson_obj_get(value, "conversations"), i, m, c) {
                yyjson_mut_obj_add(p.all, yyjson_mut_strcpy(doc, yyjson_get_str(yyjson_obj_get(c, "id"))),
                                   yyjson_val_mut_copy(doc, c));
            }
            continue;
        }
        yyjson_mut_val * node = p.all;
        for (size_t i = 0; node && i + 1 < n; i++) {
            node = child(node, yyjson_arr_get(path, i));
        }
        yyjson_val *     last   = yyjson_arr_get(path, n - 1);
        yyjson_mut_val * target = node ? child(node, last) : nullptr;
        if (!node || (!set && !target)) {
            p.lost = true;
            continue;
        }
        if (set) {
            put(doc, node, last, yyjson_is_null(value) ? nullptr : yyjson_val_mut_copy(doc, value));
        } else if (yyjson_obj_get(root, "text")) {
            const std::string grown = std::string(yyjson_mut_get_str(target), yyjson_mut_get_len(target)) +
                                      yyjson_get_str(yyjson_obj_get(root, "text"));
            put(doc, node, last, yyjson_mut_strncpy(doc, grown.data(), grown.size()));
        } else {
            yyjson_mut_arr_append(target, yyjson_val_mut_copy(doc, value));
        }
    }
}

// a JSON value written with the keys of every object sorted, so two values
// that hold the same read the same
static std::string canon(yyjson_val * v) {
    if (yyjson_is_obj(v)) {
        std::map<std::string, std::string> keys;
        size_t                             i, n;
        yyjson_val *                       k;
        yyjson_val *                       x;
        yyjson_obj_foreach(v, i, n, k, x) {
            keys[yyjson_get_str(k)] = canon(x);
        }
        std::string out = "{";
        for (const auto & [key, value] : keys) {
            out += (out.size() > 1 ? "," : "") + key + ":" + value;
        }
        return out + "}";
    }
    if (yyjson_is_arr(v)) {
        std::string  out = "[";
        size_t       i, n;
        yyjson_val * x;
        yyjson_arr_foreach(v, i, n, x) {
            out += (i ? "," : "") + canon(x);
        }
        return out + "]";
    }
    const std::shared_ptr<char> text(yyjson_val_write(v, 0, nullptr), free);
    return text.get();
}

// what a page holds, as one text
static std::string held_by(const page_t & p) {
    const std::shared_ptr<char>       text(yyjson_mut_write(p.doc.get(), 0, nullptr), free);
    const std::shared_ptr<yyjson_doc> d(yyjson_read(text.get(), strlen(text.get()), 0), yyjson_doc_free);
    return std::to_string(p.protocol) + " " + canon(yyjson_doc_get_root(d.get()));
}

// what parsing says of a text, empty when it reads
static std::string refusal(const std::string & text) {
    try {
        conversation_parse(text);
        return "";
    } catch (const std::runtime_error & e) {
        return e.what();
    }
}

// what parsing says of the demo changed by change
static std::string altered(const std::function<void(yyjson_mut_doc *)> & change) {
    const std::shared_ptr<yyjson_doc>     in(yyjson_read(DEMO, strlen(DEMO), 0), yyjson_doc_free);
    const std::shared_ptr<yyjson_mut_doc> doc(yyjson_doc_mut_copy(in.get(), nullptr), yyjson_mut_doc_free);
    change(doc.get());
    const std::shared_ptr<char> text(yyjson_mut_write(doc.get(), 0, nullptr), free);
    return refusal(text.get());
}

static void set(yyjson_mut_doc * d, const char * at, yyjson_mut_val * v) {
    yyjson_mut_doc_ptr_set(d, at, v);
}

static void drop(yyjson_mut_doc * d, const char * at) {
    yyjson_mut_doc_ptr_remove(d, at);
}

static yyjson_mut_val * copy(yyjson_mut_doc * d, const char * at) {
    return yyjson_mut_val_mut_copy(d, yyjson_mut_doc_ptr_get(d, at));
}

static void write(const fs::path & path, const std::string & text) {
    FILE * f = fopen(path.u8string().c_str(), "wb");
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

int main() {
    laws_of("conversation_test");
    const std::vector<conversation> read = conversation_parse(DEMO);
    {
        const std::string                 back = conversation_file({ &read[0] }, {});
        const std::shared_ptr<yyjson_doc> a(yyjson_read(DEMO, strlen(DEMO), 0), yyjson_doc_free);
        const std::shared_ptr<yyjson_doc> b(yyjson_read(back.data(), back.size(), 0), yyjson_doc_free);
        law(b && yyjson_equals(yyjson_doc_get_root(a.get()), yyjson_doc_get_root(b.get())),
            "a file writes back as it was written");
    }
    {
        // a tree: e1, its answers e2 then e4, e3 under e2, e5 a command under
        // e4
        conversation t;
        t.entries = {
            { "e1", std::nullopt },
            { "e2", "e1"         },
            { "e3", "e2"         },
            { "e4", "e1"         },
            { "e5", "e4"         }
        };
        t.leaf = "e5";
        law(conversation_latest(t, "e2") == "e3" && conversation_latest(t, "e1") == "e5" &&
                conversation_latest(t, "e5") == "e5",
            "a branch comes back as it was last written in");
        const auto path = [&](const std::string & id) {
            std::string out;
            for (const conversation_entry * e : conversation_path(t, id)) {
                out += e->id;
            }
            return out;
        };
        law(path("e5") == "e1e4e5" && path("e3") == "e1e2e3" && path("e1") == "e1" && path("none").empty(),
            "the history of an entry is its branch from the first one, none for an entry that is gone");
        conversation_drop(t, "e4");
        law(t.entries.size() == 4 && t.entries[3].parent == std::optional<std::string>("e1") && t.leaf == "e5",
            "what follows an entry that leaves follows its parent");
        conversation_drop(t, "e5");
        law(t.leaf == std::optional<std::string>("e1"), "a leaf that leaves gives the leaf to its parent");
    }
    law(read.size() == 1 && read[0].id == "c" && read[0].title == "Demo" && read[0].updated == 1760000000000 &&
            read[0].pinned,
        "a file the page writes reads with its id, title, date and pin");

    const std::string at = "file.conversations[0]";
    const auto        is = [](const std::string & got, const std::string & want) {
        law(got == want, "refused \"" + want + "\", got \"" + got + "\"");
    };
    is(refusal("{"), "not JSON");
    is(altered([](auto d) { set(d, "/kiss", yyjson_mut_str(d, "save")); }), "file.kiss: not conversations");
    is(altered([](auto d) { set(d, "/extra", yyjson_mut_int(d, 1)); }), "file.extra: unknown");
    is(altered([](auto d) { drop(d, "/conversations/0/title"); }), at + ".title: missing");
    is(altered([](auto d) { set(d, "/conversations/0/pinned", yyjson_mut_false(d)); }), at + ".pinned: not true");
    is(altered([](auto d) { drop(d, "/conversations/0/entries/0/time"); }), at + ".entries[0].time: missing");
    is(altered([](auto d) { yyjson_mut_doc_ptr_add(d, "/conversations/1", copy(d, "/conversations/0")); }),
       "file.conversations[1].id: used twice");
    is(altered([](auto d) { set(d, "/conversations/0/entries/0/role", yyjson_mut_str(d, "system")); }),
       at + ".entries[0].role: not one of user assistant cli");
    is(altered([](auto d) { drop(d, "/conversations/0/entries/1/rounds/0/calls/0/ok"); }),
       at + ".entries[1].rounds[0].calls[0].ok: missing");
    is(altered([](auto d) { set(d, "/conversations/0/entries/2/ok", yyjson_mut_str(d, "yes")); }),
       at + ".entries[2].ok: not a boolean");
    is(altered([](auto d) { set(d, "/conversations/0/entries/1/rounds/0/kept", yyjson_mut_real(d, 1.5)); }),
       at + ".entries[1].rounds[0].kept: not a count");
    is(altered([](auto d) { set(d, "/conversations/0/entries/1/rounds/0/kept", yyjson_mut_sint(d, -1)); }),
       at + ".entries[1].rounds[0].kept: not a count");
    {
        const auto made = [](const std::string & text, std::optional<int> kept = std::nullopt) {
            conversation_round r;
            r.text = text;
            r.kept = kept;
            return r;
        };
        const auto texts = [](const std::vector<conversation_round> & rounds) {
            std::string out;
            for (const conversation_round & r : rounds) {
                out += "[" + r.text + "]";
            }
            return out;
        };
        conversation_round thought = made("", 1);
        thought.reasoning          = "r";
        conversation_round folding = made("S", 1);
        folding.folding            = true;
        law(texts(conversation_settled({ made("a"), made("S", 1), made("b") })) == "[a][S][b]" &&
                texts(conversation_settled({ made("a"), made("S", 1) })) == "[a][S]" &&
                texts(conversation_settled({ made("a"), folding })) == "[a]" &&
                texts(conversation_settled({ made("a"), thought, made("b") })) == "[a][b]" &&
                texts(conversation_settled({ made("a"), made("S", 1), made("") })) == "[a][S]",
            "a summary holds once it finished and wrote its text, alone or followed");
        const auto stopped_with = [](const std::string & output) {
            conversation_round r;
            conversation_call  c;
            c.sent   = true;
            c.result = output;
            r.calls.push_back(c);
            return conversation_settled({ r })[0].calls[0];
        };
        const std::string marker = STOPPED;
        law(stopped_with("").result == marker && stopped_with("1\n2\n").result == "1\n2\n" + marker &&
                stopped_with("1\n2").result == "1\n2\n" + marker && stopped_with("1\n").ok == false,
            "a call stopped once sent keeps the output it gave, then the line that says it stopped");
        // a turn in full swing: a round whole, a summary that streams, a
        // round whose calls ran, was sent and never went, and one still empty
        conversation live;
        live.id = "live";
        conversation_entry turn;
        turn.id   = "e";
        turn.role = ROLE_ASSISTANT;
        conversation_round calls;
        calls.calls.push_back({ "ran", "t", "{}", "out", true, {}, true });
        calls.calls.push_back({ "sent", "t", "{}", "half", std::nullopt, {}, true });
        calls.calls.push_back({ "never", "t", "{}", "", std::nullopt, {}, false });
        turn.rounds             = { made("a"), folding, calls, made("") };
        live.entries            = { turn };
        live.leaf               = "e";
        conversation still      = live;
        still.entries[0].rounds = conversation_settled(turn.rounds);
        const std::string filed = conversation_file({ &live }, {});
        const auto        reads = conversation_parse(filed)[0].entries[0].rounds;
        law(filed == conversation_file({ &still }, {}) && reads.size() == 2 && reads[1].calls.size() == 2 &&
                reads[1].calls[0].result == "out" && reads[1].calls[1].result == "half\n" + marker &&
                reads[1].calls[1].ok == false,
            "a file holds a turn that goes as it would settle now: " + filed);
        const std::string text =
            R"({"kiss":"conversations","conversations":[{"id":"c","title":"t","updated":1,"leaf":"b","entries":[)"
            R"({"id":"a","parent":null,"time":1,"role":"user","text":"one"},{"id":"b","parent":"a","time":2,)"
            R"("role":"assistant","rounds":[{"reasoning":"","text":"a1","calls":[]},{"reasoning":"","text":"S",)"
            R"("calls":[],"kept":0},{"reasoning":"","text":"a2","calls":[]}],"stats":{"tokens":1,"generation":1,)"
            R"("system":1,"context":150},"compaction":true}]}]})";
        const std::vector<conversation>   kept = conversation_parse(text);
        const std::string                 back = conversation_file({ &kept[0] }, {});
        const std::shared_ptr<yyjson_doc> a(yyjson_read(text.data(), text.size(), 0), yyjson_doc_free);
        const std::shared_ptr<yyjson_doc> b(yyjson_read(back.data(), back.size(), 0), yyjson_doc_free);
        law(b && yyjson_equals(yyjson_doc_get_root(a.get()), yyjson_doc_get_root(b.get())),
            "a summary and the tokens a turn held read back as written: " + back);
    }
    is(altered([](auto d) { set(d, "/conversations/0/entries/1/id", copy(d, "/conversations/0/entries/0/id")); }),
       at + ".entries[1].id: used twice");
    is(altered([](auto d) { set(d, "/conversations/0/entries/0/parent", copy(d, "/conversations/0/entries/2/id")); }),
       at + ".entries[0].parent: names no entry before it");
    is(altered([](auto d) { set(d, "/conversations/0/leaf", yyjson_mut_str(d, "gone")); }),
       at + ".leaf: names no entry");
    is(altered([](auto d) { set(d, "/conversations/0/leaf", copy(d, "/conversations/0/entries/0/id")); }),
       at + ".leaf: ends no branch");
    is(altered([](auto d) { set(d, "/conversations/0/leaf", yyjson_mut_null(d)); }), at + ".leaf: names no entry");

    const fs::path root = fs::temp_directory_path() / ("conversation_test." + std::to_string(std::random_device{}()));
    fs::create_directories(root);
    std::string named = DEMO;
    named.replace(named.find("\"id\": \"c\""), 9, "\"id\": \"one\"");
    write(root / "one.json", named);
    write(root / "two.json", DEMO);
    write(root / "bad.json", "{");
    write(root / "notes.txt", "x");
    store_open(root.u8string());
    const auto listed = [] {
        words_t ids;
        library_each([&](const conversation & c) { ids.push_back(c.id); });
        return ids;
    };
    law(listed() == words_t{ "one" }, "a file holds the conversation its name names, else stays out");

    library_follower f;
    const words_t    secrets = { "sk-secret-0001" };
    library_seal(secrets);
    const std::string first = library_follow(f, NOW);
    law(first.find("{\"set\":[],\"value\":{\"protocol\":2,\"now\":1000,\"conversations\":") == 0 &&
            first.find(",\"conversations\":[{\"id\":\"one\"") != std::string::npos,
        "a follower first gets every conversation, with the protocol and the moment of the server");
    law(library_follow(f, NOW).empty(), "a follower gets nothing while nothing changes");
    const std::string pinned = library_change(
        "one",
        [](conversation & c) {
            c.pinned = false;
            c.title  = "key sk-secret-0001";
            return std::string();
        },
        LIBRARY_UPDATE);
    const std::string changed = library_follow(f, NOW);
    law(pinned.empty() && changed ==
                              "{\"set\":[\"one\",\"title\"],\"value\":\"key <removed>\"}\n"
                              "{\"set\":[\"one\",\"pinned\"],\"value\":null}\n",
        "only the changed fields reach a follower, the title sealed and the pin gone");
    std::string kept;
    file_load(root / "one.json", SIZE_MAX, kept);
    const bool later = kept.find("key <removed>") == std::string::npos;
    store_keep();
    file_load(root / "one.json", SIZE_MAX, kept);
    law(later && kept.find("key <removed>") != std::string::npos && kept.find("sk-secret") == std::string::npos &&
            !fs::exists(root / "one.json.tmp") && conversation_parse(kept).size() == 1,
        "a change owes its file, written whole once the store keeps it, read back as one conversation, no secret in "
        "it");
    law(library_owed().empty(), "a file written is owed no more");
    law(library_change("one", [](conversation &) { return std::string("no"); }) == "no" &&
            library_follow(f, NOW).empty(),
        "a change refused changes nothing and tells nobody");
    {
        const auto snapshot = [&] {
            std::string out;
            library_read("one", [&](const conversation & c) { out = conversation_json(c, {}); });
            return out;
        };
        const std::string before  = snapshot();
        const std::string refused = library_change(
            "one",
            [&](conversation & c) {
                conversation_say(c, c.leaf, "new", "pending", NOW);
                c.title   = "new";
                c.pinned  = true;
                c.updated = NOW;
                return std::string("no");
            },
            LIBRARY_REPLY);
        law(refused == "no" && snapshot() == before && library_owed().empty() && library_follow(f, NOW).empty(),
            "a refused reply leaves no message, title, time, branch, file or event behind");
    }
    {
        // a turn grows an entry: a follower gets what it gained, never the
        // whole conversation again
        std::string live;
        library_change(
            "one",
            [&](conversation & c) {
                conversation_entry e;
                e.role = ROLE_ASSISTANT;
                live   = c.entries[conversation_append(c, c.leaf, e, "live", NOW)].id;
                return std::string();
            },
            LIBRARY_REPLY);
        const std::string appended = library_follow(f, NOW);
        law(appended.find("{\"add\":[\"one\",\"entries\"],") == 0 &&
                appended.find("{\"set\":[\"one\",\"leaf\"],\"value\":\"live\"}") != std::string::npos &&
                appended.find("\"title\"") == std::string::npos &&
                appended.find("{\"set\":[\"one\"],") == std::string::npos,
            "a reply brings the entries it appends and selects its branch");
        law(appended.find("\"time\":1000,") != std::string::npos ||
                appended.find("\"time\":1000}") != std::string::npos,
            "an entry enters at the moment its host gives, in whole milliseconds");
        const std::string at = "[\"one\",\"entries\",3,";
        law(library_grow("one", live, [](conversation_entry &) {}) && library_follow(f, NOW).empty(),
            "a follower knows the reply as soon as it enters");
        law(library_grow("one", live, [](conversation_entry & e) { e.rounds.emplace_back(); }) &&
                library_follow(f, NOW) ==
                    "{\"add\":" + at + "\"rounds\"],\"value\":{\"reasoning\":\"\",\"text\":\"\",\"calls\":[]}}\n",
            "a round that comes is pushed");
        library_grow("one", live, [](conversation_entry & e) {
            e.rounds[0].text += "Hel";
            e.rounds[0].calls.push_back({ "c1", "ba", "{\"c", "", std::nullopt, {}, false });
        });
        library_grow("one", live, [](conversation_entry & e) {
            e.rounds[0].text += "lo sk-secret-0001";
            e.rounds[0].calls[0].name += "sh";
        });
        law(library_follow(f, NOW) ==
                "{\"add\":" + at + "\"rounds\",0,\"text\"],\"text\":\"Hello <removed>\"}\n" + "{\"add\":" + at +
                    "\"rounds\",0,\"calls\"],\"value\":{\"id\":\"c1\",\"name\":\"bash\",\"args\":\"{\\\"c\"}}\n",
            "what a string gained comes as text, sealed, a call that comes is pushed whole");
        library_grow("one", live, [](conversation_entry & e) { e.rounds[0].calls[0].result = "par sk-secret-0001"; });
        law(library_follow(f, NOW) ==
                "{\"add\":" + at + "\"rounds\",0,\"calls\",0,\"result\"],\"text\":\"par <removed>\"}\n",
            "the output a running call gives comes as text, sealed");
        library_grow("one", live, [](conversation_entry & e) {
            e.rounds[0].calls[0].args += "\":1}";
            e.rounds[0].calls[0].result = "done";
            e.rounds[0].calls[0].ok     = true;
        });
        law(library_follow(f, NOW) ==
                "{\"set\":" + at + "\"rounds\",0,\"calls\",0],\"value\":{\"id\":\"c1\",\"name\":\"bash\",\"args\":" +
                    "\"{\\\"c\\\":1}\",\"result\":\"done\",\"ok\":true}}\n",
            "a call whose outcome came is set whole, its result in place of the output it gave");
        library_follower late;
        library_follow(late, NOW);
        library_grow("one", live, [](conversation_entry & e) { e.rounds[0].text += "!"; });
        law(library_follow(late, NOW) == "{\"add\":" + at + "\"rounds\",0,\"text\"],\"text\":\"!\"}\n",
            "a follower that came during a turn gets what grew since it came");
        library_grow("one", live, [](conversation_entry & e) { e.rounds[0].reasoning = "try sk-sec"; });
        library_follow(late, NOW);
        library_grow("one", live, [](conversation_entry & e) { e.rounds[0].reasoning += "ret-0001 here"; });
        law(library_follow(late, NOW) ==
                "{\"set\":" + at + "\"rounds\",0,\"reasoning\"],\"value\":\"try <removed> here\"}\n",
            "a secret split across events replaces just the field it spans");
        law(!library_grow("one", "gone", [](conversation_entry &) {}), "an entry gone grows no more");
        library_turn("one", "{\"round\":1,\"phase\":\"writing\"}");
        law(library_follow(late, NOW) == "{\"set\":[\"one\",\"turn\"],\"value\":{\"round\":1,\"phase\":\"writing\"}}\n",
            "a follower is told the pulse of a turn");
        library_turn("one", "");
        law(library_follow(late, NOW) == "{\"set\":[\"one\",\"turn\"],\"value\":null}\n", "and that it ended");
        store_keep();
        library_grow("one", live, [](conversation_entry & e) { e.rounds[0].text += "?"; });
        library_follow(late, NOW);
        const bool unowed = library_owed().empty();
        library_keep("one");
        const bool  told = !library_follow(late, NOW).empty();
        std::string grown;
        store_keep();
        law(library_unwritten("one").empty() && file_load(root / "one.json", SIZE_MAX, grown).empty() &&
                grown.find("Hello <removed>!?") != std::string::npos && unowed && !told,
            "what a turn grows owes no file, a conversation kept owes its file as it stands, what grew in it "
            "included, and tells no follower anything");
        // the file of a turn that goes gains a line a call, and always reads
        // as the conversation settles
        const fs::path file = root / "one.json";
        const auto     read = [&] {
            std::string text;
            file_load(file, SIZE_MAX, text);
            return text;
        };
        const auto stands = [&] {
            std::string whole;
            library_read("one", [&](const conversation & c) { whole = conversation_file({ &c }, secrets); });
            const std::vector<conversation> got = conversation_parse(read());
            return conversation_file({ &got[0] }, secrets) == whole;
        };
        bool gained = true;
        for (int round = 1; round <= 6; round++) {
            library_grow("one", live, [&](conversation_entry & e) {
                e.rounds.emplace_back();
                if (round != 3) {
                    e.rounds.back().text = "round " + std::to_string(round);
                    e.rounds.back().calls.push_back({ "a", "t", "{}", "", std::nullopt, {}, true });
                    e.rounds.back().calls.push_back({ "b", "t", "{}", "", std::nullopt, {}, false });
                }
            });
            for (size_t call = 0; call < 2; call++) {
                const std::string before = read();
                library_keep("one");
                store_keep();
                gained = gained && stands() && read().find(before) == 0 && read().size() > before.size();
                library_grow("one", live, [&](conversation_entry & e) {
                    for (size_t c = 0; c < e.rounds.back().calls.size(); c++) {
                        conversation_call & x = e.rounds.back().calls[c];
                        x.sent                = c <= call + 1;
                        if (c == call) {
                            x.result = "out sk-secret-0001";
                            x.ok     = true;
                        }
                    }
                });
            }
        }
        law(gained && read().find("sk-secret") == std::string::npos,
            "the file of a turn that goes gains a line, sealed, and reads as the conversation settles");
        const std::string lines = read();
        write(file, lines.substr(0, lines.size() - 9));
        const auto cut = conversation_parse(read());
        law(cut.size() == 1 && cut[0].entries.size() == conversation_parse(lines)[0].entries.size(),
            "a line a crash cut is left out, the conversation standing as before it");
        const std::string twice = lines + "{\"entry\":\"none\",\"at\":0,\"rounds\":[]}\n";
        std::string       told_wrong;
        try {
            conversation_parse(twice);
        } catch (const std::runtime_error & e) {
            told_wrong = e.what();
        }
        law(told_wrong.find(".entry: names no turn") != std::string::npos,
            "a line of no turn is refused: " + told_wrong);
        const words_t more = { "sk-secret-0001", "round 1" };
        library_seal(more);
        library_keep("one");
        store_keep();
        law(stands() == false && read().find("round 1") == std::string::npos && read().find('\n') == read().size() - 1,
            "a secret that comes has the file written whole, sealed of it");
        library_seal(secrets);
        fs::remove(file);
        library_keep("one");
        library_seal(more);
        store_keep();
        library_keep("one");
        store_keep();
        fs::remove(file);
        library_keep("one");
        store_keep();
        const bool refused = !library_unwritten("one").empty() && !fs::exists(file);
        library_keep("one");
        store_keep();
        law(refused && library_unwritten("one").empty() && fs::exists(file) && conversation_parse(read()).size() == 1,
            "a line that could not be written has the file written whole next");
        library_keep("one");
        library_seal(secrets);
        store_keep();
        library_follow(late, NOW);
        library_asking("one", "{\"kind\":\"call\",\"tool\":\"x\",\"args\":\"{}\"}");
        law(library_follow(late, NOW) ==
                "{\"set\":[\"one\",\"asking\"],\"value\":{\"kind\":\"call\",\"tool\":\"x\",\"args\":\"{}\"}}\n",
            "a follower is told what a turn asks the user");
        library_asking("one", "");
        law(library_follow(late, NOW) == "{\"set\":[\"one\",\"asking\"],\"value\":null}\n", "and that it asks no more");
        library_written("one", "disk \"full\"");
        const std::string unwritten = library_follow(late, NOW);
        library_written("one", "disk \"full\"");
        const bool       once = library_follow(late, NOW).empty();
        library_follower came;
        const bool       held =
            library_follow(came, NOW).find("{\"set\":[\"one\",\"unwritten\"],\"value\":\"disk \\\"full\\\"\"}\n") !=
            std::string::npos;
        library_written("one", "");
        law(unwritten == "{\"set\":[\"one\",\"unwritten\"],\"value\":\"disk \\\"full\\\"\"}\n" && once && held &&
                library_follow(late, NOW) == "{\"set\":[\"one\",\"unwritten\"],\"value\":null}\n",
            "a follower is told why the file of a conversation is not written, once, one that comes too, and that "
            "it is written again");
        library_follow(f, NOW);
    }
    library_remove({ "one" });
    const bool stands = fs::exists(root / "one.json");
    store_keep();
    law(listed().empty() && stands && !fs::exists(root / "one.json") && fs::exists(root / "two.json"),
        "an erased conversation goes at once, its file alone once the store keeps it");
    law(library_follow(f, NOW) == "{\"set\":[\"one\"],\"value\":null}\n",
        "a follower gets an erased conversation as null");
    {
        // another writer of the same files, as a second tab of a browser is
        conversation theirs;
        theirs.id    = "two";
        theirs.title = "theirs";
        conversation fresh;
        fresh.id = "fresh";
        library_taken({ theirs, fresh }, {}, {});
        const std::string told = library_follow(f, NOW);
        law(told.find("{\"set\":[\"two\"],\"value\":{") != std::string::npos &&
                told.find("\"title\":\"theirs\"") != std::string::npos &&
                told.find("{\"set\":[\"fresh\"],\"value\":{") != std::string::npos && library_owed().empty(),
            "a conversation stored elsewhere is taken as its file holds it, a follower told it whole, no file owed");
        fresh.title = "again";
        library_taken({ fresh }, {}, {});
        law(library_follow(f, NOW).find("{\"set\":[\"fresh\"],\"value\":{\"id\":\"fresh\",\"title\":\"again\"") !=
                std::string::npos,
            "one a follower holds already is told whole again");
        library_taken({}, { "fresh" }, {});
        law(library_follow(f, NOW) == "{\"set\":[\"fresh\"],\"value\":null}\n" && library_owed().empty(),
            "one erased elsewhere is let go, its erase owed to no one");
        // two writers of one conversation, each holding what the other does
        // not know: a message and its reply, the file stored
        const auto entry = [](const char * id, const char * parent, conversation_role role) {
            conversation_entry e;
            e.id   = id;
            e.role = role;
            if (*parent) {
                e.parent = parent;
            }
            return e;
        };
        const auto said = [](const char * text) {
            conversation_round r;
            r.text = text;
            return r;
        };
        const auto holds = [&] {
            std::string ids;
            library_each([&](const conversation & c) {
                for (const conversation_entry & e : c.entries) {
                    if (c.id == "both") {
                        ids += e.id + (e.rounds.empty() ? "" : "=" + e.rounds[0].text) + " ";
                    }
                }
                ids += c.id == "both" ? "leaf " + c.leaf.value_or("") : "";
            });
            return ids;
        };
        const auto owes = [&] {
            bool owed = false;
            for (const library_file & f : library_owed()) {
                owed = owed || f.id == "both";
                library_written(f.id, "");
            }
            return owed;
        };
        conversation both;
        both.id      = "both";
        both.entries = { entry("u1", "", ROLE_USER), entry("r1", "u1", ROLE_ASSISTANT) };
        both.leaf    = "r1";
        library_create(both);
        owes();
        // the turn here ended, its reply whole, its file owed and not stored
        // yet: the other writer stored the conversation with a message of
        // its own meanwhile, knowing nothing of that reply
        library_grow("both", "r1", [&](conversation_entry & e) { e.rounds = { said("mine") }; });
        library_keep("both");
        conversation other = both;
        other.entries.push_back(entry("u2", "r1", ROLE_USER));
        other.leaf                 = "u2";
        const library_took settled = library_taken({ other }, {}, {});
        const std::string  reply   = holds();
        law(reply == "u1 r1=mine u2 leaf u2" && settled.owed == words_t{ "both" } && settled.going.empty() && owes(),
            "a reply written here whose file is not stored yet stays as it was written, over what another writer "
            "stored of the conversation since, and is owed: " +
                reply);
        // a message and its reply entered here; the other writer stored one
        // of its own, knowing neither
        library_change("both", [&](conversation & c) {
            c.entries.push_back(entry("u3", "r1", ROLE_USER));
            c.entries.push_back(entry("r3", "u3", ROLE_ASSISTANT));
            c.leaf = "r3";
            return std::string();
        });
        conversation later;
        library_each([&](const conversation & c) {
            if (c.id == "both") {
                later = c;
            }
        });
        later.entries.resize(3);
        later.entries.push_back(entry("u4", "u2", ROLE_USER));
        later.leaf             = "u4";
        const library_took met = library_taken(
            {
                later
        },
            {}, { { "both", "r3" } });
        const std::string kept = holds();
        const bool        once = owes();
        conversation      same;
        library_each([&](const conversation & c) {
            if (c.id == "both") {
                same = c;
            }
        });
        const library_took again = library_taken(
            {
                same
        },
            {}, { { "both", "r3" } });
        law(kept == "u1 r1=mine u2 u4 u3 r3 leaf r3" && met.going == words_t{ "both" } && once && again.owed.empty() &&
                !owes(),
            "what entered here since the file both writers knew stays after what the other stored, the thread "
            "ending where it ended here, its turn going on, owed once: " +
                kept);
        // the other writer took away the reply a message here follows, and a
        // message both knew: neither comes back
        owes();
        library_change("both", [&](conversation & c) {
            c.entries.push_back(entry("u5", "r3", ROLE_USER));
            return std::string();
        });
        conversation cut = same;
        cut.entries.resize(4);
        cut.leaf                = "u4";
        const library_took gone = library_taken(
            {
                cut
        },
            {}, { { "both", "r3" } });
        const std::string left = holds();
        law(left == "u1 r1=mine u2 u4 leaf u4" && gone.going.empty(),
            "an entry the other writer took away stays away, with what followed it here, and the turn that wrote "
            "it goes on no more: " +
                left);
        library_taken({}, { "both" }, {});
        // a turn here wrote a reply, closed it for a message that waited and
        // writes the reply to that one, no file stored since it began; the
        // other writer stored the conversation with a message of its own,
        // holding the first reply as it began
        library_create(both);
        owes();
        library_grow("both", "r1", [&](conversation_entry & e) { e.rounds = { said("first") }; });
        library_change("both", [&](conversation & c) {
            c.entries.push_back(entry("u2", "r1", ROLE_USER));
            c.entries.push_back(entry("r2", "u2", ROLE_ASSISTANT));
            c.leaf = "r2";
            return std::string();
        });
        library_grow("both", "r2", [&](conversation_entry & e) { e.rounds = { said("second") }; });
        conversation beside = both;
        beside.entries.push_back(entry("u9", "r1", ROLE_USER));
        beside.leaf = "u9";
        library_taken(
            {
                beside
        },
            {}, { { "both", "r2" } });
        // and stores it once more before this writer stored anything
        beside.entries.push_back(entry("u10", "u9", ROLE_USER));
        beside.leaf = "u10";
        library_taken(
            {
                beside
        },
            {}, { { "both", "r2" } });
        const std::string steered = holds();
        law(steered == "u1 r1=first u9 u10 u2 r2=second leaf r2" && owes(),
            "every reply a turn wrote here stays as it was written through whatever another writer stores, the "
            "one it closed for a message that waited as the one it writes: " +
                steered);
        library_taken({}, { "both" }, {});
        // every writer knows what a file stored holds: what the other takes
        // away from it stays away
        conversation filed;
        filed.id      = "filed";
        filed.entries = { entry("u1", "", ROLE_USER), entry("r1", "u1", ROLE_ASSISTANT) };
        library_create(filed);
        for (const library_file & f : library_owed()) {
            library_written(f.id, "");
        }
        filed.entries.pop_back();
        library_taken({ filed }, {}, {});
        size_t stand = 0;
        library_each([&](const conversation & c) { stand += c.id == "filed" ? c.entries.size() : 0; });
        law(stand == 1, "an entry of a file stored here that the other writer took away stays away");
        library_taken({}, { "filed" }, {});
    }
    {
        // the wait of the server on the library, with no time given to it
        const uint64_t seen = changes_wait(0, 0);
        library_load({});
        const uint64_t now = changes_wait(seen, 0);
        law(now != seen && changes_wait(now, 0) == now,
            "a change that comes before a wait ends it, and that one alone");
        const auto  start = std::chrono::steady_clock::now();
        std::thread later([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            library_load({});
        });
        const bool  woken = changes_wait(now, 5000) != now;
        later.join();
        law(woken && std::chrono::steady_clock::now() - start < std::chrono::seconds(2),
            "a change that comes during a wait ends it at once");
    }
    {
        // a file the store cannot erase stays owed: the conversation would
        // come back at the next start
        conversation stuck;
        stuck.id = "stuck";
        library_create(stuck);
        store_keep();
        fs::remove(root / "stuck.json");
        fs::create_directories(root / "stuck.json" / "held");
        library_remove({ "stuck" });
        store_keep();
        const bool kept = fs::exists(root / "stuck.json");
        fs::remove_all(root / "stuck.json" / "held");
        store_keep();
        law(kept && !fs::exists(root / "stuck.json") && library_owed().empty(),
            "a file the store could not erase is owed, and tried again, until it erases it");
        library_follow(f, NOW);
    }

    {
        // random changes of every kind, read by followers at three paces;
        // at each check every follower holds what a new one gets, the log
        // printing errors alone meanwhile
        std::mt19937 rng(20261017);
        library_seal({});
        const char * const words[] = { "a", "bc ", "\"q\"", "\xc3\xa9t\xc3\xa9", "\\n", "{}" };
        const auto         word    = [&] {
            return std::string(words[rng() % 6]);
        };
        const auto fair = [&](double p) {
            return (rng() % 1000) < p * 1000;
        };
        library_follower                   followers[3];
        page_t                             pages[3];
        const double                       pace[3] = { 1.0, 0.3, 0.02 };
        std::vector<std::string>           ids;
        std::map<std::string, std::string> live;
        bool                               held   = true;
        size_t                             checks = 0;
        size_t                             pruned = 0;
        for (int step = 0; step < 6000; step++) {
            const std::string id = ids.empty() ? "" : ids[rng() % ids.size()];
            switch (ids.empty() ? 0 : rng() % 14) {
                case 0:
                    if (ids.size() < 6) {
                        conversation c;
                        c.id      = "r" + std::to_string(step);
                        c.updated = step;
                        library_create(c);
                        ids.push_back(c.id);
                    }
                    break;
                case 1:
                    library_change(
                        id,
                        [&](conversation & c) {
                            conversation_entry e;
                            e.text = word();
                            conversation_append(c, c.leaf, e, "e" + std::to_string(step), NOW);
                            c.updated = step;
                            return std::string();
                        },
                        LIBRARY_UPDATE);
                    break;
                case 2:
                    library_change(
                        id,
                        [&](conversation & c) {
                            c.pinned = !c.pinned;
                            c.title += word();
                            return std::string();
                        },
                        LIBRARY_UPDATE);
                    break;
                case 3:
                    library_change(
                        id,
                        [&](conversation & c) {
                            conversation_entry e;
                            e.role   = ROLE_ASSISTANT;
                            live[id] = c.entries[conversation_append(c, c.leaf, e, "e" + std::to_string(step), NOW)].id;
                            return std::string();
                        },
                        LIBRARY_REPLY);
                    break;
                case 4:
                case 5:
                case 6:
                    if (live.count(id)) {
                        library_grow(id, live[id], [&](conversation_entry & e) {
                            if (e.rounds.empty() || fair(0.1)) {
                                e.rounds.emplace_back();
                                return;
                            }
                            conversation_round & r = e.rounds.back();
                            switch (rng() % 5) {
                                case 0:
                                    r.reasoning += word();
                                    break;
                                case 4:
                                    // an item the protocol keeps, after those
                                    // of the round
                                    if (!r.opaque) {
                                        r.opaque = conversation_opaque{ "messages", "[]" };
                                    }
                                    r.opaque->items.insert(r.opaque->items.size() - 1,
                                                           (r.opaque->items == "[]" ? "" : ",") +
                                                               std::string("{\"type\":\"thinking\",\"n\":") +
                                                               std::to_string(step) + "}");
                                    break;
                                case 1:
                                    r.text += word();
                                    break;
                                case 2:
                                    r.calls.push_back(
                                        { "k" + std::to_string(step), word(), word(), "", std::nullopt, {}, false });
                                    break;
                                default:
                                    if (!r.calls.empty() && !r.calls.back().ok) {
                                        conversation_call & c = r.calls.back();
                                        if (fair(0.3)) {
                                            c.result = word();
                                            c.ok     = fair(0.5);
                                        } else {
                                            c.name += word();
                                            c.args += word();
                                        }
                                    }
                            }
                        });
                    }
                    break;
                case 7:
                    library_turn(id, fair(0.7) ? "{\"round\":" + std::to_string(step) + "}" : "");
                    break;
                case 8:
                    library_asking(id, fair(0.5) ? "{\"kind\":\"call\",\"tool\":\"t" + std::to_string(step) +
                                                       "\",\"args\":\"{}\"}" :
                                                   "");
                    break;
                case 9:
                    library_keep(id);
                    break;
                case 10:
                    if (ids.size() > 1) {
                        library_remove({ id });
                        ids.erase(std::find(ids.begin(), ids.end(), id));
                        live.erase(id);
                    }
                    break;
                case 13:
                    // a version beside an entry, the thread going to it
                    library_change(
                        id,
                        [&](conversation & c) {
                            conversation_entry e;
                            e.text = word();
                            conversation_append(
                                c, c.entries.empty() ? std::nullopt : c.entries[rng() % c.entries.size()].parent, e,
                                "e" + std::to_string(step), NOW);
                            return std::string();
                        },
                        LIBRARY_UPDATE);
                    break;
                case 12:
                    // the thread alone, or an entry gone with what follows
                    library_change(id, [&](conversation & c) {
                        const std::string tip  = live.count(id) ? live[id] : c.leaf.value_or("");
                        const size_t      had  = c.entries.size();
                        const auto        path = conversation_path(c, tip);
                        if (path.empty()) {
                            return std::string("none");
                        }
                        const std::string at = c.entries[rng() % had].id;
                        if (std::any_of(path.begin(), path.end(),
                                        [&](const conversation_entry * e) { return e->id == at; })) {
                            conversation_keep(c, tip);
                        } else {
                            conversation_prune(c, at);
                        }
                        pruned += c.entries.size() < had;
                        return std::string();
                    });
                    break;
                case 11:
                    if (live.count(id)) {
                        library_change(
                            id,
                            [&](conversation & c) {
                                for (conversation_entry & e : c.entries) {
                                    if (e.id == live[id]) {
                                        e.rounds = conversation_settled(e.rounds);
                                        e.error  = "stopped";
                                    }
                                }
                                return std::string();
                            },
                            LIBRARY_FINISH);
                        live.erase(id);
                    }
                    break;
            }
            for (int k = 0; k < 3; k++) {
                if (fair(pace[k])) {
                    take(pages[k], library_follow(followers[k], NOW));
                }
            }
            if (step % 20 == 19) {
                library_follower fresh;
                page_t           now;
                take(now, library_follow(fresh, NOW));
                for (int k = 0; k < 3; k++) {
                    take(pages[k], library_follow(followers[k], NOW));
                    held = held && !pages[k].lost && held_by(pages[k]) == held_by(now);
                }
                held = held && now.protocol == LIBRARY_PROTOCOL;
                // the tree stands whatever left it: its file reads back
                library_each(
                    [&](const conversation & c) { held = held && refusal(conversation_file({ &c }, {})).empty(); });
                checks++;
            }
        }
        law(held && checks == 300 && pruned > 50,
            "every follower, read at any pace through random changes of every kind, holds what a new one gets");
    }

    {
        // a directory no file is written in: a file stands where it was, once
        // the files the laws before owe are written, so this one alone fails
        store_keep();
        fs::remove_all(root);
        write(root, "x");
        conversation c;
        c.id = "lost";
        library_create(c);
        store_keep();
        const std::string why = library_unwritten("lost");
        const words_t     all = listed();
        law(!why.empty() && std::find(all.begin(), all.end(), "lost") != all.end() && library_owed().empty(),
            "a conversation whose file is not written stands in the library, which holds why");
    }

    fs::remove_all(root);
    return laws_told();
}
