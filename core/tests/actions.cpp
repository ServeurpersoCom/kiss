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
// a time, a message sent while it goes waiting for it, edited and dropped
// as it waits; pin, stop and erase apply

#include "lib/actions.h"

#include "engine/complete.h"
#include "engine/engine.h"
#include "engine/moment.h"
#include "engine/run.h"
#include "lib/clock.h"
#include "lib/conversation.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/prompts-page.h"
#include "lib/quit.h"
#include "lib/tools.h"
#include "lib/turns.h"
#include "tests/factory.h"
#include "tests/laws.h"

#include <cmath>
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
static void settled(const std::string & id, double now = NOW) {
    for (const std::shared_ptr<turn> & t : turns_all()) {
        if (t->id == id && t->state == TURN_RUNNING) {
            const json_doc doc = json_read(t->tool.args);
            turn_ran(*t, t->awaited, now, tools_config(yyjson_doc_get_root(doc.get()), {}, id, [] { return true; }));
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
    law(sent.status == 0 && sent.created == id && opened && opened->entries.size() == 2 &&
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

    library_follower watching;
    const auto       events = [&] {
        return library_follow(watching, NOW);
    };
    events();
    const bool pinned = run("pin", "{\"id\":" + quoted(id) + ",\"pinned\":true}").status == 0 && held(id)->pinned;
    law(events() == "{\"set\":[" + quoted(id) + ",\"pinned\"],\"value\":true}\n" &&
            run("pin", "{\"id\":" + quoted(id) + ",\"pinned\":true}").status == 0 && events().empty(),
        "a pin sends just the pin, and repeating it sends nothing");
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

    events();
    law(run("browse", named + "}").status == 0 && held(id)->leaf == std::optional<std::string>(forked->entries[1].id),
        "browse brings back a version, the thread ending where that version last ended");
    law(events() == "{\"set\":[" + quoted(id) + ",\"leaf\"],\"value\":" + quoted(forked->entries[1].id) + "}\n" &&
            run("browse", named + "}").status == 0 && events().empty(),
        "browsing changes the leaf alone, and staying on that branch sends nothing");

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

    events();
    const action_done title = run("command", "{\"id\":" + quoted(id) + ",\"input\":\"set conversation title Demo\"}");
    settled(id);
    const std::string written = events();
    law(title.status == 0 && written.find("{\"add\":[" + quoted(id) + ",\"entries\"],") != std::string::npos &&
            written.find(",\"title\"],\"value\":\"Demo\"}") != std::string::npos &&
            written.find(",\"leaf\"],\"value\":") != std::string::npos &&
            written.find("\"updated\"") == std::string::npos &&
            written.find("{\"set\":[" + quoted(id) + "],") == std::string::npos,
        "a command appends its line and sends the new leaf and title without the rest of the tree");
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
        const action_done lined = run("command", "{\"input\":\"show version\"}");
        const std::string target =
            "{\"id\":" + quoted(lined.created) + ",\"turn\":" + quoted(turns_all().front()->first);
        uint64_t          next  = seed;
        const std::string entry = conversation_next(next);
        const action_done waits = run("send", target + ",\"text\":\"then this\"}");
        const bool        alone = held(lined.created)->entries.empty();
        // another writer of the same files stores the conversation meanwhile
        library_follower  page;
        library_follow(page, NOW);
        conversation theirs = *held(lined.created);
        theirs.pinned       = true;
        actions_taken({ theirs }, {}, NOW);
        const bool still =
            library_follow(page, NOW).find("\"waiting\"],\"value\":[{\"id\":\"" + entry) != std::string::npos;
        // the user gives it other words, and sends one more that they take
        // back
        const std::string of       = target + ",\"entry\":";
        const int         reworded = run("edit", of + quoted(entry) + ",\"text\":\"then that\"}").status;
        const int         blank    = run("edit", of + quoted(entry) + ",\"text\":\" \"}").status;
        uint64_t          more     = seed;
        const std::string extra    = conversation_next(more);
        run("send", "{\"text\":\"and gone\",\"id\":" + quoted(lined.created) + "}");
        const int back  = run("drop", of + quoted(extra) + "}").status;
        const int twice = run("drop", of + quoted(extra) + "}").status;
        settled(lined.created);
        const auto after = held(lined.created);
        law(waits.status == 0 && waits.created.empty() && alone && still && after->pinned &&
                after->entries.size() == 3 && after->entries[0].role == ROLE_CLI && after->entries[1].id == entry &&
                after->entries[2].role == ROLE_ASSISTANT && after->title == "then that",
            "a message sent while a turn goes waits for it under the id its seed gives, on through what another "
            "writer stored, and enters once the turn lets it in, a conversation with no title taking its own of "
            "it");
        law(reworded == 0 && blank == ACTION_MALFORMED && back == 0 && twice == ACTION_CONFLICT &&
                after->entries[1].text == "then that" && after->entries[1].parent == after->entries[0].id,
            "a message that waits takes other words by edit and leaves by drop: it enters as it said last, one "
            "taken back never does, and neither reaches one that waits no more");
        const auto stale = [&] {
            return run("edit", of + quoted(entry) + ",\"text\":\"too late\"}").status == ACTION_CONFLICT &&
                   run("send", target + ",\"text\":\"late\"}").status == ACTION_CONFLICT &&
                   run("stop", target + "}").status == ACTION_CONFLICT;
        };
        law(stale() && !turns_busy(lined.created) && held(lined.created)->entries.size() == 3,
            "a stale steering message or edit starts no turn after the one it named");
        run("command", "{\"id\":" + quoted(lined.created) + ",\"input\":\"show version\"}");
        const auto current = turns_all().front();
        law(stale() && current->state == TURN_RUNNING && current->waiting.empty(),
            "a late stop, edit and send leave the next turn alone");
        settled(lined.created);
    }

    {
        // another writer of the same files, as a second tab of a browser is:
        // a line that runs alone wrote nothing yet, and goes on
        const std::string lined  = run("command", "{\"input\":\"show version\"}").created;
        conversation      theirs = *held(lined);
        theirs.title             = "theirs";
        const words_t on         = actions_taken({ theirs }, {}, NOW).going;
        settled(lined);
        const auto after = held(lined);
        law(on == words_t{ lined } && after && after->title == "theirs" && after->entries.size() == 1 &&
                after->entries[0].ok == true,
            "a conversation stored elsewhere is taken as it was stored, the line that runs in it here going on");
        // a turn goes on while the reply it writes stands in what was stored:
        // one that awaits its model, which an endpoint named gives it
        engine_run("set endpoints url e http://e/v1\nset model e/m", ENGINE_ADMIN);
        run("retry", "{\"id\":" + quoted(id) + ",\"entry\":" + quoted(forked->entries[1].id) + "}");
        const auto running = [&] {
            for (const std::shared_ptr<turn> & t : turns_all()) {
                if (t->id == id) {
                    return t;
                }
            }
            return std::shared_ptr<turn>();
        };
        const std::string reply = running()->entry;
        library_grow(id, reply, [](conversation_entry & e) {
            e.rounds.emplace_back();
            e.rounds.back().text = "grown here";
        });
        library_asking(id, "{\"kind\":\"call\"}");
        events();
        law(run("pin", "{\"id\":" + quoted(id) + ",\"pinned\":true}").status == 0 &&
                run("browse", named + "}").status == ACTION_CONFLICT &&
                events() == "{\"set\":[" + quoted(id) + ",\"pinned\"],\"value\":true}\n",
            "a pin during a reply leaves its question and branch in place, browsing still refused");
        conversation titled = *held(id);
        titled.title        = "titled";
        for (conversation_entry & e : titled.entries) {
            if (e.id == reply) {
                e.rounds.clear();
            }
        }
        const words_t     kept  = actions_taken({ titled }, {}, NOW).going;
        const auto        grown = held(id);
        library_follower  came;
        const std::string told  = library_follow(came, NOW);
        const bool        still = told.find("\"asking\"],\"value\":{\"kind\":\"call\"}") != std::string::npos &&
                           told.find(quoted(id) + ",\"turn\"],\"value\":{") != std::string::npos;
        const bool goes = kept == words_t{ id } && running()->state != TURN_DONE && grown->title == "titled" &&
                          grown->entries.back().id == reply && grown->entries.back().rounds.size() == 1 &&
                          grown->entries.back().rounds[0].text == "grown here";
        // what the turn wrote is owed once, and no more once the other
        // writer stores it back as it is: two tabs would store it forever
        const auto owes = [&] {
            bool owed = false;
            for (const library_file & f : library_owed()) {
                owed = owed || f.id == id;
                library_written(f.id, "");
            }
            return owed;
        };
        const bool once = owes();
        // a call the turn has not sent yet is in no file: it is nothing the
        // other writer misses
        library_grow(id, reply, [](conversation_entry & e) {
            e.rounds.back().calls.emplace_back();
            e.rounds.back().calls.back().name = "config";
        });
        const conversation stored = *held(id);
        actions_taken(conversation_parse(conversation_file({ &stored })), {}, NOW);
        law(once && !owes() && running()->state != TURN_DONE,
            "a conversation taken under a turn owes its file for what the turn wrote that was not stored, and "
            "nothing when all of it was");
        conversation without = *held(id);
        without.entries.pop_back();
        const words_t none = actions_taken({ without }, {}, NOW).going;
        law(goes && still && none.empty() && running()->state == TURN_DONE,
            "the turn of a conversation stored elsewhere goes on, its reply as it grew here, its pulse and its "
            "question told as before, while that reply stands in what was stored, and stops once it is gone");
        turns_leave(id);
        actions_taken({}, { lined }, NOW);
        law(!held(lined), "a conversation erased elsewhere goes");
    }

    // the message of an automation, edited, is still of that automation
    {
        engine_run("set automation 1 auto", ENGINE_ADMIN);
        const std::string in = run("send", "{\"text\":\"one\"}").created;
        turns_stop(in, NOW);
        turns_leave(in);
        std::string wrote;
        library_change(in, [&](conversation & c) {
            wrote = c.entries[conversation_say(c, c.leaf, "auto", "auto", NOW, {}, { 1 })].id;
            return std::string();
        });
        run("edit", "{\"id\":" + quoted(in) + ",\"entry\":" + quoted(wrote) + ",\"text\":\"mended\"}");
        const auto c    = held(in);
        const auto path = conversation_path(*c, *c->leaf);
        law(path[path.size() - 2]->text == "mended" && path[path.size() - 2]->automation == 1,
            "an automation edited is not written again after itself");
        turns_stop(in, NOW);
        turns_leave(in);
        run("erase", "{\"ids\":[" + quoted(in) + "]}");
        engine_run("no automation 1", ENGINE_ADMIN);
    }

    // what a batch sends to other conversations
    {
        engine_sending([&](const engine_message & m) { return actions_sent(m, NOW, seed++); });
        const auto over = [](const std::string & in) {
            turns_stop(in, NOW);
            turns_leave(in);
        };
        const std::string here = run("send", "{\"text\":\"one\"}").created;
        over(here);
        library_change(here, [](conversation & c) {
            c.model = "e/m";
            return std::string();
        });
        const auto model = [](const std::string & line, const std::string & in) {
            return engine_run(line, ENGINE_LLM, {}, in).text;
        };
        // the conversation a line tells it opened
        const auto opened_by = [&](const std::string & told) {
            std::string out;
            library_each([&](const conversation & c) {
                out = told.find("! message sent to the new conversation " + conversation_shown(c.id)) == 0 ? c.id : out;
            });
            over(out);
            return out;
        };
        const std::string there = opened_by(model("send new \"look\\nhere\"", here));
        const auto        first = held(there);
        law(first && first->model.empty() && first->entries.size() == 2 && first->entries[0].text == "look\nhere",
            "a model opens a conversation that keeps no model of its own, its message entering as one of the user");
        model("send " + conversation_shown(there) + " more", here);
        over(there);
        const std::string back = model("send " + here + " found it", there);
        over(here);
        const auto answered = held(here);
        law(back.find("! message sent to conversation " + conversation_shown(here)) == 0 &&
                answered->entries[2].text == "found it",
            "any conversation writes to any other the same way: " + back);
        engine_run("send " + there + " mine", ENGINE_ADMIN, {}, here);
        over(there);
        engine_run("send " + there + " plain", ENGINE_ADMIN);
        over(there);
        law(held(there)->entries[4].text == "mine" && held(there)->entries[6].text == "plain",
            "the user sends as a model does, from a conversation or out of any");
        model("send " + there + " long", here);
        const std::string stopped = model("stop " + conversation_shown(there), here);
        const std::string idle    = model("stop " + there, here);
        const std::string early   = model("send " + there + " next", here);
        const action_done typed   = run("send", "{\"id\":" + quoted(there) + ",\"text\":\"mine\"}");
        over(there);
        law(stopped.find("! stopped conversation " + conversation_shown(there)) == 0 &&
                idle.find("! nothing runs in conversation " + conversation_shown(there)) == 0 &&
                held(there)->entries.back().role == ROLE_ASSISTANT &&
                early == "% this conversation is still ending its turn -> send again" &&
                typed.status == ACTION_CONFLICT && typed.why == AGENT_ENDING &&
                model("stop " + here, here) == "% a conversation does not stop itself" &&
                model("stop none", here).find("% unknown conversation") == 0 &&
                model("stop " + there, "") == "% no conversation here",
            "a conversation stops the turn of another, which keeps what it wrote: " + stopped + " " + idle);
        law(model("send new x", "") == "% no conversation here" &&
                model("send " + here + " x", here) == "% a conversation sends nothing to itself" &&
                model("send new on none/m x", here).find("names no endpoint") != std::string::npos &&
                model("send new on e/ x", here) == "% \"e/\" names no model -> show models" &&
                model("send new on \"\" x", here) == "% an empty model names nothing -> send new <message>",
            "a model out of a conversation sends nothing, nor one to itself, nor on a model of no endpoint");

        // the reply that copies its conversation goes on: one call ran, one
        // copies it, one is still to go
        library_change(
            here,
            [&](conversation & c) {
                conversation_entry e;
                e.role = ROLE_ASSISTANT;
                conversation_say(c, c.leaf, "split", "u", NOW);
                conversation_append(c, c.leaf, e, "live", NOW);
                return std::string();
            },
            LIBRARY_REPLY);
        library_grow(here, "live", [](conversation_entry & e) {
            conversation_round r;
            r.calls.resize(3);
            r.calls[0].result = "ran";
            r.calls[0].ok     = true;
            r.calls[0].sent   = true;
            r.calls[1].sent   = true;
            e.rounds.push_back(r);
        });
        const size_t      thread = conversation_path(*held(here), "live").size();
        const std::string copy   = opened_by(model("send copy go left", here));
        const auto        c      = held(copy);
        const auto        path   = conversation_path(*c, *c->leaf);
        const auto &      calls  = path[thread - 1]->rounds.at(0).calls;
        law(path.size() == thread + 2 && c->title == "go left" && c->model == "e/m" &&
                path[thread]->text == "go left" && path[0]->id != held(here)->entries[0].id && calls.size() == 2 &&
                calls[0].result == "ran" && calls[1].ok == true && calls[1].result == prompts_copy(),
            "a copy holds the thread up to the call that made it, which answers so, then the message, on the model "
            "of the conversation it copies");

        library_follower page;
        library_follow(page, NOW);
        run("command", "{\"id\":" + quoted(there) + ",\"input\":\"show version\"}");
        model("send " + there + " wait", here);
        const std::string events = library_follow(page, NOW);
        law(events.find("\"text\":\"wait\"}") != std::string::npos,
            "a message for a conversation whose turn goes waits for it, as one of its user does");
        for (const std::string & gone : { here, there, copy }) {
            over(gone);
        }
        run("erase", "{\"ids\":[" + quoted(here) + "," + quoted(there) + "," + quoted(copy) + "]}");
        engine_sending({});
    }

    // a message leaves with all that follows it, as the page has it
    {
        const std::string in    = run("send", "{\"text\":\"first\"}").created;
        const auto        ended = [&] {
            turns_stop(in, NOW);
            turns_leave(in);
        };
        ended();
        const std::string old   = held(in)->entries[0].id;
        const auto        prune = [&](const std::string & entry) {
            return run("prune", "{\"id\":" + quoted(in) + ",\"entry\":" + quoted(entry) + "}").status;
        };
        run("edit", "{\"id\":" + quoted(in) + ",\"entry\":" + quoted(old) + ",\"text\":\"second\"}");
        const int busy = prune(old);
        ended();
        const int  none = prune("none");
        const int  gone = prune(old);
        const auto left = held(in);
        law(busy == ACTION_CONFLICT && none == ACTION_UNKNOWN && gone == 0 && left->entries.size() == 2 &&
                left->entries[0].text == "second" && left->title == "second",
            "prune takes a version away with its answer, never while a turn runs");
        const int  answer = prune(left->entries[1].id);
        const auto asked  = held(in);
        law(answer == ACTION_MALFORMED && asked->entries.size() == 2,
            "an answer never leaves alone, its message would stand before another of the user");
        law(prune(asked->entries[0].id) == 0 && !held(in), "a conversation leaves with its first message");
    }

    // the model of a conversation: model until one of its own stands over
    // it, a new conversation keeping none
    {
        engine_run("set endpoints url f http://f/v1", ENGINE_ADMIN);
        double     at  = NOW;
        const auto say = [&](const std::string & in) {
            const std::string body = "{\"text\":\"hello\"" + (in.empty() ? "" : ",\"id\":" + quoted(in)) + "}";
            const std::string to   = actions_run("send", body, ++at, seed++).created;
            turns_stop(to, at);
            turns_leave(to);
            return to;
        };
        const auto line = [&](const std::string & in, const std::string & input) {
            actions_run("command", "{\"id\":" + quoted(in) + ",\"input\":\"" + input + "\"}", ++at, seed++);
            settled(in, at);
            return held(in)->entries.back().output;
        };
        const std::string a = say("");
        const std::string b = say("");
        events();
        const std::string took  = line(b, "set conversation model f/big");
        const std::string moved = events();
        const std::string c     = say("");
        const bool        alone = held(a)->model.empty() && held(b)->model == "f/big" && held(c)->model.empty();
        line(c, "set conversation model f/big");
        events();
        const std::string gave = line(c, "no conversation model");
        const std::string back = events();
        law(took == "+ set conversation model f/big" && gave == "- set conversation model f/big" && alone &&
                held(c)->model.empty() && held(b)->model == "f/big",
            "a conversation keeps the model set in it until no takes it back, one that opens keeping none: " + took);
        law(moved.find("{\"set\":[" + quoted(b) + ",\"model\"],\"value\":\"f/big\"}\n") != std::string::npos &&
                back.find("{\"set\":[" + quoted(c) + ",\"model\"],\"value\":null}\n") != std::string::npos,
            "a page following is told the model alone, then that none stands");
        const conversation kept = *held(b);
        law(line(a, "set conversation model nowhere/x") ==
                    "% conversation: conversation model nowhere/x names no endpoint -> set conversation model "
                    "<endpoint[/model]>" &&
                held(a)->model.empty(),
            "a conversation takes no model that names no endpoint");
        law(line(a, "set conversation model \\\"\\\"") ==
                "% conversation model: an empty model names nothing -> no conversation model",
            "an empty model is no way to keep none: " + held(a)->entries.back().output);
        law(engine_run("set conversation model f/big", ENGINE_ADMIN).text == "% no conversation here" &&
                engine_run("write conversation model", ENGINE_ADMIN).ok == false &&
                line(b, "show running-config all").find("\nset conversation ") == std::string::npos,
            "no configuration holds what a conversation keeps");
        const words_t writes = engine_suggest("write ", b);
        law(std::find(writes.begin(), writes.end(), "conversation") == writes.end() &&
                std::find(writes.begin(), writes.end(), "model") != writes.end(),
            "a write offers the modules a configuration holds alone");
        law(line(b, "set model e/n")
                        .find("! this conversation keeps conversation model f/big -> no conversation "
                              "model") != std::string::npos &&
                line(a, "set model e/m").find("keeps") == std::string::npos,
            "a default that moves under the model a conversation keeps says so there alone");
        engine_run("no endpoints f", ENGINE_ADMIN);
        law(line(b, "set conversation title Other").find("+ set conversation title Other") != std::string::npos,
            "a conversation whose endpoint is gone still takes a line");
    }

    // the moments a line writes, and the messages a conversation schedules
    {
        const double      now    = clock_now();
        const double      minute = 60000;
        const std::string here   = moment_of(now);
        const auto        reads  = [&](const std::string & word) {
            try {
                return moment_read(word, now);
            } catch (const std::runtime_error & e) {
                return std::string("% ") + e.what();
            }
        };
        const auto rounded = [&](double minutes) {
            return moment_of(std::round((now + minutes * minute) / minute) * minute);
        };
        const std::string later = moment_of(now + 120 * minute);
        law(reads("+1m") == rounded(1) && reads("+2h") == rounded(120) && reads("+1h30m") == rounded(90) &&
                reads("+1d") == rounded(1440) && reads("+1m") > here,
            "a delay counts from now, to the nearest minute: " + reads("+1h30m"));
        const double sharp = std::floor(now / minute) * minute;
        law(moment_read("+30m", sharp + 5000) == moment_of(sharp + 30 * minute) &&
                moment_read("+1m", sharp + 29000) > moment_of(sharp + 29000) &&
                moment_read("+1m", sharp + 59000) > moment_of(sharp + 59000),
            "a message that schedules the next one as it enters drifts by nothing, and none is due at once");
        law(moment_of(0) == "1970-01-01T00:00Z" && moment_of(1798189079999.0) == "2026-12-25T08:57Z",
            "a moment is a minute of UTC, whatever the time of the machine: " + here);
        std::string taken;
        for (const char * word : { "+0m", "+m", "+5", "+5s", "+", "09:00", "soon", "2099-01-01T10:00", "+400d" }) {
            taken += reads(word)[0] == '%' ? "" : std::string(word) + " ";
        }
        law(taken.empty() && reads(later) == "% \"" + later + "\" is no delay -> " + DELAY_FORMS,
            "a word that is no delay, a time and a date among them, sets no moment: " + taken);

        double     at  = now;
        const auto end = [&](const std::string & in) {
            turns_stop(in, at);
            turns_leave(in);
        };
        const auto open = [&] {
            const std::string to = actions_run("send", "{\"text\":\"hello\"}", ++at, seed++).created;
            end(to);
            return to;
        };
        const auto line = [&](const std::string & in, const std::string & input) {
            actions_run("command", "{\"id\":" + quoted(in) + ",\"input\":\"" + input + "\"}", ++at, seed++);
            settled(in, at);
            return held(in)->entries.back().output;
        };
        const std::string a = open();
        events();
        const std::string set  = line(a, "set conversation at +30m Look at the encode");
        const std::string due  = held(a)->scheduled.empty() ? "" : held(a)->scheduled.begin()->first;
        const std::string told = events();
        law(set == "+ set conversation at " + due + " \"Look at the encode\"" && due >= rounded(30) &&
                told.find("{\"set\":[" + quoted(a) + ",\"scheduled\"],\"value\":[{\"at\":\"" + due +
                          "\",\"text\":\"Look at the encode\"}]}\n") != std::string::npos &&
                line(a, "show conversation at") == "set conversation at " + due + " \"Look at the encode\"" &&
                line(a, "show conversations").find(" next " + due) != std::string::npos,
            "a schedule is told by the moment its message enters at: " + set);
        const conversation kept   = *held(a);
        const size_t       before = held(a)->entries.size();
        actions_due(now + 20 * minute, seed++);
        const bool early = held(a)->entries.size() == before;
        actions_due(now + 32 * minute, seed++);
        const auto entered = held(a);
        const auto message = entered->entries.end() - 2;
        law(early && entered->entries.size() == before + 2 && entered->scheduled.empty() &&
                message->role == ROLE_USER && message->text == "Look at the encode" && message->scheduled == due &&
                entered->entries.back().role == ROLE_ASSISTANT,
            "a message enters once its moment comes, the model answering it, and leaves the schedule");
        end(a);
        actions_due(now + 40 * minute, seed++);
        law(held(a)->entries.size() == before + 2, "a message enters once");

        // two conversations, one whose turn goes: it takes its message after
        const std::string o = open();
        const std::string b = open();
        line(b, "set conversation at +1m one\\nset conversation at +2m two");
        const size_t two = held(b)->scheduled.size();
        actions_due(now + 10 * minute, seed++);
        const bool goes = turns_busy(b);
        actions_due(now + 10 * minute, seed++);
        const size_t waits = held(b)->scheduled.size();
        line(o, "set conversation at +1m other");
        actions_due(now + 10 * minute, seed++);
        law(held(o)->scheduled.empty() && held(b)->scheduled.size() == 1,
            "a conversation whose turn goes holds back no message of another");
        end(o);
        end(b);
        actions_due(now + 10 * minute, seed++);
        law(two == 2 && goes && waits == 1 && turns_busy(b) && held(b)->scheduled.empty(),
            "a message due while a turn goes in its conversation enters once that turn ends");
        end(b);

        const std::string c = open();
        line(c, "set conversation at +1h morning\\nset conversation at +3d late");
        const std::string first = held(c)->scheduled.begin()->first;
        const std::string gone  = line(c, "no conversation at " + first);
        law(gone == "- set conversation at " + first + " morning" && held(c)->scheduled.size() == 1 &&
                line(c, "no conversation at 1999").find("% unknown moment") == 0 &&
                line(c, "no conversation at \\\"\\\"").find("% \"\" is not a ") == 0,
            "its moment takes back the message set at it: " + gone);
        const std::string late = held(c)->scheduled.begin()->first;
        law(engine_complete("set conversation at ", {}, c) == words_t{ hint(DELAY_FORMS) } &&
                engine_complete("no conversation at ", {}, c) == words_t{ late } &&
                engine_complete("show conversation at ", {}, c) == words_t{ late },
            "a moment completes with a delay to set one, with those its conversation holds to show or take one back");

        // the server was off while the moment went by
        const std::string d = open();
        engine_run("set endpoints url f http://f/v1", ENGINE_ADMIN);
        line(d, "set conversation model f/big");
        const std::string e = open();
        line(c, "no conversation model");
        line(d, "set conversation at +5m gone");
        line(c, "show conversation");
        at += 60 * minute;
        actions_missed(at, seed++);
        const auto missed = held(d);
        law(missed->scheduled.empty() && held(c)->scheduled.size() == 1 && !turns_busy(d) &&
                missed->entries.back().role == ROLE_CLI && !missed->entries.back().ok &&
                missed->entries.back().input.find("set conversation at ") == 0 &&
                missed->entries.back().output == "% missed, KiSS was not running",
            "a message whose moment went by while no host ran enters nowhere and leaves its line");
        engine_answers      answers;
        engine_wants        wants;
        const engine_result page = engine_attempt("set conversation at +5m x", ENGINE_ADMIN, {}, c, {}, answers, wants);
        law(page.text == "% a page may close, only a KiSS server keeps a schedule" && held(e)->scheduled.empty(),
            "a host that runs no schedule takes none: " + page.text);
        engine_run("no endpoints f", ENGINE_ADMIN);
    }

    law(run("stop", "{\"id\":" + quoted(id) + "}").status == ACTION_MALFORMED &&
            run("stop", "{}").status == ACTION_MALFORMED,
        "stop names both the conversation and the turn");
    law(run("erase", "{\"ids\":[" + quoted(id) + ",\"none\"]}").status == ACTION_UNKNOWN && held(id) &&
            run("erase", "{\"ids\":[" + quoted(id) + "]}").status == 0 && !held(id),
        "erase takes every conversation it names or none");

    fs::remove_all(root);
    const int code = laws_told();
    quit_all();
    return code;
}
