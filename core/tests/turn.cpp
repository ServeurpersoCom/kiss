// turn.cpp: the laws of one turn of the agent, run as the build ends, the
// turn handed by the law itself what a host would hand it, with no thread, no
// socket and a clock the law sets: a round asks its endpoint for its models
// once, then sends the request of its model; a round set model names no
// model for takes the one its endpoint lists, and fails when it lists
// several; a list that fails or is cut short ends the turn on why; a call of a tool set to ask asks the
// user, an answer that names another question or another kind settling
// nothing; a call granted is written as sent, then run once the file of its
// conversation holds it, one refused or not written never reaches its tool; what comes under a number the turn awaits no more changes
// nothing; the time a question stands is out of what the turn spent; an
// endpoint that answers a status that passes is asked again after its pause;
// a turn stopped while its tool runs keeps the call as stopped, one stopped
// while it asks withdraws its question and keeps no call; what the host
// cannot do ends the turn on why; a stop that comes once the turn ended
// changes nothing; a message sent while a turn goes waits for it and enters
// once the calls of a round ran or the reply ends, one at a time, the turn
// answering each in a new reply, and says something else or leaves while it
// waits, a turn that ends on what went wrong
// dropping them; an MCP server is asked its era, its handshake and its
// tools exchange by exchange, once while its session stands, the servers one
// after the other; a call of its tool is an exchange too, its answer entering
// the call; a server that does not answer serves nothing and is asked again
// by the next turn alone; a call a server asks the user about goes again with
// their responses, each input answered in turn; a call of the config tool is kept without the value
// of a secret its lines write; a server whose session stands answers a
// request read as it is; an item with a proxy names its route on the server
// the proxy names

#include "lib/turn.h"

#include "engine/engine.h"
#include "engine/keychain.h"
#include "lib/library.h"
#include "lib/prompts-page.h"
#include "lib/random.h"
#include "tests/factory.h"
#include "tests/laws.h"

#include <filesystem>
#include <fstream>
#include <random>

namespace fs = std::filesystem;

// the id a law gives what it makes: a UUID drawn at random
static std::string random_uuid() {
    const uint64_t high = random_seed();
    return conversation_uuid(high, random_seed());
}

// the models the endpoint of the test lists, and the events of its stream: a
// call of the config tool, a text, the end
static const std::string LIST = R"({"data":[{"id":"m","max_tokens":1024}]})";
static const std::string CALL =
    "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"config\","
    "\"arguments\":\"{\\\"description\\\":\\\"d\\\",\\\"lines\\\":\\\"show version\\\"}\"}}]}}]}\n\n";
static const std::string TEXT = "data: {\"choices\":[{\"delta\":{\"content\":\"done\"}}]}\n\n";

// the stream of a call of a tool by its name, with no argument
static std::string calling(const std::string & name) {
    return "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"" +
           name + "\",\"arguments\":\"{}\"}}]}}]}\n\n";
}

// what an MCP server of the test answers: a result, as JSON
static std::string result(const std::string & json) {
    return "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":" + json + "}";
}

static const std::string DONE = "data: [DONE]\n\n";

// the moments of the test, in milliseconds: a turn starts, each thing a host
// hands it a tenth of a second after the one before
static const double   START = 1000;
// the seed every turn of the test derives its ids from
static const uint64_t SEED  = 7;
static const double   TICK  = 100;

