// protocol.cpp: the laws of the protocols, run as the build ends: each writes,
// from one history, the very bytes tests/bodies.jsonl holds, the images of a
// call for a model that sees, none for one whose list says it does not, and
// reads its stream into text, thinking, calls, the items it needs back, the
// count, an error and the end; a reply asked of an endpoint sends its key
// and the headers of its protocol, gives a delta per event until the last,
// is asked again while the endpoint answers a status that passes, as many
// times as it takes, and tells what went wrong: a status that does not pass,
// a stream cut short, a web page, an endpoint that does not answer

#include "lib/protocol.h"

#include "lib/reply.h"
#include "tests/laws.h"
#include "yyjson.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <list>
#include <memory>

const protocol & protocol_chat();
const protocol & protocol_messages();
const protocol & protocol_responses();

// the messages of a body, each as JSON
static std::string messages(const std::string & body) {
    const std::shared_ptr<yyjson_doc> doc(yyjson_read(body.data(), body.size(), 0), yyjson_doc_free);
    const std::shared_ptr<char>       text(
        yyjson_val_write(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "messages"), 0, nullptr), free);
    return text.get();
}

// an entry as a message of a request, its rounds where it holds them
static conversation_message sent(const conversation_entry & e) {
    conversation_message m{ e.role, e.text, {} };
    for (const conversation_round & r : e.rounds) {
        m.rounds.push_back(&r);
    }
    return m;
}

