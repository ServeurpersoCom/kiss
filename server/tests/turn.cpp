// turn.cpp: the laws of one turn of the agent, run as the build ends, the
// turn handed by the law itself what a host would hand it, with no thread, no
// socket and a clock the law sets: a round prepared sends the request of its
// model; a call in consent asks the user, an answer that names another
// question or another kind settling nothing; a call granted is written as
// sent, then run, one refused never reaches its tool; what comes under a number the turn awaits no more changes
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
#include "lib/api.h"
#include "lib/library.h"

#include <filesystem>
#include <fstream>
#include <random>

namespace fs = std::filesystem;

// the head of a stream, and the events of the test: a call of the config
// tool, a text, the end
static const char * const STREAM = "text/event-stream";
static const std::string  CALL =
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

    // one round as a host prepares it: the endpoint, its model, the config
    // tool
    turn_round made;
    made.model = "m";
    engine_with([&](const engine_reader & config) {
        made.e = api_endpoints(config)[0];
        for (const tool & own : tools_list(config)) {
            if (own.suffix == TOOL_CONFIG) {
                made.tools.push_back(own);
            }
        }
    });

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
    // a stream handed whole to the turn: its head, its events, its end
    const auto stream = [&](turn & t, double now, const std::string & events) {
        const uint64_t n = t.awaited;
        turn_head(t, n, 200, "OK", STREAM);
        turn_piece(t, n, now, events.data(), events.size());
        turn_ended(t, n, now, "");
    };

    {
        engine_run("set tools use config consent", ENGINE_ADMIN);
        turn t;
        law(open(t, START).empty() && t.state == TURN_PREPARING, "a turn that starts awaits its round");
        const uint64_t preparing = t.awaited;
        turn_prepared(t, preparing, START + TICK, made);
        law(t.state == TURN_STREAMING && t.awaited == preparing + 1 &&
                t.reply.body.find("\"model\":\"m\"") != std::string::npos &&
                t.reply.body.find("\"name\":\"config\"") != std::string::npos,
            "a round prepared sends the request of its model, with its tools");
        const uint64_t streaming = t.awaited;
        turn_prepared(t, preparing, START + TICK, made);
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
        turn_prepared(t, t.awaited, now, made);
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
        turn_prepared(t, t.awaited, START, made);
        const uint64_t first = t.awaited;
        turn_head(t, first, 503, "Service Unavailable", TEXT_TYPE);
        turn_ended(t, first, START + TICK, "");
        law(t.state == TURN_PAUSING && t.pause == made.e.pause && t.p.phase == PHASE_RETRYING && t.p.status == 503 &&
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
        turn_prepared(t, t.awaited, START, made);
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
        turn_prepared(t, t.awaited, START, made);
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