int main() {
    laws_of("turn_test");
    const fs::path root = fs::temp_directory_path() / ("turn_test." + std::to_string(std::random_device{}()));
    fs::create_directories(root / "configs");
    std::ofstream(root / "configs" / "startup-config.conf") << "set endpoints url e http://e/v1\n"
                                                            << "set model e/m\n";
    laws_factory();
    engine_start((root / "configs").u8string(), "test");

    // a conversation holding one message of the user, and a turn answering it
    std::string id, reply;
    const auto  open = [&](turn & t, double now, const std::string & text = "go", const std::string & scheduled = "") {
        conversation c;
        c.id = random_uuid();
        conversation_entry user;
        user.text      = text;
        user.scheduled = scheduled;
        conversation_append(c, std::nullopt, user, random_uuid(), now);
        library_create(c);
        id                      = c.id;
        const std::string first = c.entries[0].id;
        const std::string why   = turn_answer(t, id, [&](conversation &) { return first; }, false, now, SEED);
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
        return library_follow(page, START);
    };
    // an answer handed whole to the turn: its head, its body, its end
    const auto handed = [&](turn & t, double now, int status, const api_headers & headers, const std::string & body) {
        const uint64_t n = t.awaited;
        turn_head(t, n, now, status, "", headers);
        turn_piece(t, n, now, body.data(), body.size());
        turn_ended(t, n, now, "");
    };
    const auto answered = [&](turn & t, double now, int status, const char * type, const std::string & body) {
        const api_headers headers{
            { TYPE_HEADER, type }
        };
        handed(t, now, status, headers, body);
    };
    const auto stream = [&](turn & t, double now, const std::string & events) {
        answered(t, now, HTTP_OK, EVENTS_TYPE, events);
    };

    {
        turn t;
        open(t, START);
        const std::string began = told();
        law(began.find("\"protocol\":2,\"now\":1000,") != std::string::npos &&
                began.find("\"phase\":\"preparing\"") != std::string::npos &&
                began.find("\"since\":1000,") != std::string::npos,
            "the pulse of a turn tells its moments as its host gave them, on the clock a page is told");
        law(t.state == TURN_PICKING && turn_sent(t, START).method == "GET" &&
                turn_sent(t, START).url == "http://e/v1/models",
            "a round asks its endpoint for its models, whose protocol reads what it says of them");
        law(began.find("\"name\":\"endpoints e\"") != std::string::npos,
            "a round that waits for a server before it streams names it as the configuration does");
        answered(t, START, 401, JSON_TYPE, "{\"error\":{\"message\":\"bad key\"}}");
        law(t.state == TURN_DONE &&
                answer().error ==
                    std::optional<std::string>("http://e/v1 answers 401 bad key -> set endpoints key <name> <key>"),
            "a list that fails ends the turn on why");
    }

    {
        turn t;
        open(t, START);
        answered(t, START, HTTP_OK, JSON_TYPE, "{\"data\":[{\"id\"");
        law(t.state == TURN_DONE &&
                answer().error == std::optional<std::string>("http://e/v1 sent a model list that does not read"),
            "a list cut short ends the turn on it, never read as a list of no model");
    }

    {
        engine_run("no model", ENGINE_ADMIN);
        turn t;
        open(t, START);
        answered(t, START, HTTP_OK, JSON_TYPE, LIST);
        law(t.state == TURN_STREAMING && turn_sent(t, START).method == "POST" &&
                turn_sent(t, START).url == "http://e/v1/chat/completions" &&
                t.reply.sent.body.find("\"model\":\"m\"") != std::string::npos,
            "a round set model names no model for takes the one its endpoint lists");
        turn_stopped(t, START);
        engine_run("set model e", ENGINE_ADMIN);
        turn left;
        open(left, START);
        answered(left, START, HTTP_OK, JSON_TYPE, LIST);
        law(left.state == TURN_STREAMING && left.reply.sent.body.find("\"model\":\"m\"") != std::string::npos,
            "so does one that names its endpoint alone");
        turn_stopped(left, START);
        engine_run("no model", ENGINE_ADMIN);
        turn several;
        open(several, START);
        law(several.state == TURN_PICKING, "the one model of an endpoint is read from its list at every round");
        answered(several, START, HTTP_OK, JSON_TYPE, "{\"data\":[{\"id\":\"m\"},{\"id\":\"o\"}]}");
        law(several.state == TURN_DONE &&
                answer().error == std::optional<std::string>("Endpoint e lists 2 models -> set model e/<model>"),
            "an endpoint that lists several models leaves the round no model, which ends the turn on why");
        engine_run("set model e/m", ENGINE_ADMIN);
    }

    {
        // the model a conversation keeps stands over the default one
        const auto kept = [&](turn & t, const std::string & model) {
            turn first;
            open(first, START);
            turn_stopped(first, START);
            library_change(id, [&](conversation & c) {
                c.model = model;
                return std::string();
            });
            turn_answer(t, id, [](conversation & c) { return c.entries[0].id; }, false, START, SEED + 1);
            reply = t.entry;
            if (t.state == TURN_PICKING) {
                answered(t, START, HTTP_OK, JSON_TYPE, LIST);
            }
        };
        turn own;
        kept(own, "e/own");
        law(own.state == TURN_STREAMING && own.reply.sent.body.find("\"model\":\"own\"") != std::string::npos,
            "a round answers with the model its conversation keeps, whatever set model names");
        turn_stopped(own, START);
        turn lost;
        kept(lost, "gone/x");
        law(lost.state == TURN_DONE &&
                answer().error ==
                    std::optional<std::string>("Conversation model gone/x names no endpoint -> set conversation model "
                                               "<endpoint[/model]>"),
            "a conversation whose endpoint is gone answers with no other: " + answer().error.value_or(""));
    }

    {
        // the models an endpoint listed are those of the endpoint as it is
        // named: a header of it changed, it is asked again
        engine_run("set endpoints headers e \"X-Org: other\"", ENGINE_ADMIN);
        turn renamed;
        open(renamed, START);
        const bool again = renamed.state == TURN_PICKING;
        engine_run("no endpoints headers e", ENGINE_ADMIN);
        turn same;
        open(same, START);
        law(again && same.state == TURN_STREAMING,
            "an endpoint named anew, a header of it changed, lists its models again");
    }
    {
        engine_run("set endpoints key e temporary", ENGINE_ADMIN);
        turn keyed;
        open(keyed, START);
        const bool changed = keyed.state == TURN_PICKING;
        answered(keyed, START, HTTP_OK, JSON_TYPE, LIST);
        turn_stopped(keyed, START);
        engine_run("no endpoints key e", ENGINE_ADMIN);
        turn back;
        open(back, START);
        law(changed && back.state == TURN_PICKING,
            "a new list replaces the old one, even when the endpoint returns to its former key");
        if (back.state == TURN_PICKING) {
            answered(back, START, HTTP_OK, JSON_TYPE, LIST);
        }
        turn_stopped(back, START);
    }
    {
        turn empty;
        open(empty, START);
        stream(empty, START + TICK, DONE);
        law(empty.state == TURN_DONE && answer().error == "Endpoint e wrote no text or tool call",
            "a stream ending without text or a call tells the user");

        engine_run("set endpoints protocol e messages", ENGINE_ADMIN);
        turn t;
        open(t, START);
        if (t.state == TURN_PICKING) {
            answered(t, START, HTTP_OK, JSON_TYPE, LIST);
        }
        stream(t, START + TICK,
               "data: {\"type\":\"message_start\",\"message\":{\"usage\":{\"input_tokens\":8}}}\n\n"
               "data: {\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"partial\"}}\n\n"
               "data: {\"type\":\"content_block_start\",\"index\":1,\"content_block\":{\"type\":\"tool_use\","
               "\"id\":\"u\",\"name\":\"config\"}}\n\n"
               "data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"refusal\","
               "\"stop_details\":{\"category\":\"cyber\"}},\"usage\":{\"output_tokens\":7}}\n\n"
               "data: {\"type\":\"message_stop\"}\n\n");
        const auto denied = answer();
        law(t.state == TURN_DONE && denied.error == "Messages refusal (cyber)" && denied.rounds.empty() &&
                denied.stats && denied.stats->tokens == 7 && denied.stats->context == 15,
            "a refusal discards the partial round before a call runs and keeps the final counts");
        engine_run("no endpoints protocol e", ENGINE_ADMIN);
    }
    {
        turn chat;
        open(chat, START);
        stream(chat, START + TICK,
               CALL +
                   "data: {\"choices\":[{\"delta\":{\"refusal\":\"cannot \"}}]}\n\n"
                   "data: {\"choices\":[{\"delta\":{\"refusal\":\"answer\"},\"finish_reason\":\"stop\"}]}\n\n" +
                   DONE);
        const auto first = answer();
        engine_run("set endpoints protocol e responses", ENGINE_ADMIN);
        turn responses;
        open(responses, START);
        stream(responses, START + TICK,
               "data: {\"type\":\"response.refusal.delta\",\"delta\":\"cannot \"}\n\n"
               "data: {\"type\":\"response.refusal.delta\",\"delta\":\"answer\"}\n\n"
               "data: {\"type\":\"response.refusal.done\",\"refusal\":\"cannot answer\"}\n\n"
               "data: {\"type\":\"response.completed\",\"response\":{}}\n\n");
        const auto second = answer();
        law(chat.state == TURN_DONE && first.error == "cannot answer" && first.rounds.empty() &&
                responses.state == TURN_DONE && second.error == first.error && second.rounds.empty(),
            "chat joins refusal pieces before a call runs and responses reports the final refusal once");
        engine_run("no endpoints protocol e", ENGINE_ADMIN);
    }
    {
        const std::string limit = "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"length\"}]}\n\n";
        turn              cut;
        open(cut, START);
        stream(cut, START + TICK, CALL + limit + DONE);
        law(cut.state == TURN_DONE &&
                answer().error == "Endpoint e cut the reply at its output limit, its calls did not run",
            "a reply its endpoint cut at its output limit runs none of its calls: " + answer().error.value_or(""));
        turn text;
        open(text, START);
        turn_waits(text, random_uuid(), "next");
        stream(text, START + TICK, TEXT + limit + DONE);
        stream(text, START + 2 * TICK, CALL + DONE);
        law(text.state == TURN_KEEPING, "a text cut at its limit holds back no call of the request after it");
        turn_stopped(text, START + 3 * TICK);
        engine_run("set tools max-output 64", ENGINE_ADMIN);
        turn t;
        open(t, START);
        stream(t, START + TICK, CALL + DONE);
        turn_kept(t, t.awaited, START + TICK);
        turn_ran(t, t.awaited, START + 2 * TICK, { true, std::string(500, 'x') });
        const std::string result = answer().rounds[0].calls[0].result;
        law(result.size() <= 64 && result.find("bytes hidden from context") != std::string::npos,
            "what the config tool answers enters within the budget of a call, as what any tool does: " + result);
        turn_stopped(t, START + 3 * TICK);
        engine_run("no tools max-output", ENGINE_ADMIN);
    }
    {
        engine_run("set tools use config ask", ENGINE_ADMIN);
        turn              t;
        uint64_t          seed = SEED;
        const std::string one  = conversation_next(seed);
        law(open(t, START).empty() && t.entry == one && conversation_next(seed) != one && one.size() == 36 &&
                one[14] == '4',
            "a turn names the entries it writes by the ids its seed gives, the same for the same seed");
        law(t.state == TURN_STREAMING && t.set.chosen == "e/m" &&
                t.reply.sent.body.find("\"model\":\"m\"") != std::string::npos &&
                t.reply.sent.body.find("\"name\":\"config\"") != std::string::npos,
            "a round whose endpoint listed its models before sends the request of its model, with its tools");
        const uint64_t streaming = t.awaited;
        law(!turn_head(t, streaming - 1, START + TICK, HTTP_OK, "", {}) && t.state == TURN_STREAMING &&
                t.awaited == streaming,
            "what comes under a number the turn awaits no more changes nothing");

        told();
        stream(t, START + 2 * TICK, CALL + DONE);
        const uint64_t question = t.question.number;
        law(question >= static_cast<uint64_t>(START),
            "a question bears the moment it is asked, or the next number free, which no question of a start before "
            "bore: " +
                std::to_string(question));
        law(t.state == TURN_GRANTING && told().find("\"kind\":\"call\",\"tool\":\"config\"") != std::string::npos,
            "a call of a tool set to ask asks the user");
        law(turn_answered(t, ASK_CALL, question + 1, VERDICT_ONCE, START + 3 * TICK) ==
                    "question " + std::to_string(question + 1) + " is not the one asked" &&
                turn_answered(t, ASK_FORM, question, "{}", START + 3 * TICK) == "the question awaits a verdict" &&
                t.state == TURN_GRANTING,
            "an answer that names another question, or is of another kind, settles nothing");
        // the user takes half a second to answer
        library_owed();
        const double thought = 5 * TICK;
        double       now     = START + 2 * TICK + thought;
        law(turn_answered(t, ASK_CALL, question, VERDICT_ONCE, now).empty() && t.state == TURN_KEEPING &&
                answer().rounds[0].calls[0].sent && told().find("\"asking\"],\"value\":null") != std::string::npos,
            "a call granted is written as sent, its question withdrawn, and awaits the file of its conversation");
        const auto owed = library_owed();
        law(owed.size() == 1 && owed[0].id == id, "the call written as sent owes the file of its conversation");
        const uint64_t keeping = t.awaited;
        turn_kept(t, keeping, now);
        law(t.state == TURN_RUNNING && t.tool.own && t.tool.own->suffix == TOOL_CONFIG,
            "its conversation written, the call runs");
        turn_kept(t, keeping, now);
        law(t.state == TURN_RUNNING && !answer().rounds[0].calls[0].ok.has_value(),
            "a file written twice sends its call once");
        law(turn_answered(t, ASK_CALL, question, VERDICT_ONCE, now) == "nothing is asked in this conversation",
            "a question answered once takes no second answer");

        // the host asks the user itself while the tool runs, who takes a
        // while more
        const uint64_t running = t.awaited;
        const double   typing  = 3 * TICK;
        turn_partial(t, running, "v");
        turn_held(t, running, typing);
        now += TICK + typing;
        turn_ran(t, running, now, { true, "v1" });
        law(t.state == TURN_STREAMING && t.round == 1 && answer().rounds[0].calls[0].result == "v1" &&
                answer().rounds[0].calls[0].ok == true,
            "what the tool answers enters the call, and the next round goes");
        turn_ran(t, running, now, { false, "late" });
        law(answer().rounds[0].calls[0].result == "v1" && t.state == TURN_STREAMING,
            "a tool that answers twice settles its call once");

        now += TICK;
        stream(t, now, TEXT + DONE);
        const conversation_entry whole = answer();
        law(t.state == TURN_DONE && whole.rounds.size() == 2 && whole.rounds[1].text == "done" && !whole.error,
            "a round that calls nothing ends the turn");
        law(whole.stats && whole.stats->system == now - START - thought - typing,
            "the time a question stands, and the time the user takes on what the host asks them as it runs a tool, "
            "are out of what the turn spent");
        turn_stopped(t, now + TICK);
        law(!answer().error && answer().rounds.size() == 2, "a stop that comes once the turn ended changes nothing");
    }

    // the time the tokens of a round took: from when the endpoint told that
    // the model began, else from the first chunk, counted as long as each of
    // the others, since it held tokens written before it came
    {
        const auto spent = [](bool begun, bool role, int chunks, double usage) {
            pulse p = pulse_start(0);
            if (begun) {
                pulse_begin(p, 100);
            }
            if (role) {
                pulse_chunk(p, false, 150);
            }
            for (int i = 0; i < chunks; i++) {
                pulse_chunk(p, true, 1000 + i * 100);
            }
            pulse_close(p, usage);
            return pulse_stats(p, 2000);
        };
        const auto coarse = spent(false, true, 3, 30);
        const auto began  = spent(true, false, 3, 30);
        const auto alone  = spent(false, false, 1, 30);
        law(coarse && coarse->tokens == 30 && coarse->generation == 300 && began && began->generation == 1100 &&
                alone && alone->tokens == 30 && alone->generation == 0,
            "the tokens of a round are timed from when the model began, the first chunk as long as the others "
            "when no endpoint tells it");
        engine_run("set endpoints protocol e responses", ENGINE_ADMIN);
        turn t;
        open(t, START);
        const uint64_t    n = t.awaited;
        const api_headers events{
            { TYPE_HEADER, EVENTS_TYPE }
        };
        const std::string created = "data: {\"type\":\"response.created\"}\n\n";
        const std::string written =
            "data: {\"type\":\"response.output_text.delta\",\"delta\":\"hi\"}\n\n"
            "data: {\"type\":\"response.completed\",\"response\":{\"usage\":{\"input_tokens\":5,"
            "\"output_tokens\":40}}}\n\n";
        law(t.p.phase == PHASE_CONNECTING && t.p.since == START && t.p.name == "e",
            "a round connects to its endpoint until its answer comes");
        turn_sent(t, START + 20);
        turn_sent(t, START + 40);
        turn_head(t, n, START + TICK / 2, HTTP_OK, "", events);
        law(t.p.phase == PHASE_WAITING && t.p.since == START + TICK / 2 && t.p.name == "e",
            "the head of a good answer starts the wait for the model");
        const bool        counted = told().find("\"tokens\":0") != std::string::npos;
        const std::string ping    = ": ping\n\n";
        turn_piece(t, n, START + 75, ping.data(), ping.size());
        law(t.p.phase == PHASE_WAITING, "an SSE comment is neither a model start nor output");
        turn_piece(t, n, START + TICK, created.data(), created.size());
        law(t.p.phase == PHASE_GENERATING && t.p.since == START + TICK && t.p.first < 0 &&
                told().find("\"phase\":\"generating\"") != std::string::npos,
            "the page sees the model begin before the first text, without counting a token");
        turn_piece(t, n, START + 11 * TICK, written.data(), written.size());
        law(counted && t.p.phase == PHASE_WRITING && t.p.since == START + 11 * TICK &&
                told().find("\"tokens\":null") != std::string::npos,
            "a round whose endpoint counts its tokens itself tells a page none while it streams");
        turn_ended(t, n, START + 11 * TICK, "");
        const conversation_entry said = answer();
        law(t.state == TURN_DONE && said.rounds.size() == 1 && said.rounds[0].text == "hi" && said.stats &&
                said.stats->tokens == 40 && said.stats->generation == 10 * TICK,
            "a round whose endpoint tells that the model began counts its tokens from then, those it thought "
            "unseen included");
        law(engine_run("show logging", ENGINE_ADMIN)
                    .text.find("headers=30ms body=55ms start=80ms first=1080ms elapsed=1080ms tokens=40\n") !=
                std::string::npos,
            "the journal separates the headers, a keepalive, the start signal and the first useful delta, each from "
            "the moment the host first took the request");
        engine_run("no endpoints protocol e", ENGINE_ADMIN);
    }

    {
        turn t;
        open(t, START);
        stream(t, START,
               "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":"
               "\"config\",\"arguments\":\"{\\\"description\\\":\\\"d\\\",\\\"lines\\\":\\\"set endpoints key e "
               "sk-model\\\"}\"}}]}}]}\n\n" +
                   DONE);
        const bool asked = told().find("set endpoints key e <removed>") != std::string::npos;
        turn_answered(t, ASK_CALL, t.question.number, VERDICT_ONCE, START);
        turn_kept(t, t.awaited, START);
        const bool run = t.state == TURN_RUNNING &&
                         t.tool.args == "{\"description\":\"d\",\"lines\":\"set endpoints key e sk-model\"}";
        turn_ran(t, t.awaited, START, { false, "no" });
        law(asked && run &&
                answer().rounds[0].calls[0].args ==
                    "{\"description\":\"d\",\"lines\":\"set endpoints key e <removed>\"}",
            "a call of the config tool reaches it as written, the question and the conversation keeping its lines "
            "without the value of a secret they write");
        turn_stopped(t, START);
        engine_run("set tools use config always", ENGINE_ADMIN);
    }

    {
        turn t;
        open(t, START);
        const uint64_t first = t.awaited;
        answered(t, START + TICK, 503, TEXT_TYPE, "private-retry");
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
        turn_kept(t, t.awaited, START + 3 * TICK);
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
        turn t;
        open(t, START);
        std::string second = CALL;
        second.replace(second.find("\"index\":0"), 9, "\"index\":1");
        stream(t, START + TICK, CALL + second + DONE);
        for (int i = 1; i <= 2; i++) {
            turn_kept(t, t.awaited, START + i * TICK);
            law(t.state == TURN_RUNNING && t.p.since == START + i * TICK, "a call starts its own clock");
            turn_ran(t, t.awaited, START + (i + 1) * TICK, { true, "v1" });
        }
        turn_stopped(t, START + 4 * TICK);
    }

    {
        turn t;
        open(t, START);
        answered(t, START + TICK, 400, TEXT_TYPE, "private-body");
        const std::string log = engine_run("show logging", ENGINE_ADMIN).text;
        law(t.state == TURN_DONE && answer().error->find("answers 400 private-body") != std::string::npos &&
                log.find("Reply failed") != std::string::npos &&
                log.find("why=http://e/v1 answers 400") != std::string::npos &&
                log.find("private-body") == std::string::npos,
            "the log tells why a reply failed, what the endpoint wrote staying in the conversation: " +
                answer().error.value_or(""));
    }

    {
        engine_run("set tools use config ask", ENGINE_ADMIN);
        turn t;
        open(t, START);
        stream(t, START + TICK, CALL + DONE);
        turn_answered(t, ASK_CALL, t.question.number, VERDICT_REFUSE, START + 2 * TICK);
        const conversation_call refused = answer().rounds[0].calls[0];
        law(t.state == TURN_STREAMING && !refused.sent && refused.ok == false &&
                refused.result == "The user refused the call",
            "a call the user refuses never reaches its tool, and the next round goes");
        turn_stopped(t, START + 3 * TICK);
    }

    {
        // nobody answers in a reply to a scheduled message
        const std::string due   = "2026-12-23T22:30Z";
        const std::string alone = "Nobody is here to agree, this message was scheduled";
        turn              t;
        open(t, START, "go", due);
        stream(t, START + TICK, CALL + DONE);
        law(t.state == TURN_STREAMING && t.question.kind.empty() && answer().rounds[0].calls[0].result == alone &&
                answer().rounds[0].calls[0].ok == false && !answer().rounds[0].calls[0].sent,
            "a call that needs the user is refused at once in a reply to a scheduled message, the next round going");
        turn_stopped(t, START + 2 * TICK);
        engine_run("set tools use config always", ENGINE_ADMIN);
        turn asks;
        open(asks, START, "go", due);
        stream(asks, START + TICK, CALL + DONE);
        turn_kept(asks, asks.awaited, START + TICK);
        tool_outcome wants(true, "Allow this?");
        wants.asks.push_back({ "mcp url x", "http://x", ENGINE_ASK_CHANGE, {}, "" });
        turn_ran(asks, asks.awaited, START + 2 * TICK, wants);
        law(asks.state == TURN_STREAMING && asks.question.kind.empty() && answer().rounds[0].calls[0].result == alone,
            "so is a tool that asks the user in its turn");
        turn_waits(asks, random_uuid(), "I am here");
        engine_run("set tools use config ask", ENGINE_ADMIN);
        stream(asks, START + 3 * TICK, TEXT + DONE);
        reply = asks.entry;
        stream(asks, START + 4 * TICK, CALL + DONE);
        law(asks.state == TURN_GRANTING, "the user who writes meanwhile is asked again");
        turn_stopped(asks, START + 5 * TICK);
        turn typed;
        open(typed, START, prompts_scheduled(due, "go"));
        stream(typed, START + TICK, CALL + DONE);
        law(typed.state == TURN_GRANTING, "a message the user types as a scheduled one reads is one of the user");
        turn_stopped(typed, START + 2 * TICK);
    }

    {
        engine_run("set tools use config ask", ENGINE_ADMIN);
        turn t;
        open(t, START);
        stream(t, START + TICK, CALL + DONE);
        const uint64_t question = t.question.number;
        turn_stopped(t, START + 2 * TICK);
        law(t.state == TURN_DONE && t.question.kind.empty() && answer().rounds.empty() &&
                answer().error == std::optional<std::string>(TURN_STOPPED) &&
                turn_answered(t, ASK_CALL, question, VERDICT_ONCE, START + 3 * TICK) ==
                    "nothing is asked in this conversation",
            "a turn stopped while it asks withdraws its question and keeps no call");
        engine_run("set tools use config always", ENGINE_ADMIN);
    }

    {
        turn t;
        open(t, START);
        stream(t, START + TICK, CALL + DONE);
        told();
        library_written(id, "disk full");
        const bool shown = told() == "{\"set\":[\"" + id + "\",\"unwritten\"],\"value\":\"disk full\"}\n";
        turn_kept(t, t.awaited, START + 2 * TICK);
        const conversation_call unkept = answer().rounds[0].calls[0];
        law(shown && t.state == TURN_STREAMING && unkept.sent && unkept.ok == false &&
                unkept.result == "The conversation is not written: disk full",
            "a call whose conversation is not written never reaches its tool, and answers why, as every page is "
            "told");
        turn_stopped(t, START + 3 * TICK);
    }

    {
        turn t;
        open(t, START);
        turn_failed(t, t.awaited, START + TICK, "No endpoint yet");
        law(t.state == TURN_DONE && answer().error == std::optional<std::string>("No endpoint yet"),
            "what the host cannot do ends the turn on why");
    }

    // the messages the user sends while a turn goes
    {
        turn t;
        open(t, START);
        const std::string first = reply;
        const std::string one   = random_uuid();
        const std::string two   = random_uuid();
        // the conversation as the library holds it
        const auto        held  = [&] {
            conversation out;
            library_each([&](const conversation & c) {
                if (c.id == id) {
                    out = c;
                }
            });
            return out;
        };
        const auto waiting = [&](const std::string & value) {
            return told().find("{\"set\":[\"" + id + "\",\"waiting\"],\"value\":" + value) != std::string::npos;
        };
        const auto sends = [&](const std::string & text) {
            return t.reply.sent.body.find(text) != std::string::npos;
        };
        told();
        const auto queue = [&] {
            const log_scope actor({
                { "2001:db8::5", 99 },
                t.id, t.first
            });
            return turn_waits(t, one, "left");
        };
        law(queue() && turn_waits(t, two, "wrong") && t.state == TURN_STREAMING && t.entry == first &&
                held().entries.size() == 2 &&
                waiting("[{\"id\":\"" + one + "\",\"text\":\"left\"},{\"id\":\"" + two + "\",\"text\":\"wrong\"}]"),
            "a message sent while a turn goes waits for it, the turn going as it went, every page told what waits");
        const std::string none = random_uuid();
        const std::string still =
            "[{\"id\":\"" + one + "\",\"text\":\"left\"},{\"id\":\"" + two + "\",\"text\":\"right\"}";
        const bool other = turn_waits(t, none, "never") && turn_rewords(t, two, "right") &&
                           waiting(still + ",{\"id\":\"" + none + "\",\"text\":\"never\"}]");
        law(other && turn_unwaits(t, none) && waiting(still + "]") && !turn_unwaits(t, none) &&
                !turn_rewords(t, none, "late"),
            "a message that waits says something else, or leaves, by its id, every "
            "page told; one that waits no more is reached by neither");

        stream(t, START + TICK, CALL + DONE);
        turn_kept(t, t.awaited, START + TICK);
        law(t.state == TURN_RUNNING && t.entry == first, "a message that waits interrupts no call");
        turn_ran(t, t.awaited, START + 2 * TICK, { true, "v1" });
        const conversation       c      = held();
        const conversation_entry closed = c.entries[1];
        law(engine_run("show logging", ENGINE_ADMIN)
                    .text.find("2001:db8::5 req=99 c=" + id + " t=" + first + " reply=" + t.entry + " Reply started") !=
                std::string::npos,
            "the next reply carries the source of the queued message and the stable turn id");
        law(t.state == TURN_STREAMING && t.entry != first && closed.rounds.size() == 1 &&
                closed.rounds[0].calls[0].result == "v1" && !closed.error && closed.stats && c.entries.size() == 4 &&
                c.entries[2].id == one && c.entries[2].role == ROLE_USER && c.entries[2].text == "left" &&
                c.entries[2].parent == first && c.entries[3].id == t.entry && c.entries[3].parent == one &&
                c.leaf == t.entry && sends("left") && !sends("right"),
            "once the calls of a round ran, the reply closes there with what it spent, the first message that waits "
            "enters after it under its id, and the turn answers it in a new reply");
        law(waiting("[{\"id\":\"" + two + "\",\"text\":\"right\"}]"),
            "one message enters at a time, the others waiting on");

        stream(t, START + 3 * TICK, TEXT + DONE);
        law(t.origin.source.empty(), "the following reply does not inherit the previous client");
        const std::string whole = "{\"set\":[\"" + id + "\"],\"value\":";
        const std::string last  = told();
        law(t.state == TURN_STREAMING && held().entries.size() == 6 && held().entries[4].id == two &&
                t.first == first &&
                last.find("\"id\":\"" + first + "\",\"entry\":\"" + t.entry + "\"") != std::string::npos &&
                held().entries[3].rounds[0].text == "done" && sends("right") && last.find(whole) == std::string::npos &&
                last.find(",\"entries\",3],\"value\":") != std::string::npos &&
                last.find(",\"waiting\"],\"value\":null") != std::string::npos,
            "a page gets the settled reply and the next message together, with none left waiting");

        const std::string three = random_uuid();
        const bool        late  = turn_waits(t, three, "late") && waiting("[{\"id\":\"" + three);
        turn_stopped(t, START + 4 * TICK);
        const std::string stopped = told();
        law(late && t.state == TURN_DONE && held().entries.size() == 6 && stopped.find(whole) == std::string::npos &&
                stopped.find(",\"entries\",5],\"value\":") != std::string::npos &&
                stopped.find(",\"waiting\"],\"value\":null") != std::string::npos && !turn_waits(t, three, "late"),
            "a turn that ends on what went wrong drops the messages that waited, none entering, and a turn "
            "done takes none");
        engine_run("no endpoints mask", ENGINE_ADMIN);
    }

    // Another writer selects a sibling while this turn answers.
    {
        turn t;
        open(t, START);
        const std::string first = t.entry;
        turn_waits(t, random_uuid(), "on this branch");
        library_change(id, [&](conversation & c) {
            conversation_entry other;
            other.role = ROLE_ASSISTANT;
            other.rounds.emplace_back();
            other.rounds.back().text = "another branch";
            conversation_append(c, c.entries.front().id, other, random_uuid(), START);
            return std::string();
        });
        stream(t, START + TICK, TEXT + DONE);
        std::vector<std::string> path;
        library_read(id, [&](const conversation & c) {
            for (const conversation_entry * e : conversation_path(c, t.entry)) {
                path.push_back(e->id);
            }
        });
        law(path.size() == 4 && path[1] == first && t.reply.sent.body.find("another branch") == std::string::npos &&
                t.reply.sent.body.find("on this branch") != std::string::npos,
            "a waiting message follows the reply this turn wrote, whichever branch another tab selects");
        turn_stopped(t, START + 2 * TICK);
    }
    {
        turn t;
        open(t, START);
        const std::string first = t.entry;
        turn_waits(t, random_uuid(), "after the summary");
        stream(t, START + TICK, CALL + DONE);
        turn_kept(t, t.awaited, START + TICK);
        tool_outcome out(true, "");
        out.compact = true;
        turn_ran(t, t.awaited, START + 2 * TICK, out);
        const bool folding = t.summary && t.entry == first && t.waiting.size() == 1 &&
                             t.reply.sent.body.find("after the summary") == std::string::npos;
        stream(t, START + 3 * TICK, TEXT + DONE);
        law(folding && t.state == TURN_STREAMING && !t.summary && t.entry != first &&
                t.reply.sent.body.find("done") != std::string::npos &&
                t.reply.sent.body.find("after the summary") != std::string::npos,
            "a compact requested by a tool folds the reply before a waiting message enters");
        turn_stopped(t, START + 4 * TICK);
    }

    // an endpoint that breaks its stream without a word is quoted
    {
        turn t;
        open(t, START);
        stream(t, START + TICK, "data: {\"error\":{\"code\":\"quota\"}}\n\n");
        law(answer().error ==
                std::optional<std::string>("http://e/v1 broke the stream: {\"error\":{\"code\":\"quota\"}}"),
            "an error that holds no message shows as it came: " + answer().error.value_or("none"));
    }

    // the automations, messages that enter by themselves once a reply ended
    {
        const auto held = [&] {
            conversation out;
            library_read(id, [&](const conversation & c) { out = c; });
            return out;
        };
        // the messages of the user as the conversation holds them
        const auto said = [&] {
            std::string out;
            for (const conversation_entry & e : held().entries) {
                if (e.role == ROLE_USER) {
                    out += "|" + e.text + (e.automation ? "#" + std::to_string(e.automation) : "");
                }
            }
            return out;
        };
        const auto goes = [&](const std::function<void(turn &)> & ends, const std::string & scheduled = "") {
            const auto t = std::make_shared<turn>();
            open(*t, START, "go", scheduled);
            ends(*t);
            return t;
        };
        const auto answers = [&](turn & t) {
            stream(t, START + TICK, TEXT + DONE);
        };
        engine_run("no automation 2", ENGINE_ADMIN);
        law(goes(answers)->state == TURN_DONE && said() == "|go", "an automation taken back writes nothing");
        engine_run("set automation 2 second\nset automation 1 first\nset automation 10 tenth", ENGINE_ADMIN);
        const auto t = goes(answers);
        law(t->state == TURN_STREAMING && said() == "|go|first#1" && held().entries[1].rounds[0].text == "done",
            "an automation enters once the reply to the message it counts to ended: " + said());
        stream(*t, START + 2 * TICK, TEXT + DONE);
        law(t->state == TURN_DONE && said() == "|go|first#1",
            "it enters a thread once, and counts for no message of the user: " + said());
        const auto w     = goes([&](turn & t) {
            turn_waits(t, random_uuid(), "mine");
            answers(t);
        });
        const bool first = said() == "|go|mine";
        for (int i = 2; i < 5; i++) {
            stream(*w, START + i * TICK, TEXT + DONE);
        }
        law(first && w->state == TURN_DONE && said() == "|go|mine|first#1|second#2",
            "a message of the user enters first, then each automation in the order of its number: " + said());
        law(goes([&](turn & t) { turn_stopped(t, START + TICK); })->state == TURN_DONE && said() == "|go",
            "none enters after a reply that did not end well");
        law(goes(answers, "2026-12-24T09:00Z")->alone && !goes(answers)->alone,
            "after a scheduled message nobody is there to agree to what an automation runs either");
        law(engine_run("set automation x go", ENGINE_ADMIN).text.find("counts no messages") != std::string::npos &&
                !engine_run("set automation 0 go", ENGINE_ADMIN).ok,
            "an automation is named by a number of messages");
        engine_run("no automation 1\nno automation 10", ENGINE_ADMIN);
    }

    // an MCP server of the 2025 era, old, whose url no client reaches, so
    // nothing but the law answers it; then one that does not answer
    {
        const api_headers json{
            { TYPE_HEADER, JSON_TYPE }
        };
        const api_headers session{
            { TYPE_HEADER,        JSON_TYPE },
            { MCP_SESSION_HEADER, "s1"      }
        };
        const auto sends = [](turn & t, const std::string & what) {
            return turn_sent(t, START).body.find(what) != std::string::npos;
        };
        engine_run("set mcp url old http://old:0/mcp", ENGINE_ADMIN);
        turn t;
        open(t, START);
        law(t.state == TURN_LISTING && turn_sent(t, START).method == "POST" &&
                turn_sent(t, START).url == "http://old:0/mcp" && sends(t, "\"method\":\"server/discover\""),
            "a round asks an MCP server it never listed which era it speaks");
        law(told().find("\"name\":\"mcp old\"") != std::string::npos,
            "a round that waits for the tools of an MCP server names it");
        handed(t, START, HTTP_OK, json,
               "{\"jsonrpc\":\"2.0\",\"id\":1,\"error\":{\"code\":-32601,\"message\":\"no\"}}");
        const bool initializes = t.state == TURN_LISTING && sends(t, "\"method\":\"initialize\"");
        handed(t, START, HTTP_OK, session,
               result("{\"protocolVersion\":\"2025-06-18\",\"serverInfo\":{\"name\":\"old\"}}"));
        const bool initialized = t.state == TURN_LISTING && sends(t, "\"method\":\"notifications/initialized\"") &&
                                 api_header(turn_sent(t, START).headers, MCP_SESSION_HEADER) == "s1";
        handed(t, START, 202, {}, "");
        const bool lists = t.state == TURN_LISTING && sends(t, "\"method\":\"tools/list\"");
        handed(t, START, HTTP_OK, json, result("{\"tools\":[{\"name\":\"echo\",\"inputSchema\":{}}]}"));
        law(initializes && initialized && lists && t.state == TURN_STREAMING &&
                t.reply.sent.body.find("\"name\":\"echo\"") != std::string::npos,
            "a server of the 2025 era gets its handshake, then lists its tools, which the request of the round holds");

        // a request read as it is, of the server whose session stands
        remote old;
        engine_with([&](const engine_reader & config) { old = remote_of(config, "mcp", "old", BEARER); });
        mcp_asked  read = mcp_read(old, "resources/list");
        const bool asks = read.state == MCP_READING && read.session.says == "{\"name\":\"old\"}" &&
                          read.exchange.sent.body.find("\"method\":\"resources/list\"") != std::string::npos &&
                          api_header(read.exchange.sent.headers, MCP_SESSION_HEADER) == "s1";
        law(remote_routed("endpoints", "r", "p", false, "{\"resources\":[{\"uri\":\"kiss:proxy/r\"}]}").empty() &&
                remote_routed("endpoints", "r", "p", true,
                              "{\"resources\":[{\"uri\":\"kiss:proxy/r\",\"_meta\":{\"kiss/keyed\":true}}]}")
                    .empty() &&
                remote_routed("endpoints", "r", "p", true, "{\"resources\":[{\"uri\":\"kiss:proxy/r\"}]}") ==
                    "endpoints r holds a key, route r of mcp p holds none -> set proxies key r on mcp p" &&
                remote_routed("mcp", "r", "p", false, "{\"resources\":[{\"uri\":\"kiss:proxy/other\"}]}") ==
                    "mcp p has no route r -> set proxies url r <url> on mcp p" &&
                remote_routed("mcp", "r", "p", false, "{}") ==
                    "mcp p has no route r -> set proxies url r <url> on mcp p",
            "an item goes through a proxy that lists the route of its name, one with a key when it holds one");
        const std::string list = result("{\"resources\":[{\"uri\":\"kiss:proxy/r\"}]}");
        mcp_head(read, HTTP_OK, "", json);
        mcp_piece(read, list.data(), list.size(), nullptr);
        mcp_end(read, "");
        law(asks && read.state == MCP_DONE && read.result == "{\"resources\":[{\"uri\":\"kiss:proxy/r\"}]}",
            "a server whose session stands holds what it said of itself, and answers a request read as it is");

        engine_run("set tools use old/echo always", ENGINE_ADMIN);
        stream(t, START + TICK, calling("echo") + DONE);
        turn_kept(t, t.awaited, START + TICK);
        law(t.state == TURN_CALLING && sends(t, "\"method\":\"tools/call\"") && sends(t, "\"name\":\"echo\"") &&
                api_header(turn_sent(t, START).headers, MCP_SESSION_HEADER) == "s1" && answer().rounds[0].calls[0].sent,
            "a call of a tool of an MCP server is written as sent, then asked of its server");
        answered(t, START + 2 * TICK, HTTP_OK, EVENTS_TYPE,
                 "data: " + result("{\"content\":[{\"type\":\"text\",\"text\":\"pong\"}]}") + "\n\n");
        law(t.state == TURN_STREAMING && t.round == 1 && answer().rounds[0].calls[0].result == "pong" &&
                answer().rounds[0].calls[0].ok == true,
            "what the server answers enters the call, and the next round goes, a server whose session stands "
            "listing nothing again");

        stream(t, START + 3 * TICK, calling("echo") + DONE);
        turn_kept(t, t.awaited, START + 3 * TICK);
        turn_ended(t, t.awaited, START + 4 * TICK, "Connection refused");
        const conversation_call failed = answer().rounds[1].calls[0];
        law(t.state == TURN_LISTING && failed.ok == false &&
                failed.result == "http://old:0/mcp does not answer: Connection refused" &&
                sends(t, "\"method\":\"server/discover\""),
            "a server that does not answer its call answers why, and is asked anew at the next round");
        turn_ended(t, t.awaited, START + 5 * TICK, "Connection refused");
        law(t.state == TURN_STREAMING && t.reply.sent.body.find("\"name\":\"echo\"") != std::string::npos,
            "a server that fails serves the tools it listed last");
        stream(t, START + 6 * TICK, CALL + DONE);
        turn_kept(t, t.awaited, START + 6 * TICK);
        turn_ran(t, t.awaited, START + 7 * TICK, { true, "v1" });
        law(t.state == TURN_STREAMING && t.round == 3, "a server that failed is not asked again in the turn");
        turn_stopped(t, START + 8 * TICK);
        turn next;
        open(next, START);
        law(next.state == TURN_STREAMING && next.reply.sent.body.find("\"name\":\"echo\"") != std::string::npos,
            "nor does it hold the next one, which serves the tools it listed last");
        turn_stopped(next, START);
    }

    // a second server, of the 2026-07-28 era, asked once the first one
    // answered, whose call asks the user for a text
    {
        const api_headers json{
            { TYPE_HEADER, JSON_TYPE }
        };
        const auto sends = [](turn & t, const std::string & what) {
            return turn_sent(t, START).body.find(what) != std::string::npos;
        };
        engine_run("set mcp url old http://older:0/mcp\nset mcp url young http://young:0/mcp", ENGINE_ADMIN);
        turn t;
        open(t, START);
        const bool first = t.state == TURN_LISTING && turn_sent(t, START).url == "http://older:0/mcp";
        turn_ended(t, t.awaited, START, "Connection refused");
        law(first && t.state == TURN_LISTING && turn_sent(t, START).url == "http://young:0/mcp",
            "the MCP servers of a round are asked one after the other");
        handed(t, START, HTTP_OK, json, result("{\"supportedVersions\":[\"2026-07-28\"]}"));
        law(t.state == TURN_LISTING && sends(t, "\"method\":\"tools/list\"") &&
                sends(t, "\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\"") &&
                api_header(turn_sent(t, START).headers, MCP_VERSION_HEADER) == "2026-07-28",
            "a server of the 2026-07-28 era lists its tools with no handshake, under the envelope of its era");
        handed(t, START, HTTP_OK, json, result("{\"tools\":[{\"name\":\"ask\",\"inputSchema\":{}}]}"));
        engine_run("set tools use young/ask always", ENGINE_ADMIN);
        told();
        stream(t, START + TICK, calling("ask") + DONE);
        turn_kept(t, t.awaited, START + TICK);
        const std::string form =
            "{\"method\":\"elicitation/create\",\"params\":{\"mode\":\"form\",\"message\":\"type k\","
            "\"requestedSchema\":{\"type\":\"object\",\"properties\":{\"k\":{\"type\":\"string\"}}}}}";
        handed(t, START + 2 * TICK, HTTP_OK, json,
               result("{\"resultType\":\"input_required\",\"requestState\":\"st\",\"inputRequests\":{\"user\":" + form +
                      ",\"again\":" + form + "}}"));
        law(t.state == TURN_FILLING && told().find("\"kind\":\"form\",\"server\":\"young\"") != std::string::npos,
            "a call its server asks the user about shows them the form, under the name of the server");
        const uint64_t first_form = t.question.number;
        turn_answered(t, ASK_FORM, first_form, "{\"action\":\"accept\",\"content\":{\"k\":\"hunter2\"}}",
                      START + 3 * TICK);
        law(t.state == TURN_FILLING && t.question.number != first_form,
            "a server that asks the user several inputs has each answered in turn");
        turn_answered(t, ASK_FORM, t.question.number, "{\"action\":\"cancel\"}", START + 3 * TICK);
        law(t.state == TURN_CALLING &&
                sends(t,
                      "\"inputResponses\":{\"user\":{\"action\":\"accept\",\"content\":{\"k\":\"hunter2\"}},\"again\":{"
                      "\"action\":\"cancel\"}}") &&
                sends(t, "\"requestState\":\"st\""),
            "the call goes again with every response of the user and the state the server gave");
        const std::string partial =
            "data: {\"jsonrpc\":\"2.0\",\"method\":\"notifications/tools/partial_result\","
            "\"params\":{\"partialResultToken\":" +
            std::to_string(t.mcp.token) + ",\"content\":[{\"type\":\"text\",\"text\":\"got hunter2\\n\"}]}}\n\n";
        const uint64_t    n = t.awaited;
        const api_headers events{
            { TYPE_HEADER, EVENTS_TYPE }
        };
        turn_head(t, n, START + 4 * TICK, HTTP_OK, "", events);
        turn_piece(t, n, START + 4 * TICK, partial.data(), partial.size());
        const std::string live = answer().rounds[0].calls[0].result;
        const std::string last =
            "data: " + result("{\"content\":[{\"type\":\"text\",\"text\":\"got hunter2 st\"}]}") + "\n\n";
        turn_piece(t, n, START + 4 * TICK, last.data(), last.size());
        turn_ended(t, n, START + 4 * TICK, "");
        const std::string whole = answer().rounds[0].calls[0].result;
        law(live == "got hunter2\n" && whole == "got hunter2 st",
            "the call shows its partial results as they come, then its result: " + live + whole);
        turn_stopped(t, START + 7 * TICK);
        engine_run("no mcp young\nno mcp old", ENGINE_ADMIN);
    }

    // a host that gives its endpoints a proxy key, as a page does
    {
        engine_module endpoints;
        engine_key    proxy("proxy", ENGINE_STRING);
        endpoints.name = "endpoints";
        proxy.named    = true;
        endpoints.keys = { proxy };
        engine_declare(endpoints);
        const engine_result set = engine_run(
            "set mcp url deep http://k:0/a/mcp\nset mcp key deep sk-k\n"
            "set mcp url bare http://b:0\nset endpoints timeout far 7\n"
            "set endpoints key far sk-far\nset endpoints proxy far deep\n"
            "set endpoints proxy near bare",
            ENGINE_ADMIN);
        remote keyed, plain;
        engine_with([&](const engine_reader & config) {
            keyed = remote_of(config, "endpoints", "far", BEARER);
            plain = remote_of(config, "endpoints", "near", BEARER);
        });
        law(set.ok && keyed.name == "far" && keyed.url == "http://k:0/a/proxy/far" && keyed.value == "Bearer sk-k" &&
                keyed.timeout == 7 && plain.url == "http://b:0/proxy/near" && !plain.keyed,
            "an item with a proxy names the route of its name beside the MCP of the KiSS server the proxy names, "
            "with the key of that server, in its own seconds");

        // an MCP server that goes through a proxy and holds no url of its
        // own, the only server that answers, and a call that wrote no argument
        engine_module servers;
        engine_key    through("proxy", ENGINE_STRING);
        servers.name  = "mcp";
        through.named = true;
        servers.keys  = { through };
        engine_declare(servers);
        engine_run("set mcp proxy exa bare", ENGINE_ADMIN);
        const api_headers json{
            { TYPE_HEADER, JSON_TYPE }
        };
        const std::string route = "http://b:0/proxy/exa";
        turn              t;
        open(t, START);
        while (t.state == TURN_LISTING) {
            const remote_request asked = turn_sent(t, START);
            if (asked.url != route) {
                turn_ended(t, t.awaited, START, "Connection refused");
            } else if (asked.body.find("\"method\":\"server/discover\"") != std::string::npos) {
                handed(t, START, HTTP_OK, json, result("{\"supportedVersions\":[\"2026-07-28\"]}"));
            } else {
                handed(t, START, HTTP_OK, json, result("{\"tools\":[{\"name\":\"echo\",\"inputSchema\":{}}]}"));
            }
        }
        engine_run("set tools use exa/echo always", ENGINE_ADMIN);
        stream(t, START + TICK,
               "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":"
               "\"echo\",\"arguments\":\"\"}}]}}]}\n\n" +
                   DONE);
        turn_kept(t, t.awaited, START + TICK);
        law(t.state == TURN_CALLING && turn_sent(t, START).url == route,
            "a call of a tool of a server that goes through a proxy is asked of its route");
        const std::string sent_with = answer().rounds[0].calls[0].args;
        answered(t, START + 2 * TICK, HTTP_OK, EVENTS_TYPE,
                 "data: " + result("{\"content\":[{\"type\":\"text\",\"text\":\"pong\"}]}") + "\n\n");
        law(sent_with == "{}" && t.reply.sent.body.find("\"arguments\":\"{}\"") != std::string::npos,
            "a call that wrote no argument is kept as sent, and sent again, with an empty object");
        turn_stopped(t, START + 3 * TICK);
        engine_undeclare();
    }

    fs::remove_all(root);
    return laws_told();
}
