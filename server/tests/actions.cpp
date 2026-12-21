// actions.cpp: the laws of the actions of the user of a page, run as the
// build ends with no thread and no endpoint named, so every turn ends at once
// on why, the law itself doing what a host would for the line that runs
// alone, and no law reaches a network: a message opens a conversation under
// the ids its seed gives, titled by its first characters, whole; a body that
// does not hold, a conversation or an entry unknown and a question that does
// not stand are refused each by its status, changing nothing; an edit enters
// beside the message it edits, the same text entering nothing; browse brings
// a version back; a retry answers again beside the answer; a line runs as the
// config tool runs it, is kept without the value of a secret it writes, and
// leaves with its conversation once dropped; a conversation takes one turn at
// a time; pin, stop and erase apply

#include "lib/actions.h"

#include "engine/engine.h"
#include "factory.h"
#include "laws.h"
#include "lib/conversation.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/tools.h"
#include "lib/turns.h"

#include <filesystem>
#include <optional>
#include <random>

namespace fs = std::filesystem;

// the moment every action of the test runs at
static const double NOW = 2000;

// a conversation as the library holds it, none once gone
static std::optional<conversation> held(const std::string & id) {
    std::optional<conversation> out;
    library_each([&](const conversation & c) {
        if (c.id == id) {
            out = c;
        }
    });
    return out;
}

// what a host does for the turn of a conversation: the line that runs alone
// runs as the config tool runs it, and the turn, done, is let go
static void settled(const std::string & id) {
    for (const std::shared_ptr<turn> & t : turns_all()) {
        if (t->id == id && t->state == TURN_RUNNING) {
            const json_doc doc = json_read(t->tool.args);
            turn_ran(*t, t->awaited, NOW, tools_config(yyjson_doc_get_root(doc.get()), {}, id, [] { return true; }));
        }
    }
    turns_leave(id);
}

