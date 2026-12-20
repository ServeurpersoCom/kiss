// turn.cpp: the laws of one turn of the agent, run as the build ends, the
// turn handed by the law itself what a host would hand it, with no thread, no
// socket and a clock the law sets: a round asks its endpoint for its models
// once, then sends the request of its model; a round chat model names no
// model for takes the one its endpoint lists, and fails when it lists
// several; a list that fails ends the turn on why; a call in consent asks the
// user, an answer that names another question or another kind settling
// nothing; a call granted is written as sent, then run, one refused never
// reaches its tool; what comes under a number the turn awaits no more changes
// nothing; the time a question stands is out of what the turn spent; an
// endpoint that answers a status that passes is asked again after its pause;
// a turn stopped while its tool runs keeps the call as stopped, one stopped
// while it asks withdraws its question and keeps no call; what the host
// cannot do ends the turn on why; a stop that comes once the turn ended
// changes nothing

#include "lib/turn.h"

#include "engine/engine.h"
#include "factory.h"
#include "laws.h"
#include "lib/agent.h"
#include "lib/library.h"

#include <filesystem>
#include <fstream>
#include <random>

namespace fs = std::filesystem;

// the models the endpoint of the test lists, and the events of its stream: a
// call of the config tool, a text, the end
static const std::string LIST = "{\"data\":[{\"id\":\"m\"}]}";
static const std::string CALL =
    "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"config\","
    "\"arguments\":\"{\\\"description\\\":\\\"d\\\",\\\"lines\\\":\\\"show version\\\"}\"}}]}}]}\n\n";
static const std::string TEXT = "data: {\"choices\":[{\"delta\":{\"content\":\"done\"}}]}\n\n";
static const std::string DONE = "data: [DONE]\n\n";

// the moments of the test, in milliseconds: a turn starts, each thing a host
// hands it a tenth of a second after the one before
static const double START = 1000;
static const double TICK  = 100;

