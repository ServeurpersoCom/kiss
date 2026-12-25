// compaction.cpp: the laws of the compaction of a history, run as the build
// ends: the model reads every step without a summary, the commands left out;
// from the last summary, its kept steps first, across the summary before it; a
// scheduled message behind its moment, the same bytes at every request; a
// summary folds the steps but the preserved ones, sending the very prefix the
// model last read, and none when no step lies past the preserved ones

#include "lib/compaction.h"

#include "lib/prompts-page.h"
#include "lib/protocol.h"
#include "tests/laws.h"
#include "yyjson.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

const protocol & protocol_chat();

static conversation_round made(const std::string & text, std::optional<int> kept = std::nullopt) {
    conversation_round r;
    r.text = text;
    r.kept = kept;
    return r;
}

static conversation_entry user(const std::string & text) {
    conversation_entry e;
    e.text = text;
    return e;
}

static conversation_entry assistant(std::vector<conversation_round> rounds) {
    conversation_entry e;
    e.role   = ROLE_ASSISTANT;
    e.rounds = std::move(rounds);
    return e;
}

// a history as a turn reads it, where it stands
static std::vector<const conversation_entry *> standing(const std::vector<conversation_entry> & history) {
    std::vector<const conversation_entry *> out;
    for (const conversation_entry & e : history) {
        out.push_back(&e);
    }
    return out;
}

// what the model reads of a history, a step by its text, the rounds of a
// message in brackets
static std::string read(const std::vector<conversation_message> & messages) {
    std::string out;
    for (const conversation_message & m : messages) {
        out += out.empty() ? "" : "|";
        if (m.role == ROLE_USER) {
            out += m.text;
        }
        if (m.role == ROLE_ASSISTANT) {
            std::string rounds;
            for (const conversation_round * r : m.rounds) {
                rounds += (rounds.empty() ? "" : ",") + r->text;
            }
            out += "[" + rounds + "]";
        }
    }
    return out;
}

static std::string framed(const std::string & summary) {
    std::string text = prompts_compaction("summary");
    text.replace(text.find("{summary}"), 9, summary);
    return text;
}

// the messages of the chat body of a history
static std::vector<std::string> sent(const std::vector<conversation_message> & messages) {
    api_request r;
    r.model                                = "m";
    r.system                               = "s";
    r.messages                             = messages;
    const std::string                 body = json_write(protocol_chat().body(r));
    const std::shared_ptr<yyjson_doc> doc(yyjson_read(body.data(), body.size(), 0), yyjson_doc_free);
    std::vector<std::string>          out;
    size_t                            i, n;
    yyjson_val *                      m;
    yyjson_arr_foreach(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "messages"), i, n, m) {
        const std::shared_ptr<char> text(yyjson_val_write(m, 0, nullptr), free);
        out.push_back(text.get());
    }
    return out;
}

int main() {
    laws_of("compaction_test");
    conversation_entry cli;
    cli.role                                      = ROLE_CLI;
    cli.input                                     = "show title";
    cli.output                                    = "title x";
    const std::vector<conversation_entry> history = { user("one"), assistant({ made("a1") }), cli, user("two"),
                                                      assistant({ made("b1"), made("b2"), made("b3") }) };
    law(read(compaction_compacted(standing(history))) == "one|[a1]|two|[b1,b2,b3]",
        "the model reads every step without a summary, the commands left out");

    std::vector<conversation_entry> h = { history[0], history[1], history[2], history[3],
                                          assistant({ made("b1"), made("b2"), made("S", 2), made("b3") }) };
    law(read(compaction_compacted(standing(h))) == framed("S") + "|[b1,b2,b3]",
        "the model reads from the last summary, its kept steps first, the summary itself never sent: " +
            read(compaction_compacted(standing(h))));

    const std::vector<conversation_entry> twice = { user("one"), assistant({ made("a1"), made("S1", 1), made("a2") }),
                                                    user("two"), assistant({ made("b1"), made("S2", 3), made("b2") }) };
    law(read(compaction_compacted(standing(twice))) == framed("S2") + "|[a2]|two|[b1,b2]",
        "the kept steps read across the summary before it, which it folds: " +
            read(compaction_compacted(standing(twice))));

    const std::vector<conversation_entry> dollars = { user("one"), assistant({ made("a"), made("x $& $$ $'", 0) }) };
    law(read(compaction_compacted(standing(dollars))) == framed("x $& $$ $'"),
        "a summary reads as written, whatever it holds: " + read(compaction_compacted(standing(dollars))));

    const auto fold = compaction_folding(standing(history), 2);
    law(fold && fold->kept == 2 && read(fold->messages) == "one|[a1]|two|[b1]|" + prompts_compaction("ask"),
        "a summary folds the steps the model reads but the preserved ones, then asks");

    h                 = { history[0], history[1], history[2], history[3],
                          assistant({ made("b1"), made("S", 1), made("b2"), made("b3") }) };
    const auto prefix = compaction_folding(standing(h), 1);
    bool       same   = false;
    if (prefix) {
        const std::vector<std::string> asked = sent(prefix->messages);
        const std::vector<std::string> last  = sent(compaction_compacted(standing(h)));
        same                                 = asked.size() > 1 && last.size() >= asked.size() - 1 &&
               std::equal(asked.begin(), asked.end() - 1, last.begin());
    }
    law(prefix && read(prefix->messages) == framed("S") + "|[b1,b2]|" + prompts_compaction("ask") && same,
        "a summary sends the very prefix the model last read, so its endpoint reuses what it cached");

    conversation_entry due = user("look {text}");
    due.scheduled          = "2026-12-23T22:30Z";
    std::vector<conversation_entry> goes{ user("one"), assistant({ made("a1") }), due };
    const std::vector<std::string>  first = sent(compaction_compacted(standing(goes)));
    law(read(compaction_compacted(standing(goes))) ==
            "one|[a1]|Scheduled message of 2026-12-23T22:30Z, the user is away:\n\nlook {text}",
        "a scheduled message reads behind the moment it was set for: " + read(compaction_compacted(standing(goes))));
    conversation_entry other = user("look {id}");
    other.from               = "12345678-9";
    law(read(compaction_compacted(standing({ other }))) ==
            "Message from conversation 12345678. To answer it, run send 12345678 <message> with your config "
            "tool.\n\nlook {id}",
        "a message of another conversation reads behind the conversation to answer: " +
            read(compaction_compacted(standing({ other }))));
    goes.push_back(assistant({ made("b1") }));
    goes.push_back(user("I am back"));
    const std::vector<std::string> later = sent(compaction_compacted(standing(goes)));
    law(later.size() == first.size() + 2 && std::equal(first.begin(), first.end(), later.begin()),
        "it reads the same at every request, the user back or not, so its endpoint reuses what it cached");

    const std::vector<conversation_entry> done = { assistant({ made("a1"), made("S", 1) }) };
    law(compaction_folding(standing(history), 5) && !compaction_folding(standing(history), 6) &&
            compaction_folding(standing(done), 0) && !compaction_folding(standing(done), 1),
        "a summary folds nothing when no step lies past the preserved ones");

    return laws_told();
}