int main() {
    laws_of("actions_test");
    const fs::path root = fs::temp_directory_path() / ("actions_test." + std::to_string(std::random_device{}()));
    fs::create_directories(root / "configs");
    laws_factory();
    engine_start((root / "configs").u8string(), "test");

    uint64_t   seed = 1;
    const auto run  = [&](const std::string & name, const std::string & body) {
        return actions_run(name, body, NOW, seed++);
    };
    const auto quoted = [](const std::string & id) {
        return "\"" + id + "\"";
    };

    uint64_t          first = seed;
    const std::string id    = conversation_next(first);
    const std::string said  = conversation_next(first);
    const action_done sent  = run("send", "{\"text\":\"" + std::string(58, 'a') + "\xc3\xa9\xc3\xa9 tail\"}");
    settled(sent.created);
    const auto opened = held(id);
    law(sent.status == 0 && sent.created == id && sent.id == id && opened && opened->entries.size() == 2 &&
            opened->entries[0].id == said && opened->entries[0].role == ROLE_USER && opened->entries[0].time == NOW &&
            opened->entries[1].role == ROLE_ASSISTANT &&
            opened->entries[1].parent == std::optional<std::string>(said) && opened->entries[1].error,
        "a message without id opens a conversation and enters it under the ids its seed gives, a turn answering "
        "it");
    law(opened && opened->title == std::string(58, 'a') + "\xc3\xa9\xc3\xa9",
        "a conversation takes its title of the first characters of its first message, whole");

    law(run("send", "[]").status == ACTION_MALFORMED && run("send", "{\"text\":\" \"}").status == ACTION_MALFORMED &&
            run("send", "{\"text\":\"x\",\"id\":\"none\"}").status == ACTION_UNKNOWN &&
            run("pin", "{\"pinned\":true}").status == ACTION_MALFORMED &&
            run("edit", "{\"id\":" + quoted(id) + "}").status == ACTION_MALFORMED &&
            run("fly", "{}").status == ACTION_UNKNOWN && held(id)->entries.size() == 2,
        "a body that does not hold, a conversation unknown and an action unknown are refused each by its status, "
        "changing nothing");

    const bool pinned = run("pin", "{\"id\":" + quoted(id) + ",\"pinned\":true}").status == 0 && held(id)->pinned;
    law(pinned && run("pin", "{\"id\":" + quoted(id) + ",\"pinned\":false}").status == 0 && !held(id)->pinned,
        "pin pins a conversation, and lets it go");

    const std::string named = "{\"id\":" + quoted(id) + ",\"entry\":" + quoted(said);
    const bool same = run("edit", named + ",\"text\":" + json_quote(opened->entries[0].text) + "}").status == 0 &&
                      held(id)->entries.size() == 2;
    const action_done edited = run("edit", named + ",\"text\":\"again\"}");
    settled(id);
    const auto forked = held(id);
    law(same && edited.status == 0 && forked->entries.size() == 4 && forked->entries[2].text == "again" &&
            !forked->entries[2].parent && forked->leaf == std::optional<std::string>(forked->entries[3].id) &&
            run("edit", "{\"id\":" + quoted(id) + ",\"entry\":" + quoted(forked->entries[1].id) + ",\"text\":\"x\"}")
                    .status == ACTION_MALFORMED &&
            run("edit", "{\"id\":" + quoted(id) + ",\"entry\":\"none\",\"text\":\"x\"}").status == ACTION_UNKNOWN,
        "an edit enters beside the message it edits, a turn answering it, the same text entering nothing, an "
        "answer and an entry unknown refused");

    law(run("browse", named + "}").status == 0 && held(id)->leaf == std::optional<std::string>(forked->entries[1].id),
        "browse brings back a version, the thread ending where that version last ended");

    const action_done again =
        run("retry", "{\"id\":" + quoted(id) + ",\"entry\":" + quoted(forked->entries[1].id) + "}");
    settled(id);
    const auto retried = held(id);
    law(again.status == 0 && retried->entries.size() == 5 && retried->entries[4].role == ROLE_ASSISTANT &&
            retried->entries[4].parent == std::optional<std::string>(said),
        "a retry answers again beside the answer it names");

    law(run("answer", "{\"id\":" + quoted(id) + ",\"question\":1,\"verdict\":\"once\"}").status == ACTION_CONFLICT &&
            run("answer", "{\"id\":" + quoted(id) + ",\"question\":1,\"verdict\":\"maybe\"}").status ==
                ACTION_MALFORMED &&
            run("answer", "{\"id\":" + quoted(id) + ",\"question\":1,\"response\":{\"action\":\"no\"}}").status ==
                ACTION_MALFORMED &&
            run("answer", "{\"id\":" + quoted(id) + "}").status == ACTION_MALFORMED,
        "an answer to a question that does not stand is a conflict, one that is no answer does not hold");

    const action_done typed = run("command", "{\"input\":\"show version\"}");
    turns_leave(typed.created);
    law(run("command", "{\"input\":\"show version\",\"id\":" + quoted(typed.created) + "}").status == ACTION_CONFLICT &&
            run("browse", "{\"id\":" + quoted(typed.created) + ",\"entry\":\"none\"}").status == ACTION_UNKNOWN,
        "a conversation whose turn is not done takes no other, however its host lets it go");
    settled(typed.created);
    const auto line = held(typed.created);
    law(typed.status == 0 && line && line->entries.size() == 1 && line->entries[0].role == ROLE_CLI &&
            line->entries[0].input == "show version" && line->entries[0].ok == true &&
            line->entries[0].output.find("KiSS") != std::string::npos,
        "a line runs as the config tool runs it, in a conversation it opens, its output entering after the thread");
    const action_done secret = run("command", "{\"input\":\"set endpoints key e sk-typed\"}");
    settled(secret.created);
    law(held(secret.created) && held(secret.created)->entries[0].input == "set endpoints key e <removed>",
        "a line is kept without the value of a secret it writes");
    law(run("retry", "{\"id\":" + quoted(typed.created) + ",\"entry\":" + quoted(line->entries[0].id) + "}").status ==
                ACTION_MALFORMED &&
            run("drop", named + "}").status == ACTION_MALFORMED &&
            run("drop", "{\"id\":" + quoted(typed.created) + ",\"entry\":" + quoted(line->entries[0].id) + "}")
                    .status == 0 &&
            !held(typed.created),
        "a line is not answered again, a message is not dropped, and a line dropped leaves with its conversation "
        "once it was alone in it");

    {
        // another writer of the same files, as a second tab of a browser is
        const std::string elsewhere = run("command", "{\"input\":\"show version\"}").created;
        conversation      theirs    = *held(elsewhere);
        theirs.title                = "theirs";
        actions_taken({ theirs }, {}, NOW);
        bool stopped = false;
        for (const std::shared_ptr<turn> & t : turns_all()) {
            stopped = stopped || (t->id == elsewhere && t->state == TURN_DONE);
        }
        turns_leave(elsewhere);
        const bool taken = held(elsewhere) && held(elsewhere)->title == "theirs";
        actions_taken({}, { elsewhere }, NOW);
        law(stopped && taken && !held(elsewhere),
            "a conversation stored elsewhere is taken as it was stored, the turn that ran in it here stopped, and "
            "one erased elsewhere goes");
    }

    law(run("stop", "{\"id\":" + quoted(id) + "}").status == 0 && run("stop", "{}").status == ACTION_MALFORMED,
        "stop applies whether a turn runs or not, and names its conversation");
    law(run("erase", "{\"ids\":[" + quoted(id) + ",\"none\"]}").status == ACTION_UNKNOWN && held(id) &&
            run("erase", "{\"ids\":[" + quoted(id) + "]}").status == 0 && !held(id),
        "erase takes every conversation it names or none");

    fs::remove_all(root);
    return laws_told();
}