int main() {
    laws_of("turn_test");
    const fs::path root = fs::temp_directory_path() / ("turn_test." + std::to_string(std::random_device{}()));
    fs::create_directories(root / "configs");
    std::ofstream(root / "configs" / "startup-config.conf") << "set endpoints url e http://e/v1\n"
                                                            << "set chat model e/m\n";
    laws_factory();
    engine_start((root / "configs").u8string(), "test");
    library_open((root / "conversations").u8string());

    // a conversation holding one message of the user, and a turn answering it
    std::string id, reply;
    const auto  open = [&](turn & t, double now) {
        conversation c;
        c.id = conversation_uuid();
        conversation_entry user;
        user.text = "go";
        conversation_append(c, std::nullopt, user);
        library_create(c, {});
        id                      = c.id;
        const std::string first = c.entries[0].id;
        const std::string why   = turn_answer(t, id, [&](conversation &) { return first; }, false, now);
        reply                   = t.entry;
        return why;
    };
    // the reply as the library holds it
    const auto answer = [&] {
        conversation_entry out;
        library_each([&](const conversation & c) {
            for (const conversation_entry & e : c.entries) {
                if (e.id == reply) {
                    out = e;
                }
            }
        });
        return out;
    };
    // what a page following the conversations is told since it last read
    library_follower page;
    const auto       told = [&] {
        return library_follow(page, 0, {});
    };
    // an answer handed whole to the turn: its head, its body, its end
    const auto answered = [&](turn & t, double now, int status, const char * type, const std::string & body) {
        const uint64_t    n = t.awaited;
        const api_headers headers{
            { TYPE_HEADER, type }
        };
        turn_head(t, n, status, "", headers);
        turn_piece(t, n, now, body.data(), body.size());
        turn_ended(t, n, now, "");
    };
    const auto stream = [&](turn & t, double now, const std::string & events) {
        answered(t, now, HTTP_OK, EVENTS_TYPE, events);
    };
    // a round whose MCP servers listed nothing
    const auto prepared = [&](turn & t, double now) {
        turn_prepared(t, t.awaited, now, {});
    };

    {
        turn t;
        open(t, START);
        prepared(t, START);
        law(t.state == TURN_PICKING && turn_sent(t).method == "GET" && turn_sent(t).url == "http://e/v1/models",
            "a round asks its endpoint for its models, whose protocol reads what it says of them");
        answered(t, START, 401, JSON_TYPE, "{\"error\":{\"message\":\"bad key\"}}");
        law(t.state == TURN_DONE &&
                answer().error ==
                    std::optional<std::string>("http://e/v1 answers 401 bad key -> set endpoints key <name> <key>"),
            "a list that fails ends the turn on why");
    }

    {
        engine_run("no chat model", ENGINE_ADMIN);
        turn t;
        open(t, START);
        prepared(t, START);
        answered(t, START, HTTP_OK, JSON_TYPE, LIST);
        law(t.state == TURN_STREAMING && turn_sent(t).method == "POST" &&
                turn_sent(t).url == "http://e/v1/chat/completions" &&
                t.reply.sent.body.find("\"model\":\"m\"") != std::string::npos,
            "a round chat model names no model for takes the one its endpoint lists");
        turn_stopped(t, START);
        turn several;
        open(several, START);
        prepared(several, START);
        law(several.state == TURN_PICKING, "the one model of an endpoint is read from its list at every round");
        answered(several, START, HTTP_OK, JSON_TYPE, "{\"data\":[{\"id\":\"m\"},{\"id\":\"o\"}]}");
        law(several.state == TURN_DONE &&
                answer().error ==
                    std::optional<std::string>("Chat model is not set -> set chat model <endpoint/model>"),
            "an endpoint that lists several models leaves the round no model, which ends the turn on why");
        engine_run("set chat model e/m", ENGINE_ADMIN);
    }

    {
        engine_run("set tools use config consent", ENGINE_ADMIN);
        turn t;
        law(open(t, START).empty() && t.state == TURN_PREPARING && t.set.servers.empty() && t.set.chosen == "e/m",
            "a turn that starts read the configuration, and awaits the tools of its MCP servers");
        const uint64_t preparing = t.awaited;
        prepared(t, START + TICK);
        law(t.state == TURN_STREAMING && t.awaited == preparing + 1 &&
                t.reply.sent.body.find("\"model\":\"m\"") != std::string::npos &&
                t.reply.sent.body.find("\"name\":\"config\"") != std::string::npos,
            "a round whose endpoint listed its models before sends the request of its model, with its tools");
        const uint64_t streaming = t.awaited;
        turn_prepared(t, preparing, START + TICK, {});
        law(t.state == TURN_STREAMING && t.awaited == streaming,
            "what comes under a number the turn awaits no more changes nothing");

        told();
        stream(t, START + 2 * TICK, CALL + DONE);
        const uint64_t question = t.question.number;
        law(t.state == TURN_GRANTING && told().find("\"kind\":\"call\",\"tool\":\"config\"") != std::string::npos,
            "a call of a tool in consent asks the user");
        law(turn_answered(t, ASK_CALL, question + 1, VERDICT_ONCE, START + 3 * TICK) ==
                    "question " + std::to_string(question + 1) + " is not the one asked" &&
                turn_answered(t, ASK_FORM, question, "{}", START + 3 * TICK) == "the question awaits a verdict" &&
                t.state == TURN_GRANTING,
            "an answer that names another question, or is of another kind, settles nothing");
        // the user takes half a second to answer
        const double thought = 5 * TICK;
        double       now     = START + 2 * TICK + thought;
        law(turn_answered(t, ASK_CALL, question, VERDICT_ONCE, now).empty() && t.state == TURN_RUNNING && t.tool.own &&
                t.tool.own->suffix == TOOL_CONFIG && answer().rounds[0].calls[0].sent &&
                told().find("\"asking\"],\"value\":null") != std::string::npos,
            "a call granted is written as sent, then run, its question withdrawn");
        law(turn_answered(t, ASK_CALL, question, VERDICT_ONCE, now) == "nothing is asked in this conversation",
            "a question answered once takes no second answer");

        const uint64_t running = t.awaited;
        turn_partial(t, running, "v");
        now += TICK;
        turn_ran(t, running, now, { true, "v1" });
        law(t.state == TURN_PREPARING && t.round == 1 && answer().rounds[0].calls[0].result == "v1" &&
                answer().rounds[0].calls[0].ok == true,
            "what the tool answers enters the call, and the next round goes");
        turn_ran(t, running, now, { false, "late" });
        law(answer().rounds[0].calls[0].result == "v1" && t.state == TURN_PREPARING,
            "a tool that answers twice settles its call once");

        now += TICK;
        prepared(t, now);
        now += TICK;
        stream(t, now, TEXT + DONE);
        const conversation_entry whole = answer();
        law(t.state == TURN_DONE && whole.rounds.size() == 2 && whole.rounds[1].text == "done" && !whole.error,
            "a round that calls nothing ends the turn");
        law(whole.stats && whole.stats->system == now - START - thought,
            "the time a question stands is out of what the turn spent");
        turn_stopped(t, now + TICK);
        law(!answer().error && answer().rounds.size() == 2, "a stop that comes once the turn ended changes nothing");
        engine_run("set tools use config on", ENGINE_ADMIN);
    }

    {
        turn t;
        open(t, START);
        prepared(t, START);
        const uint64_t first = t.awaited;
        answered(t, START + TICK, 503, TEXT_TYPE, "");
        law(t.state == TURN_PAUSING && t.pause == t.set.e.pause && t.p.phase == PHASE_RETRYING && t.p.status == 503 &&
                t.p.attempt == 1,
            "an endpoint that answers a status that passes is asked again after its pause");
        turn_woken(t, t.awaited, START + 2 * TICK);
        law(t.state == TURN_STREAMING && t.awaited == first + 2 && t.reply.attempt == 2,
            "the pause over, the same request goes again");
        turn_ended(t, first, START + 2 * TICK, "");
        law(t.state == TURN_STREAMING && t.awaited == first + 2,
            "the end of an attempt the turn awaits no more changes nothing");

        stream(t, START + 3 * TICK, CALL + DONE);
        const uint64_t running = t.awaited;
        law(t.state == TURN_RUNNING, "a call of a tool turned on runs without a question");
        turn_stopped(t, START + 4 * TICK);
        const conversation_call stopped = answer().rounds[0].calls[0];
        law(t.state == TURN_DONE && stopped.ok == false && stopped.result == STOPPED &&
                answer().error == std::optional<std::string>(TURN_STOPPED),
            "a turn stopped while its tool runs keeps the call as stopped");
        turn_ran(t, running, START + 5 * TICK, { true, "late" });
        law(answer().rounds[0].calls[0].result == STOPPED, "a tool that answers after the stop changes nothing");
    }

    {
        engine_run("set tools use config consent", ENGINE_ADMIN);
        turn t;
        open(t, START);
        prepared(t, START);
        stream(t, START + TICK, CALL + DONE);
        turn_answered(t, ASK_CALL, t.question.number, VERDICT_REFUSE, START + 2 * TICK);
        const conversation_call refused = answer().rounds[0].calls[0];
        law(t.state == TURN_PREPARING && !refused.sent && refused.ok == false &&
                refused.result == "The user refused the call",
            "a call the user refuses never reaches its tool, and the next round goes");
        turn_stopped(t, START + 3 * TICK);
    }

    {
        engine_run("set tools use config consent", ENGINE_ADMIN);
        turn t;
        open(t, START);
        prepared(t, START);
        stream(t, START + TICK, CALL + DONE);
        const uint64_t question = t.question.number;
        turn_stopped(t, START + 2 * TICK);
        law(t.state == TURN_DONE && t.question.kind.empty() && answer().rounds.empty() &&
                answer().error == std::optional<std::string>(TURN_STOPPED) &&
                turn_answered(t, ASK_CALL, question, VERDICT_ONCE, START + 3 * TICK) ==
                    "nothing is asked in this conversation",
            "a turn stopped while it asks withdraws its question and keeps no call");
        engine_run("set tools use config on", ENGINE_ADMIN);
    }

    {
        turn t;
        open(t, START);
        turn_failed(t, t.awaited, START + TICK, "No endpoint yet");
        law(t.state == TURN_DONE && answer().error == std::optional<std::string>("No endpoint yet"),
            "what the host cannot do ends the turn on why");
    }

    fs::remove_all(root);
    return laws_told();
}