int main() {
    laws_of("protocol_test");
    const protocol & chat = protocol_chat();

    api_request r;
    r.model      = "m";
    r.system     = "be brief";
    r.parameters = {
        { "temperature",      "0.2"     },
        { "reasoning_effort", "\"low\"" }
    };
    conversation_entry user;
    user.role = ROLE_USER;
    user.text = "look";
    conversation_entry answer;
    answer.role = ROLE_ASSISTANT;
    conversation_round round;
    round.reasoning = "think";
    round.text      = "here";
    round.calls.push_back({ "c1", "view", "{\"path\":\"a.png\"}", "", true, { { "image/png", "AAAA" } }, false });
    answer.rounds = { round };
    conversation_entry command;
    command.role  = ROLE_CLI;
    command.input = "show version";
    r.messages    = { sent(user), sent(command), sent(answer) };
    r.tools       = {
        { "view", "views", "{\"type\":\"object\"}" }
    };

    const std::string body = json_write(chat.body(r));
    r.info                 = "{\"id\":\"m\",\"architecture\":{\"input_modalities\":[\"text\"]}}";
    law(messages(json_write(chat.body(r))).find("image_url") == std::string::npos,
        "a model that sees no image gets none");
    r.info = "{\"id\":\"m\",\"architecture\":{\"input_modalities\":[\"text\",\"image\"]}}";
    law(messages(json_write(chat.body(r))).find("image_url") != std::string::npos,
        "a model that sees images gets them");

    const auto read = chat.reader();
    const auto d    = read(
        "{\"choices\":[{\"delta\":{\"content\":\"a\",\"reasoning_content\":\"b\",\"tool_calls\":["
           "{\"index\":1,\"id\":\"x\",\"function\":{\"name\":\"ba\",\"arguments\":\"{\"}}]}}]}");
    law(d && d->content == "a" && d->reasoning == "b" && d->calls.size() == 1 && d->calls[0].index == 1 &&
            d->calls[0].id == "x" && d->calls[0].name == "ba" && d->calls[0].args == "{",
        "a delta reads its text, its thinking and the pieces of its calls by their index");
    {
        const auto x = read(
            "{\"choices\":[{\"delta\":{\"tool_calls\":[{\"id\":\"c1\",\"function\":{\"name\":\"view\"},"
            "\"extra_content\":{\"google\":{\"thought_signature\":\"s\"}}}]}}]}");
        conversation_entry kept = answer;
        kept.rounds[0].opaque   = conversation_opaque{ "chat", "[" + (x ? x->opaque : "") + "]" };
        api_request q           = r;
        q.messages              = { sent(user), sent(kept) };
        law(x && x->opaque == "{\"c1\":{\"google\":{\"thought_signature\":\"s\"}}}" &&
                messages(json_write(chat.body(q)))
                        .find("\"arguments\":\"{\\\"path\\\":\\\"a.png\\\"}\"},"
                              "\"extra_content\":{\"google\":{\"thought_signature\":\"s\"}}}") != std::string::npos,
            "what an endpoint adds to a call is kept under its id and goes back with that call");
    }
    {
        const auto bare  = chat.reader();
        const auto piece = [&](const std::string & call) {
            const auto p = bare("{\"choices\":[{\"delta\":{\"tool_calls\":[" + call + "]}}]}");
            return p && p->calls.size() == 1 ? p->calls[0].index : -2;
        };
        law(piece("{\"id\":\"a\",\"function\":{\"name\":\"view\"}}") == 0 &&
                piece("{\"function\":{\"arguments\":\"{}\"}}") == 0 &&
                piece("{\"id\":\"b\",\"function\":{\"name\":\"bash\"}}") == 1,
            "a piece that names no index belongs to the call its id opened");
    }
    const auto u = read("{\"choices\":[],\"usage\":{\"completion_tokens\":42}}");
    law(u && u->usage && *u->usage == 42, "the last chunk gives the count of the endpoint");
    law(!read("{\"choices\":[]}"), "an event that says nothing is skipped");
    const auto e = read("{\"error\":{\"message\":\"boom\"}}");
    law(e && e->error && *e->error == "boom", "an error is read with its message");
    law(read("[DONE]")->end, "[DONE] ends the stream");

    {
        // one history with every kind of round; tests/bodies.jsonl holds what
        // each protocol writes of it, a line per body
        conversation_entry look;
        look.role = ROLE_USER;
        look.text = "look";
        conversation_entry again;
        again.role = ROLE_USER;
        again.text = "again";
        conversation_entry turn;
        turn.role = ROLE_ASSISTANT;
        conversation_round first;
        first.reasoning = "think";
        first.text      = "here";
        first.calls.push_back(
            { "c1", "view", "{\"path\":\"a.png\"}", "seen", true, { { "image/png", "AAAA" } }, false });
        conversation_round second;
        second.calls.push_back({ "c2", "bash", "not json", "boom", false, {}, false });
        conversation_round third;
        third.text = "done";
        // the turns the requests read, which stand as long as they do
        std::list<conversation_entry> turns;
        const auto                    with = [&](const std::string & protocol, const std::string & items) {
            api_request q;
            q.model      = "m";
            q.system     = "be brief";
            q.parameters = {
                { "temperature",      "0.2"     },
                { "top_k",            "40"      },
                { "max_tokens",       "1024"    },
                { "reasoning_effort", "\"low\"" }
            };
            q.tools = {
                { "view", "views", "{\"type\":\"object\"}" }
            };
            conversation_round kept = first;
            kept.opaque             = conversation_opaque{ protocol, items };
            turns.push_back(turn);
            turns.back().rounds = { kept, second, third };
            q.messages          = { sent(look), sent(command), sent(turns.back()), sent(again) };
            return q;
        };
        api_request m = with("messages", "[{\"type\":\"thinking\",\"thinking\":\"think\",\"signature\":\"s\"}]");
        m.info =
            "{\"id\":\"m\",\"max_tokens\":64000,\"capabilities\":{\"image_input\":{\"supported\":true},"
            "\"thinking\":{\"types\":{\"adaptive\":{\"supported\":true}}}}}";
        std::ifstream            in(BODIES);
        std::vector<std::string> bodies;
        for (std::string line; std::getline(in, line);) {
            bodies.push_back(line);
        }
        bodies.resize(4);
        law(json_write(protocol_chat().body(m)) == bodies[3], "chat writes what the page writes of the same history");
        law(json_write(protocol_messages().body(m)) == bodies[0],
            "messages writes what the page writes: thinking first, merged turns, results with images, an error");
        api_request o = with("responses",
                             "[{\"type\":\"reasoning\",\"id\":\"r1\",\"encrypted_content\":\"x\","
                             "\"summary\":[]},{\"type\":\"message\",\"phase\":\"final_answer\"}]");
        o.parameters  = {
            { "temperature",      "0.2"     },
            { "max_tokens",       "1024"    },
            { "reasoning_effort", "\"low\"" }
        };
        law(json_write(protocol_responses().body(o)) == bodies[1],
            "responses writes what the page writes: reasoning kept, the phase of the text, calls and outputs");
        api_request blind = with("responses", "[]");
        blind.parameters  = {};
        blind.info =
            "{\"id\":\"m\",\"max_tokens\":64000,\"capabilities\":{\"image_input\":{\"supported\":false},"
            "\"thinking\":{\"types\":{\"adaptive\":{\"supported\":false}}}}}";
        law(json_write(protocol_messages().body(blind)) == bodies[2],
            "messages sends no image and no thinking to a model whose list says it takes none, its tokens from it");
        blind.info = "{}";
        bool needs = false;
        try {
            protocol_messages().body(blind);
        } catch (const api_error & e) {
            needs = !e.fix.empty();
        }
        law(needs, "messages without max_tokens set or listed asks for it");

        api_headers h{
            { "Anthropic-Beta", "mine" }
        };
        protocol_messages().headers(h);
        law(h.count("anthropic-version") == 1 &&
                h.find("anthropic-beta")->second == "thinking-binding-controls-2026-08-01,mine",
            "messages adds its version and joins its beta to those of the endpoint");

        const auto mr = protocol_messages().reader();
        mr("{\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"thinking\"}}");
        const auto t =
            mr("{\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"thinking_delta\","
               "\"thinking\":\"hm\"}}");
        mr("{\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"signature_delta\",\"signature\":"
           "\"sig\"}}");
        const auto kept = mr("{\"type\":\"content_block_stop\",\"index\":0}");
        const auto call =
            mr("{\"type\":\"content_block_start\",\"index\":1,\"content_block\":{\"type\":\"tool_use\",\"id\":\"u\","
               "\"name\":\"bash\"}}");
        const auto args =
            mr("{\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":"
               "\"input_json_delta\",\"partial_json\":\"{\\\"c\"}}");
        const auto count = mr("{\"type\":\"message_delta\",\"usage\":{\"output_tokens\":7}}");
        law(t && t->reasoning == "hm" && kept &&
                kept->opaque == "{\"type\":\"thinking\",\"thinking\":\"hm\",\"signature\":\"sig\"}" && call &&
                call->calls[0].index == 1 && call->calls[0].id == "u" && call->calls[0].name == "bash" && args &&
                args->calls[0].args == "{\"c" && count && *count->usage == 7 &&
                mr("{\"type\":\"message_stop\"}")->end && !mr("{\"type\":\"ping\"}"),
            "messages reads thinking kept whole with its signature, a call by its index, the count and the end");

        const auto denied =
            mr(R"({"type":"message_delta","delta":{"stop_reason":"refusal","stop_details":{"category":"cyber"}}})");
        const auto silent =
            mr(R"({"type":"message_delta","delta":{"stop_reason":"end_turn"},"usage":{"output_tokens":0}})");
        law(denied && denied->stop_kind == API_REFUSAL && denied->stop == "Messages refusal (cyber)" && silent &&
                silent->stop_kind == API_REASON && silent->stop == "end_turn" && silent->usage == 0,
            "messages reports a refusal without usage and distinguishes an ordinary stop with zero tokens");

        const auto rr = protocol_responses().reader();
        const auto add =
            rr("{\"type\":\"response.output_item.added\",\"output_index\":2,\"item\":{\"type\":"
               "\"function_call\",\"call_id\":\"f\",\"name\":\"view\"}}");
        const auto part = rr("{\"type\":\"response.reasoning_summary_part.added\",\"summary_index\":1}");
        const auto item = rr("{\"type\":\"response.output_item.done\",\"item\":{\"type\":\"reasoning\",\"id\":\"r\"}}");
        const auto phase =
            rr("{\"type\":\"response.output_item.done\",\"item\":{\"type\":\"message\",\"phase\":\"commentary\"}}");
        const auto done = rr("{\"type\":\"response.completed\",\"response\":{\"usage\":{\"output_tokens\":5}}}");
        law(add && add->calls[0].index == 2 && add->calls[0].id == "f" && part && part->reasoning == "\n\n" && item &&
                item->opaque == "{\"type\":\"reasoning\",\"id\":\"r\"}" && phase &&
                phase->opaque == "{\"type\":\"message\",\"phase\":\"commentary\"}" && done && done->end &&
                *done->usage == 5 && *rr("{\"type\":\"error\",\"message\":\"no\"}")->error == "no" &&
                *rr("{\"type\":\"error\",\"error\":{\"message\":\"no\"}}")->error == "no",
            "responses reads a call by its item, the parts of a summary, the items it needs back, the end");

        const auto filtered = read(R"({"choices":[{"delta":{},"finish_reason":"content_filter"}]})");
        const auto stopped =
            rr(R"({"type":"response.incomplete","response":{"incomplete_details":{"reason":"content_filter"}}})");
        const auto fragment = rr(R"({"type":"response.refusal.delta","delta":"No"})");
        const auto final    = rr(R"({"type":"response.refusal.done","refusal":"No."})");
        law(filtered && filtered->stop_kind == API_REFUSAL && filtered->stop == "Chat content_filter" && stopped &&
                stopped->stop_kind == API_REFUSAL && stopped->end && stopped->stop == "Responses content_filter" &&
                fragment && fragment->stop_kind == API_REFUSAL_PIECE && fragment->stop == "No" && final &&
                final->stop_kind == API_REFUSAL && final->stop == "No.",
            "chat reads the finish reason and responses reads incomplete details and both refusal events");

        const auto held = read("{\"choices\":[],\"usage\":{\"prompt_tokens\":5,\"completion_tokens\":2}}");
        const auto mh   = protocol_messages().reader();
        const auto ms =
            mh("{\"type\":\"message_start\",\"message\":{\"usage\":{\"input_tokens\":3,"
               "\"cache_read_input_tokens\":4,\"cache_creation_input_tokens\":1}}}");
        const auto rs = protocol_responses().reader()("{\"type\":\"response.created\",\"response\":{}}");
        law(ms && ms->begun && ms->content.empty() && rs && rs->begun,
            "messages and responses tell when the model begins, before anything it writes");
        law(ms && ms->cache == " input_tokens=3 cache_read_input_tokens=4 cache_creation_input_tokens=1",
            "messages tells the log what the cache read and wrote");
        const auto mc = mh("{\"type\":\"message_delta\",\"usage\":{\"output_tokens\":2}}");
        const auto rc = protocol_responses().reader()(
            "{\"type\":\"response.completed\",\"response\":{\"usage\":{\"input_tokens\":5,\"output_tokens\":2}}}");
        const auto chat_cut = read("{\"choices\":[{\"delta\":{},\"finish_reason\":\"length\"}]}");
        const auto chat_end = read("{\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}");
        const auto msg_cut =
            mh("{\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"max_tokens\"},"
               "\"usage\":{\"output_tokens\":2}}");
        const auto rsp_cut = protocol_responses().reader()("{\"type\":\"response.incomplete\",\"response\":{}}");
        law(chat_cut && chat_cut->cut && chat_end && !chat_end->cut && msg_cut && msg_cut->cut && !mc->cut && rsp_cut &&
                rsp_cut->cut && rsp_cut->end && !rc->cut,
            "an answer the output limit cuts says so, in every protocol");
        law(held && held->context && *held->context == 7 && mc && mc->context && *mc->context == 10 && rc &&
                rc->context && *rc->context == 7 && u && !u->context,
            "the tokens a request holds come as its prompt and what it generated, in every protocol, the cache of "
            "messages counted, none when the prompt goes untold");
    }

    {
        endpoint e;
        e.server.name   = "e";
        e.server.url    = "http://e/v1";
        e.server.keyed  = true;
        e.server.header = "Authorization";
        e.server.value  = "Bearer k";
        e.speaks        = &chat;
        e.retries       = 2;
        e.pause         = 0.5;
        api_request ask;
        ask.model = "m";
        // what the deltas of a reply wrote
        std::string text;
        const auto  delta = [&](const api_delta & d) {
            text += d.content;
        };
        const std::string hello = "data: {\"choices\":[{\"delta\":{\"content\":\"hi\"}}]}\n\n";
        const std::string done  = "data: [DONE]\n\n";
        const auto        piece = [&](reply_asked & a, const std::string & s) {
            return reply_piece(a, s.data(), s.size(), delta);
        };
        // the headers of an answer of a type
        const auto typed = [](const std::string & type) {
            return api_headers{
                { TYPE_HEADER, type }
            };
        };
        // why a reply ends, none when it does not throw
        const auto thrown = [](reply_asked & a, const std::string & unanswered) {
            try {
                reply_end(a, unanswered);
            } catch (const api_error & err) {
                return std::string(err.what()) + (err.fix.empty() ? "" : " -> " + err.fix);
            }
            return std::string();
        };

        reply_asked a = reply_ask(e, ask);
        law(a.sent.method == "POST" && a.sent.url == "http://e/v1/chat/completions" &&
                a.sent.headers.count("authorization") == 1 && api_header(a.sent.headers, TYPE_HEADER) == JSON_TYPE &&
                a.sent.body.find("\"model\":\"m\"") != std::string::npos && a.attempt == 1,
            "a reply asked sends the key of its endpoint and a JSON body to the path of its protocol");

        law(reply_head(a, 503, "Service Unavailable", typed(TEXT_TYPE)) && piece(a, "busy"),
            "a status that passes is read");
        const auto again = reply_end(a, "");
        law(again && again->status == 503 && again->attempt == 1 && again->attempts == 2 && again->pause == 0.5 &&
                a.attempt == 2 && a.status == 0 && a.http_body.empty(),
            "a status that passes asks the endpoint again after its pause");

        law(reply_head(a, 200, "OK", typed(EVENTS_TYPE)) && piece(a, hello.substr(0, 9)) && piece(a, hello.substr(9)) &&
                text == "hi" && !piece(a, done) && !reply_end(a, ""),
            "a stream gives a delta per event, however its pieces come, until its last");

        reply_asked spent = reply_ask(e, ask);
        bool        asked = true;
        for (int attempt = 1; attempt <= e.retries; attempt++) {
            reply_head(spent, 429, "Too Many Requests", typed(TEXT_TYPE));
            asked = asked && thrown(spent, "").empty();
        }
        reply_head(spent, 429, "Too Many Requests", typed(TEXT_TYPE));
        piece(spent, "slow down");
        law(asked && thrown(spent, "") == "http://e/v1 answers 429 slow down",
            "an endpoint is asked again as many times as it takes, then fails with what it said");

        reply_asked refused = reply_ask(e, ask);
        reply_head(refused, 401, "Unauthorized", typed(JSON_TYPE));
        piece(refused, "{\"error\":{\"message\":\"bad key\"}}");
        law(thrown(refused, "") == "http://e/v1 answers 401 bad key -> set endpoints key <name> <key>",
            "a status that does not pass fails at once, with the command that fixes it");

        reply_asked cut = reply_ask(e, ask);
        reply_head(cut, 200, "OK", typed(EVENTS_TYPE));
        piece(cut, hello);
        law(thrown(cut, "") == "the stream ended before [DONE]", "a stream that ends before its last event fails");

        reply_asked web = reply_ask(e, ask);
        law(!reply_head(web, 200, "OK", typed("text/html; charset=utf-8")) &&
                thrown(web, "") == "http://e/v1 answers a web page, not an LLM -> set endpoints url <name> <url>",
            "a web page is not read, and is no LLM");

        reply_asked silent = reply_ask(e, ask);
        law(thrown(silent, "Connection refused") ==
                "http://e/v1 does not answer: Connection refused -> set endpoints url <name> <url>",
            "an endpoint that does not answer fails with why");

        reply_asked broken = reply_ask(e, ask);
        reply_head(broken, 200, "OK", typed(EVENTS_TYPE));
        law(!piece(broken, "data: {not json\n\n" + hello) && text == "hihi" &&
                thrown(broken, "") == "http://e/v1 sent an event that does not read: {not json",
            "an event that does not read ends the reply, no event after it read");
    }

    return laws_told();
}
