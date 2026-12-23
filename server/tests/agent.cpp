// agent.cpp: the laws of the agent of the server, run as the build ends, a
// turn against an endpoint and MCP servers of the test: every round sends the
// system prompt alone; a server that fails is asked once in the turn; a tool
// whose name one before holds, the server itself, is served under its server
// and its name, called by its own;
// a history compacts into the very bodies the goldens hold;
// a line the user types runs as the config tool runs it, its output after
// the thread, a url it asks to let shown as a form, the line running again
// once the user lets it; the config tool of the pages is the model's while a
// page is attached, one for all of them, its call granted then run by the
// pages, the first answer winning, the last page that leaves answering that
// none is attached; a conversation erased once its round streamed, before its
// calls run, stops its turn; show and completion list the models and the tools
// their sources serve, completion never waiting on a slow one; show
// conversations marks the one a batch runs in, and an erase asks for a
// conversation by its title

#include "lib/agent.h"

#include "engine/engine.h"
#include "engine/keychain.h"
#include "engine/parse.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "engine/values.h"
#include "httplib.h"
#include "lib/api.h"
#include "lib/clock.h"
#include "lib/conversation.h"
#include "lib/doors.h"
#include "lib/job.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/output.h"
#include "lib/quit.h"
#include "lib/random.h"
#include "lib/remote.h"
#include "lib/store.h"
#include "lib/sync.h"
#include "lib/tools.h"
#include "lib/turns.h"
#include "tests/factory.h"
#include "tests/laws.h"
#include "yyjson.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

// the id a law gives what it makes: a UUID drawn at random
static std::string random_uuid() {
    const uint64_t high = random_seed();
    return conversation_uuid(high, random_seed());
}

// what the user of a page does, as a page sends it: the action by its name
// and its body, answering why it did not apply, nothing once it did
static std::string acted(const std::string & name, const std::string & body) {
    const action_done done = agent_act(name, body);
    return done.status ? done.why : "";
}

// the model answers an entry of a conversation again
static std::string agent_answer(const std::string & id, const std::string & entry) {
    return acted("retry", "{\"id\":" + json_quote(id) + ",\"entry\":" + json_quote(entry) + "}");
}

// a line typed in a conversation
static std::string agent_command(const std::string & id, const std::string & input) {
    return acted("command", "{\"id\":" + json_quote(id) + ",\"input\":" + json_quote(input) + "}");
}

// what the user answers the question of a turn, by its number: a verdict, the
// response to a form as JSON, or what a page that ran the call answers
static std::string answering(const std::string & id, uint64_t question, const std::string & answer) {
    return acted("answer",
                 "{\"id\":" + json_quote(id) + ",\"question\":" + std::to_string(question) + "," + answer + "}");
}

static std::string agent_grant(const std::string & id, uint64_t question, const std::string & verdict) {
    return answering(id, question, "\"verdict\":" + json_quote(verdict));
}

static std::string agent_fill(const std::string & id, uint64_t question, const std::string & response) {
    return answering(id, question, "\"response\":" + response);
}

static std::string agent_ran(const std::string & id, uint64_t question, const std::string & output, bool ok) {
    return answering(id, question, "\"output\":" + json_quote(output) + ",\"ok\":" + (ok ? "true" : "false"));
}

static void agent_stop(const std::string & id) {
    library_follower page;
    library_follow(page, 0, clock_now());
    const json_doc    pulse = json_read(page.held.at(id).turn);
    const std::string first = json_text(yyjson_obj_get(yyjson_doc_get_root(pulse.get()), "id"));
    acted("stop", "{\"id\":" + json_quote(id) + ",\"turn\":" + json_quote(first) + "}");
}

// whether a turn runs in a conversation, as a page that follows the
// conversations is told
static bool agent_busy(const std::string & id) {
    library_follower page;
    library_follow(page, 0, clock_now());
    const auto held = page.held.find(id);
    return held != page.held.end() && !held->second.turn.empty();
}

// the shell every machine of this kind holds, and the end of a line it prints
#if defined(_WIN32)
static const std::string MACHINE_SHELL = "powershell";
static const std::string MACHINE_EOL   = "\r\n";
#else
static const std::string MACHINE_SHELL = "bash";
static const std::string MACHINE_EOL   = "\n";
#endif

// a command of the shell of the machine that prints many short lines
#if defined(_WIN32)
static const std::string MANY_LINES = "1..150 | % { echo x }";
#else
static const std::string MANY_LINES = "for i in $(seq 150); do echo x; done";
#endif

// a call whose client stays
static const auto ALIVE = [] {
    return true;
};

// what the endpoint of the test saw: the system prompt and the tools of each
// request, and how often the server that fails was asked to open a session
static std::mutex               g_mutex;
static std::vector<std::string> g_systems;
static std::vector<std::string> g_tools;
static std::atomic<int>         g_down{ 0 };
// whether the twin server fails every request
static std::atomic<bool>        g_twin_down{ false };
// the messages of each request of the conversation that compacts
static std::vector<std::string> g_compacted;
// whether the endpoint that hangs is asked, whether it took a message
// silent, and whether the laws let them answer
static std::atomic<bool>        g_hanging{ false };
static std::atomic<bool>        g_silent{ false };
static std::atomic<bool>        g_released{ false };

static std::string json(const std::string & s) {
    const std::shared_ptr<yyjson_mut_doc> doc(yyjson_mut_doc_new(nullptr), yyjson_mut_doc_free);
    yyjson_mut_doc_set_root(doc.get(), yyjson_mut_strncpy(doc.get(), s.data(), s.size()));
    const std::shared_ptr<char> text(yyjson_mut_write(doc.get(), 0, nullptr), free);
    return text.get();
}

int main() {
    laws_of("agent_test");
    httplib::Server server;
    // the endpoint: a message go calls bash, a message page calls the config
    // tool of the pages, a tool result answers text
    server.Get("/v1/models", [](const httplib::Request &, httplib::Response & res) {
        res.set_content("{\"data\":[{\"id\":\"m\"}]}", "application/json");
    });
    server.Post("/v1/chat/completions", [](const httplib::Request & req, httplib::Response & res) {
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        yyjson_val *                      root = yyjson_doc_get_root(doc.get());
        std::string                       tools;
        size_t                            i, n;
        yyjson_val *                      t;
        yyjson_arr_foreach(yyjson_obj_get(root, "tools"), i, n, t) {
            tools += std::string(tools.empty() ? "" : " ") +
                     yyjson_get_str(yyjson_obj_get(yyjson_obj_get(t, "function"), "name"));
        }
        yyjson_val *      messages = yyjson_obj_get(root, "messages");
        yyjson_val *      last     = yyjson_arr_get_last(messages);
        const std::string role     = yyjson_get_str(yyjson_obj_get(last, "role"));
        const std::string text     = role == "user" ? yyjson_get_str(yyjson_obj_get(last, "content")) : "";
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_systems.push_back(yyjson_get_str(yyjson_obj_get(yyjson_arr_get(messages, 0), "content")));
            g_tools.push_back(tools);
        }
        // the turns that compact: the summary they ask, empty when the
        // history opens on empty, then the request they fold, answered with
        // the tokens it held, none for quiet; the bodies of the turn that
        // opens on one and asks two kept
        const bool        summary = text.rfind("Summarize this conversation", 0) == 0;
        yyjson_val *      opening = yyjson_obj_get(yyjson_arr_get(messages, 1), "content");
        const std::string first   = yyjson_is_str(opening) ? yyjson_get_str(opening) : "";
        if (summary || text == "two" || text == "quiet") {
            const std::shared_ptr<char> sent(yyjson_val_write(messages, 0, nullptr), free);
            if (summary ? first == "one" : text == "two") {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_compacted.push_back(sent.get());
            }
            const std::string content = summary ? (first == "empty" ? "" : "S") : "done";
            const std::string finish  = summary && first == "cut" ? ",\"finish_reason\":\"length\"" : "";
            const std::string usage   = summary       ? "{\"prompt_tokens\":20,\"completion_tokens\":5}" :
                                        text == "two" ? "{\"prompt_tokens\":130,\"completion_tokens\":10}" :
                                                        "";
            res.set_content("data: {\"choices\":[{\"delta\":{\"content\":\"" + content + "\"}" + finish + "}]}\n\n" +
                                (usage.empty() ? "" : "data: {\"choices\":[],\"usage\":" + usage + "}\n\n") +
                                "data: [DONE]\n\n",
                            "text/event-stream");
            return;
        }
        // a message silent takes the request and answers nothing, not even
        // the head of the answer, until the laws let it
        if (text == "silent") {
            g_silent = true;
            for (int i = 0; i < 1000 && !g_released; i++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            return;
        }
        // the conversation of a message vanish erased once its call streamed
        // into the reply, before the end of the stream
        if (text == "vanish") {
            res.set_chunked_content_provider("text/event-stream", [](size_t, httplib::DataSink & sink) {
                const std::string call =
                    "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":"
                    "\"bash\",\"arguments\":\"{}\"}}]}";
                const std::string chunk = "data: {\"choices\":[{\"delta\":" + call + "}]}\n\n";
                sink.write(chunk.data(), chunk.size());
                std::string id;
                while (id.empty()) {
                    library_each([&](const conversation & c) {
                        for (const conversation_entry & e : c.entries) {
                            if (!e.rounds.empty() && !e.rounds[0].calls.empty() && c.entries[0].text == "vanish") {
                                id = c.id;
                            }
                        }
                    });
                    std::this_thread::yield();
                }
                library_remove({ id });
                const std::string done = "data: [DONE]\n\n";
                sink.write(done.data(), done.size());
                sink.done();
                return true;
            });
            return;
        }
        const std::string delta =
            text == "fold" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"config\","
                "\"arguments\":\"{\\\"description\\\":\\\"x\\\",\\\"lines\\\":\\\"compact\\\"}\"}}]}" :
            text == "twin" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":"
                "\"twin_config\",\"arguments\":\"{}\"}}]}" :
            text == "go" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"bash\",\"arguments\":"
                "\"{\\\"description\\\":\\\"x\\\",\\\"command\\\":\\\"echo hi\\\"}\"}}]}" :
            text == "stream" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"" + MACHINE_SHELL +
                    "\",\"arguments\":"
                    "\"{\\\"description\\\":\\\"x\\\",\\\"command\\\":\\\"echo 1; sleep 1; echo 2\\\"}\"}}]}" :
            text == "long" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"" + MACHINE_SHELL +
                    "\",\"arguments\":"
                    "\"{\\\"description\\\":\\\"x\\\",\\\"command\\\":\\\"" +
                    MANY_LINES + "; sleep 5\\\"}\"}}]}" :
            text == "many" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"" + MACHINE_SHELL +
                    "\",\"arguments\":\"{\\\"description\\\":\\\"x\\\",\\\"command\\\":\\\"" + MANY_LINES +
                    "\\\"}\"}}]}" :
            text == "page" ?
                "{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"client_config\","
                "\"arguments\":\"{\\\"description\\\":\\\"x\\\",\\\"lines\\\":\\\"show version\\\"}\"}}]}" :
                "{\"content\":\"done\"}";
        res.set_content("data: {\"choices\":[{\"delta\":" + delta + "}]}\n\ndata: [DONE]\n\n", "text/event-stream");
    });
    // an MCP server of the 2025 era serving a tool of the name the server
    // serves itself on every machine, a call answering the name it was called
    // by, failing every request while the laws hold it down, and one that
    // fails every request
    server.Post("/twin", [](const httplib::Request & req, httplib::Response & res) {
        if (g_twin_down) {
            res.status = 500;
            res.set_content("down", "text/plain");
            return;
        }
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(req.body.data(), req.body.size(), 0), yyjson_doc_free);
        yyjson_val *                      root   = yyjson_doc_get_root(doc.get());
        const std::string                 method = yyjson_get_str(yyjson_obj_get(root, "method"));
        if (!yyjson_obj_get(root, "id")) {
            res.status = 202;
            return;
        }
        const std::string result =
            method == "initialize" ?
                "\"result\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{}}" :
            method == "tools/list" ?
                "\"result\":{\"tools\":[{\"name\":\"config\",\"inputSchema\":{\"type\":\"object\"}}]}" :
            method == "tools/call" ?
                "\"result\":{\"content\":[{\"type\":\"text\",\"text\":" +
                    json(yyjson_get_str(yyjson_obj_get(yyjson_obj_get(root, "params"), "name"))) + "}]}" :
                "\"error\":{\"code\":-32601,\"message\":\"no such method\"}";
        res.set_content("{\"jsonrpc\":\"2.0\",\"id\":1," + result + "}", "application/json");
    });
    // an endpoint that lists its models two seconds late
    server.Get("/slow/v1/models", [](const httplib::Request &, httplib::Response & res) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        res.set_content("{\"data\":[{\"id\":\"z\"}]}", "application/json");
    });
    // an endpoint that lists its models once the laws let it
    server.Get("/hung/v1/models", [](const httplib::Request &, httplib::Response & res) {
        g_hanging = true;
        for (int i = 0; i < 1000 && !g_released; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        res.set_content("{\"data\":[{\"id\":\"h\"}]}", "application/json");
    });
    server.Post("/down", [](const httplib::Request & req, httplib::Response & res) {
        g_down += req.body.find("\"initialize\"") != std::string::npos;
        res.status = 500;
        res.set_content("down", "text/plain");
    });
    const int         port = server.bind_to_any_port("127.0.0.1");
    std::thread       listening([&] { server.listen_after_bind(); });
    const std::string at = "http://127.0.0.1:" + std::to_string(port);
    server.wait_until_ready();

    const fs::path root = fs::temp_directory_path() / ("agent_test." + std::to_string(std::random_device{}()));
    fs::create_directories(root / "configs");
    std::ofstream(root / "configs" / "startup-config.conf") << "set endpoints url e " << at << "/v1\n"
                                                            << "set chat model e/m\n"
                                                            << "set chat system-prompt 'be brief'\n"
                                                            << "set models compaction-trigger-tokens e/m 100\n"
                                                            << "set models compaction-preserve-steps e/m 2\n"
                                                            << "set mcp url down " << at << "/down\n"
                                                            << "set mcp url twin " << at << "/twin\n";
    laws_factory();
    engine_start((root / "configs").u8string(), "test");
    engine_erasing(agent_erase);
    store_open((root / "conversations").u8string());
    {
        // the keys of the servers of a page, as the core tells what comes next
        engine_run("set mcp url locked http://127.0.0.1:9/a\nset mcp url free http://127.0.0.1:9/b", ENGINE_ADMIN);
        const layer  running = engine_running();
        const reader config(running);
        const auto   under = [&](const char * name) {
            return remote_signature(remote_of(config, "mcp", name, BEARER));
        };
        // every server of the configuration answered, one of them locked
        std::vector<door> shut;
        size_t            locked = 0;
        for (const std::string & name : config.names("mcp")) {
            if (name == "locked") {
                locked = shut.size();
            }
            shut.push_back({ name, under(name.c_str()), name == "locked" ? 401 : 200, name == "locked" });
        }
        const doors_step  first  = doors_next(config, shut, {}, {});
        const doors_step  again  = doors_next(config, shut, {}, { "locked" });
        const doors_step  left   = doors_next(config, shut, { "locked" }, { "free" });
        std::vector<door> down   = shut;
        down[locked].status      = 500;
        const doors_step  failed = doors_next(config, down, {}, { "locked" });
        std::vector<door> open   = shut;
        open[locked]             = { "locked", under("locked"), 200, false };
        const doors_step  took   = doors_next(config, open, {}, { "locked" });
        std::vector<door> moved  = open;
        moved[locked].signature  = "another";
        law(first.ask == "locked" && first.locked &&
                first.why == "The server locked takes no request without its key" && again.ask == "locked" &&
                again.why == "The server locked refused that key" && left.ask.empty() && left.locked &&
                left.keep == words_t{ "free" },
            "a server that takes no request without its key has it asked, again while it refuses the one typed, "
            "until the user gives none");
        law(failed.ask.empty() && !failed.locked && failed.keep.empty() && took.keep == words_t{ "locked" } &&
                !took.again,
            "a server is kept once it serves its tools with the key typed, one that fails otherwise is not");
        law(doors_next(config, moved, {}, { "locked" }).again && doors_next(config, { open[0] }, {}, {}).again,
            "a server named anew while it answered, or not asked, has every server asked again");
        // an item sent through a proxy it did not go through before is to find
        // its route there, when that proxy is a server that is asked
        layer drafted                           = running;
        drafted[stored("mcp proxy", "free")]    = "locked";
        const std::vector<remote_route> through = remote_rerouted("mcp", reader(drafted), config, config.names("mcp"));
        law(through.size() == 1 && through[0].name == "free" && through[0].proxy == "locked" && !through[0].keyed &&
                remote_rerouted("mcp", reader(drafted), reader(drafted), config.names("mcp")).empty() &&
                remote_rerouted("mcp", reader(drafted), config, {}).empty(),
            "an item a batch sends through a new proxy that is asked is to find its route there");
        engine_run("no mcp url locked\nno mcp url free", ENGINE_ADMIN);
    }

    conversation c;
    c.id = random_uuid();
    conversation_entry user;
    user.text = "go";
    conversation_append(c, std::nullopt, user, random_uuid(), clock_now());
    library_create(c);
    const std::string first = c.entries[0].id;
    law(agent_answer(c.id, first).empty(), "a turn starts");
    for (int i = 0; i < 1000 && agent_busy(c.id); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    law(!agent_busy(c.id), "the turn ends");

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        law(g_systems.size() == 2, "the turn takes two rounds, a call then an answer");
        g_systems.resize(2);
        g_tools.resize(2);
        for (size_t r = 0; r < 2; r++) {
            law(g_systems[r] == "be brief",
                "round " + std::to_string(r + 1) + " sends the system prompt alone: " + json(g_systems[r]));
        }
        law(g_down == 1, "a server that fails is asked once in the turn: " + std::to_string(g_down.load()));
        const words_t listed = split(g_tools[0], ' ');
        law(std::count(listed.begin(), listed.end(), "config") == 1 &&
                std::count(listed.begin(), listed.end(), "twin_config") == 1,
            "a tool whose name the server holds goes under its server and its name: " + g_tools[0]);
    }

    // the output of a call of a shell, in the call as it comes, the result
    // taking its place
    if (!job_find(MACHINE_SHELL).empty()) {
        conversation streamed;
        streamed.id = random_uuid();
        conversation_entry asked;
        asked.text = "stream";
        conversation_append(streamed, std::nullopt, asked, random_uuid(), clock_now());
        library_create(streamed);
        const std::string opening = streamed.entries[0].id;
        agent_answer(streamed.id, opening);
        std::optional<conversation_call> running;
        std::optional<conversation_call> ran;
        const auto                       look = [&] {
            library_each([&](const conversation & x) {
                if (x.id == streamed.id && x.entries.size() > 1 && !x.entries[1].rounds.empty() &&
                    !x.entries[1].rounds[0].calls.empty()) {
                    const conversation_call & call = x.entries[1].rounds[0].calls[0];
                    if (!call.ok && !call.result.empty() && !running) {
                        running = call;
                    }
                    if (call.ok) {
                        ran = call;
                    }
                }
            });
        };
        for (int i = 0; i < 1000 && agent_busy(streamed.id); i++) {
            look();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        look();
        law(running && running->result == "1" + MACHINE_EOL,
            "a call of a shell shows its output in the call while it runs");
        law(ran && ran->result.rfind("1" + MACHINE_EOL + "2" + MACHINE_EOL + "Exit code 0", 0) == 0,
            "the result of the call takes its place");
        {
            // the file as the turn left it, nothing else writing it here: the
            // call it held as sent before the tool ran, read back as stopped
            std::ifstream     file(root / "conversations" / (streamed.id + ".json"));
            const std::string held((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            const auto        whole = held.empty() ? std::vector<conversation>{} : conversation_parse(held);
            law(whole.size() == 1 && whole[0].entries.size() == 2 && whole[0].entries[1].rounds.size() == 1 &&
                    whole[0].entries[1].rounds[0].calls.size() == 1 &&
                    whole[0].entries[1].rounds[0].calls[0].result == STOPPED,
                "the file of a conversation holds a call before it reaches its tool");
        }
        store_keep();

        // a call stopped once it showed its output keeps it and the line that
        // says it stopped, within the budget of a call
        engine_run("set tools max-output 120", ENGINE_ADMIN);
        conversation stopped;
        stopped.id = random_uuid();
        asked.text = "long";
        conversation_append(stopped, std::nullopt, asked, random_uuid(), clock_now());
        library_create(stopped);
        const std::string first = stopped.entries[0].id;
        agent_answer(stopped.id, first);
        std::optional<conversation_call> cut;
        const auto                       call = [&] {
            std::optional<conversation_call> out;
            library_each([&](const conversation & x) {
                if (x.id == stopped.id && x.entries.size() > 1 && !x.entries[1].rounds.empty() &&
                    !x.entries[1].rounds[0].calls.empty()) {
                    out = x.entries[1].rounds[0].calls[0];
                }
            });
            return out;
        };
        const size_t printed = 150 * (1 + MACHINE_EOL.size());
        for (int i = 0; i < 1000 && !(call() && call()->result.size() >= printed); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        agent_stop(stopped.id);
        for (int i = 0; i < 1000 && agent_busy(stopped.id); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        cut                      = call();
        const std::string marker = STOPPED;
        law(cut && cut->ok == false && cut->result.size() <= 120 &&
                cut->result.find("bytes hidden from context") != std::string::npos &&
                cut->result.size() >= marker.size() &&
                cut->result.compare(cut->result.size() - marker.size(), marker.size(), marker) == 0,
            "a call stopped once it showed its output keeps it and the line that says it stopped, within the "
            "budget of a call: " +
                (cut ? cut->result : std::string("none")));
        engine_run("no tools max-output", ENGINE_ADMIN);

        // the result of a shell, the line that closes it included, fits the
        // budget of a call, so a client that cuts it again changes nothing
        engine_run("set tools max-output 200", ENGINE_ADMIN);
        conversation many;
        many.id    = random_uuid();
        asked.text = "many";
        conversation_append(many, std::nullopt, asked, random_uuid(), clock_now());
        library_create(many);
        const std::string opening_many = many.entries[0].id;
        agent_answer(many.id, opening_many);
        for (int i = 0; i < 1000 && agent_busy(many.id); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::optional<conversation_call> whole;
        library_each([&](const conversation & x) {
            if (x.id == many.id && x.entries.size() > 1 && !x.entries[1].rounds.empty() &&
                !x.entries[1].rounds[0].calls.empty()) {
                whole = x.entries[1].rounds[0].calls[0];
            }
        });
        law(whole && whole->result.size() <= 200 &&
                whole->result.find("bytes hidden from context") != std::string::npos &&
                whole->result.find("Exit code 0") != std::string::npos,
            "the result of a shell, the line that closes it included, fits the budget of a call: " +
                (whole ? whole->result : std::string("none")));
        engine_run("no tools max-output", ENGINE_ADMIN);
    }

    // the entries of the conversation, as the library holds them
    const auto entries = [&] {
        std::vector<conversation_entry> out;
        library_each([&](const conversation & x) {
            if (x.id == c.id) {
                out = x.entries;
            }
        });
        return out;
    };
    const auto settled = [&] {
        for (int i = 0; i < 1000 && agent_busy(c.id); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return !agent_busy(c.id);
    };
    law(agent_command(c.id, "show version").empty() && settled() && entries().back().role == ROLE_CLI &&
            entries().back().input == "show version" && entries().back().ok &&
            entries().back().output.find("server") != std::string::npos,
        "a line the user types runs on the server, its output after the thread");
    // the number of the question a conversation asks, as its pages read it,
    // the last one seen once none stands
    library_follower watcher;
    std::string      seen;
    const auto       number = [&]() -> uint64_t {
        seen += library_follow(watcher, 0, clock_now());
        const size_t at = seen.rfind("\"question\":");
        return at == std::string::npos ? 0 : std::stoull(seen.substr(at + 11));
    };
    law(agent_command(c.id, "set endpoints url t9 https://example.com/v1").empty(), "a line that asks starts");
    for (int i = 0;
         i < 1000 &&
         !agent_fill(c.id, number(), "{\"action\":\"accept\",\"content\":{\"endpoints url t9\":true}}").empty();
         i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    law(settled() && entries().back().input == "set endpoints url t9 https://example.com/v1" &&
            entries().back().output == "+ set endpoints url t9 https://example.com/v1" &&
            engine_get("endpoints url t9").value_or("") == "https://example.com/v1",
        "a url a line asks to let runs once the user lets it: " + entries().back().output);

    // a message after the thread, a turn answering it; the call of its turn,
    // once it settled
    const auto message = [&](const std::string & text) {
        return acted("send", "{\"id\":" + json_quote(c.id) + ",\"text\":" + json_quote(text) + "}").empty();
    };
    const auto called = [&] {
        const conversation_entry e = entries().back();
        return e.rounds.empty() || e.rounds[0].calls.empty() ? conversation_call{} : e.rounds[0].calls[0];
    };
    // until a question of the kind stands, answered as answer does
    const auto when = [&](const std::function<bool()> & answer) {
        for (int i = 0; i < 1000 && !answer(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    };
    law(message("twin"), "a turn calling a tool served under its server starts");
    when([&] { return agent_grant(c.id, number(), "once").empty(); });
    when([&] { return settled(); });
    law(called().name == "twin_config" && called().ok == true && called().result == "config",
        "a tool served under its server is called by its own name: " + called().result);
    // always sets the tool by its item, its server and the name it gives it,
    // whatever name the model calls it by, and the next call asks nothing
    law(message("twin"), "a turn calling a tool to always let starts");
    when([&] { return agent_grant(c.id, number(), "always").empty(); });
    when([&] { return settled(); });
    law(engine_get("tools use", "twin/config").value_or("") == "always",
        "always sets a tool of an MCP server by its item");
    law(message("twin"), "a turn calling a tool let always starts");
    law(settled() && called().ok == true && called().result == "config",
        "a tool on by its item runs unasked: " + called().result);
    // what a server answers reaches the model within the budget of a call
    engine_run("set tools max-output 2", ENGINE_ADMIN);
    law(message("twin") && (when([&] { return settled(); }), true) && called().result == output_bounded("config", 2),
        "what a server answers past the budget of a call keeps its head and its tail: " + called().result);
    engine_run("no tools max-output", ENGINE_ADMIN);
    // a question that should not stand is refused, so the laws go on
    agent_grant(c.id, number(), "refuse");
    settled();
    engine_run("no tools use twin/config", ENGINE_ADMIN);
    // a tool turned off while its question stands is refused, always writing
    // nothing
    {
        const uint64_t asked = number();
        law(message("twin"), "a turn calling a tool turned off while it asks starts");
        when([&] { return number() > asked; });
        engine_run("set tools use twin/config never", ENGINE_ADMIN);
        when([&] { return agent_grant(c.id, number(), "always").empty(); });
        when([&] { return settled(); });
        law(called().ok == false && called().result == "The user refused the call" &&
                engine_get("tools use", "twin/config").value_or("") == "never",
            "a tool set to never while its question stands is refused: " + called().result);
        engine_run("no tools use twin/config", ENGINE_ADMIN);
    }
    // the server turning its own tool off keeps the name of the tool of the
    // MCP server as it was, so no line of tools use changes what it names
    engine_run("set tools use config never", ENGINE_ADMIN);
    law(message("still"), "a turn with the own tool off starts");
    when([&] { return settled(); });
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const words_t               sent = split(g_tools.back(), ' ');
        law(std::count(sent.begin(), sent.end(), "twin_config") == 1 &&
                std::count(sent.begin(), sent.end(), "config") == 0,
            "a tool turned off keeps its name, the one after it its prefix: " + g_tools.back());
    }
    engine_run("set tools use config always", ENGINE_ADMIN);
    // a tool of an MCP server turned off by its item is never seen
    engine_run("set tools use twin/config never", ENGINE_ADMIN);
    law(message("still"), "a turn with a tool of an MCP server off starts");
    when([&] { return settled(); });
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const words_t               sent = split(g_tools.back(), ' ');
        law(std::count(sent.begin(), sent.end(), "twin_config") == 0,
            "a tool of an MCP server off by its item is not sent: " + g_tools.back());
    }
    engine_run("no tools use twin/config", ENGINE_ADMIN);
    // a server failing once it listed keeps as items the tools it listed last,
    // so a line of tools use still sets them
    g_twin_down = true;
    law(message("twin"), "a turn calling a server gone down starts");
    when([&] { return agent_grant(c.id, number(), "once").empty(); });
    when([&] { return settled(); });
    {
        const std::string set = engine_run("set tools use twin/config ask", ENGINE_ADMIN).text;
        law(set.find("unknown") == std::string::npos,
            "a server that fails keeps the tools it listed last as served: " + set);
    }
    g_twin_down = false;
    // a conversation a line of another erases while its turn waits for the
    // user takes its turn with it
    {
        conversation waiting;
        waiting.id = "waiting-conversation";
        library_create(waiting);
        const bool started = acted("send", "{\"id\":" + json_quote(waiting.id) + ",\"text\":\"twin\"}").empty();
        bool       asked   = false;
        when([&] {
            library_follower look;
            library_follow(look, 0, clock_now());
            const auto held = look.held.find(waiting.id);
            return asked    = held != look.held.end() && !held->second.asking.empty();
        });
        const std::string                 lines = "{\"lines\":\"erase " + waiting.id + "\"}";
        const std::shared_ptr<yyjson_doc> doc(yyjson_read(lines.data(), lines.size(), 0), yyjson_doc_free);
        const engine_typed                yes = {
            { "erase " + waiting.id, ENGINE_YES }
        };
        const std::string erased = tools_config(yyjson_doc_get_root(doc.get()), yes, c.id, ALIVE).text;
        // its id is free again: a conversation that takes it runs a line,
        // which a turn left behind would refuse
        library_create(waiting);
        const std::string line = "{\"id\":" + json_quote(waiting.id) + ",\"input\":\"show version\"}";
        bool              free = false;
        when([&] { return free = acted("command", line).empty(); });
        when([&] { return !agent_busy(waiting.id); });
        law(started && asked && erased.find("- waiting-") == 0 && free,
            "a conversation a line erases while its turn waits for the user takes its turn with it: " + erased);
        // a batch that erased two, one gone since by another hand: the other
        // goes all the same
        agent_erase({ "gone-since", waiting.id });
        library_follower look;
        library_follow(look, 0, clock_now());
        law(look.held.find(waiting.id) == look.held.end(),
            "a conversation a batch erased goes though another it erased went since");
    }
    library_follower page;
    agent_attach();
    agent_attach();
    library_follow(page, 0, clock_now());
    law(message("page"), "a turn calling the pages starts");
    const size_t count = entries().size();
    law(!acted("command", "{\"id\":" + json_quote(c.id) + ",\"input\":\"show version\"}").empty() &&
            entries().size() == count,
        "a line sent while a turn runs is refused, entering nothing");
    when([&] { return agent_grant(c.id, 0, "once") == "question 0 is not the one asked"; });
    law(agent_grant(c.id, 0, "once") == "question 0 is not the one asked",
        "an answer that names another question settles nothing");
    when([&] { return agent_grant(c.id, number(), "once").empty(); });
    std::string asked;
    when([&] {
        asked += library_follow(page, 0, clock_now());
        return asked.find("\"kind\":\"run\",\"lines\":\"show version\"") != std::string::npos;
    });
    law(asked.find("\"lines\":\"show version\"") != std::string::npos, "the call asks the pages to run its lines");
    const uint64_t run = number();
    when([&] { return agent_ran(c.id, run, "! page ran", true).empty(); });
    law(settled() && called().name == "client_config" && called().ok == true && called().result == "! page ran",
        "the first page that answers settles the call: " + called().result);
    law(!agent_ran(c.id, run, "! page ran too", true).empty() && called().result == "! page ran",
        "the answer of another page settles nothing more");
    library_follow(page, 0, clock_now());
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        law(g_tools.back().find("client_config") != std::string::npos,
            "the model sees the tool of the pages: " + g_tools.back());
    }
    agent_detach();
    law(message("page"), "a second turn calling the pages starts");
    when([&] { return agent_grant(c.id, number(), "once").empty(); });
    asked.clear();
    when([&] {
        asked += library_follow(page, 0, clock_now());
        return asked.find("\"kind\":\"run\"") != std::string::npos;
    });
    agent_detach();
    const bool left = settled();
    law(left && called().ok == false && called().result == "No page is attached",
        "the last page that leaves answers the call: " + called().result);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        law(g_tools.back().find("client_config") == std::string::npos,
            "the tool leaves with the last page: " + g_tools.back());
    }

    // a question asked after a turn whose last request held 150 tokens, the
    // first message of the conversation given, its turn once it settled, the
    // turn the page answers the same way for one then two
    const auto compacting = [&](const std::string & opening, const std::string & question) {
        conversation folded;
        folded.id = random_uuid();
        conversation_entry first;
        first.text = opening;
        conversation_append(folded, std::nullopt, first, random_uuid(), clock_now());
        conversation_entry earlier;
        earlier.role = ROLE_ASSISTANT;
        earlier.rounds.emplace_back();
        earlier.rounds[0].text = "first";
        earlier.stats          = conversation_stats{ 1, 1, 1, 150 };
        conversation_append(folded, folded.leaf, earlier, random_uuid(), clock_now());
        conversation_entry asked;
        asked.text = question;
        const std::string ask =
            folded.entries[conversation_append(folded, folded.leaf, asked, random_uuid(), clock_now())].id;
        library_create(folded);
        agent_answer(folded.id, ask);
        for (int i = 0; i < 1000 && agent_busy(folded.id); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        conversation_entry answer;
        library_each([&](const conversation & x) {
            if (x.id == folded.id) {
                answer = x.entries.back();
            }
        });
        return answer;
    };
    const conversation_entry answer = compacting("one", "two");
    {
        std::ifstream            in(COMPACTION);
        std::vector<std::string> golden;
        for (std::string line; std::getline(in, line);) {
            golden.push_back(line);
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        law(golden.size() == 2 && g_compacted == golden,
            "a history compacts into the very bodies the goldens hold: " +
                (g_compacted.empty() ? std::string("none") : g_compacted[0]));
    }
    law(answer.rounds.size() == 2 && answer.rounds[0].text == "S" && answer.rounds[0].kept == 2 &&
            answer.rounds[1].text == "done" && !answer.rounds[1].kept && answer.stats && answer.stats->tokens == 15 &&
            answer.stats->context == 140,
        "the summary is a round of the turn that keeps the preserved steps, the tokens held kept with the turn");
    const conversation_entry empty = compacting("empty", "two");
    law(empty.rounds.empty() && empty.error == std::optional<std::string>("Endpoint e wrote no summary"),
        "a summary that comes back empty fails the turn, the history left as it was");
    const conversation_entry quiet = compacting("silent", "quiet");
    law(quiet.rounds.size() == 2 && quiet.stats && !quiet.stats->context,
        "once folded, the tokens held are those the next request tells");

    // compact runs only in a conversation, the config tool of the agent the
    // one place it takes
    const engine_result               console = engine_run("compact", ENGINE_ADMIN);
    const std::shared_ptr<yyjson_doc> lines(yyjson_read("{\"lines\":\"compact\"}", 19, 0), yyjson_doc_free);
    law(!console.ok && console.text == "% no conversation here" && !console.compact &&
            tools_config(yyjson_doc_get_root(lines.get()), {}, c.id, ALIVE).compact &&
            !tools_config(yyjson_doc_get_root(lines.get()), {}, "", ALIVE).compact,
        "compact runs only in a conversation: " + console.text);
    // show conversations marks the one the batch runs in, and an erase asks
    // the user by the title of the conversation
    const std::shared_ptr<yyjson_doc> listing(yyjson_read("{\"lines\":\"show conversations\"}", 30, 0),
                                              yyjson_doc_free);
    law(tools_config(yyjson_doc_get_root(listing.get()), {}, c.id, ALIVE).text.find("! * " + c.id.substr(0, 8)) !=
                std::string::npos &&
            engine_run("show conversations", ENGINE_ADMIN).text.find("! * ") == std::string::npos,
        "show conversations marks the conversation the batch runs in");
    conversation untitled;
    untitled.id = "untitled-conversation";
    library_create(untitled);
    const engine_result erase = engine_run("erase " + c.id.substr(0, 8), ENGINE_MCP);
    const engine_result bare  = engine_run("erase " + untitled.id, ENGINE_MCP);
    law(erase.asks.size() == 1 && erase.asks[0].question == "erase twin" && bare.asks.size() == 1 &&
            bare.asks[0].question == "erase this conversation",
        "an erase asks for a conversation by its title, else as this conversation: " +
            (erase.asks.empty() ? std::string() : erase.asks[0].question));
    library_remove({ untitled.id });
    // the yes to an erase names the conversations asked about: one that came
    // since has the question asked anew, nothing erased
    {
        const engine_result every = engine_run("erase conversations", ENGINE_MCP);
        conversation        came;
        came.id = "came-since";
        library_create(came);
        const engine_typed yes = {
            { every.asks.empty() ? "" : every.asks[0].key, ENGINE_YES }
        };
        const engine_result since = engine_run("erase conversations", ENGINE_MCP, yes);
        bool                stays = false;
        library_each([&](const conversation & each) { stays = stays || each.id == c.id; });
        law(every.asks.size() == 1 && since.asks.size() == 1 && since.asks[0].key != every.asks[0].key && stays,
            "a yes to an erase erases no conversation that came since its question");
        library_remove({ came.id });
    }
    // a title is a line of the conversation the batch runs in, told as a key
    // that changes is, and no line of a console
    {
        const auto ran = [&](const std::string & lines) {
            const std::string                 args = "{\"lines\":" + json_quote(lines) + "}";
            const std::shared_ptr<yyjson_doc> doc(yyjson_read(args.data(), args.size(), 0), yyjson_doc_free);
            return tools_config(yyjson_doc_get_root(doc.get()), {}, c.id, ALIVE).text;
        };
        const auto titled = [&] {
            std::string title;
            library_each([&](const conversation & each) { title = each.id == c.id ? each.title : title; });
            return title;
        };
        const std::string before = titled();
        const std::string first  = ran("set conversation title A first title\nshow conversation title");
        // the line of the list, which the lines of the change follow
        const bool        listed =
            ran("set conversation title Told at once\nshow conversations").find(" \"Told at once\"\n") !=
            std::string::npos;
        ran("set conversation title A first title");
        const std::string held   = titled();
        const std::string second = ran("set conversation title Second");
        law(first == "set conversation title \"A first title\"\n" +
                         (before.empty() ? "" : "- set conversation title " + quote(before) + "\n") +
                         "+ set conversation title \"A first title\"" &&
                held == "A first title" &&
                second == "- set conversation title \"A first title\"\n+ set conversation title Second" &&
                ran("set conversation title Second") == "! no change" &&
                ran("show conversation title") == "set conversation title Second" && listed,
            "a title names the conversation of its batch once the batch holds: " + first + " / " + second);
        // a page completes the line it types in a conversation by naming it
        httplib::Request  typed;
        httplib::Response words;
        typed.body = "{\"line\":\"set conversation title \",\"id\":" + json_quote(c.id) + "}";
        sync_action(typed, words, "complete");
        const words_t offered = engine_suggest("set conversation title ", c.id);
        law(std::find(offered.begin(), offered.end(), quote(titled())) != offered.end() &&
                engine_suggest("set conversation title ") == words_t{ "<string>" } &&
                words.body == "{\"words\":[" + json_quote(quote(titled())) + ",\"<string>\"]}",
            "a title completes with the one its conversation holds, to change it from there: " + words.body);
        law(engine_run("set conversation title Nowhere", ENGINE_ADMIN).text == "% no conversation here" &&
                ran("set conversation title " + std::string(TITLE_LENGTH + 1, 'x')) ==
                    "% conversation title: a title holds 60 characters at most" &&
                ran("set conversation title " + std::string(TITLE_LENGTH - 1, 'x') + "\xC3\xA9")
                        .find("+ set conversation title") != std::string::npos &&
                titled().size() == TITLE_LENGTH + 1,
            "a title holds 60 characters at most, in a conversation alone");
        ran("set conversation title " + (before.empty() ? std::string("Kept") : before));
    }
    // a batch that asks several things asks them under one question, each on
    // a line of its own as the lines of the batch, the CLI as written
    const std::string batch =
        R"({"lines":"set endpoints url u1 https://a.example/v1\nset endpoints url u2 https://b.example/v1"})";
    const std::shared_ptr<yyjson_doc> two(yyjson_read(batch.data(), batch.size(), 0), yyjson_doc_free);
    const tool_outcome                both = tools_config(yyjson_doc_get_root(two.get()), {}, c.id, ALIVE);
    law(both.asks.size() == 2 &&
            both.text == "Allow this change of the KiSS server " + engine_get("server hostname").value_or("") +
                             "?\nlet endpoints u1 reach https://a.example/v1\nlet endpoints u2 reach "
                             "https://b.example/v1",
        "a batch asks its things under one question, one a line: " + both.text);
    engine_run("set models compaction-preserve-steps e/m 1", ENGINE_ADMIN);
    // the entries of a conversation once its turn ended
    const auto waited = [&](const std::string & id) {
        for (int i = 0; i < 1000 && agent_busy(id); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::vector<conversation_entry> out;
        library_each([&](const conversation & x) {
            if (x.id == id) {
                out = x.entries;
            }
        });
        return out;
    };
    // a turn answered, then the line that asks to compact, the summary it
    // asks the same on the page
    conversation typed;
    typed.id = random_uuid();
    conversation_entry asked_one;
    asked_one.text = "one";
    conversation_append(typed, std::nullopt, asked_one, random_uuid(), clock_now());
    conversation_entry first_reply;
    first_reply.role = ROLE_ASSISTANT;
    first_reply.rounds.emplace_back();
    first_reply.rounds[0].text = "first";
    conversation_append(typed, typed.leaf, first_reply, random_uuid(), clock_now());
    library_create(typed);
    law(agent_command(typed.id, "compact").empty(), "a line that compacts starts");
    std::vector<conversation_entry> after = waited(typed.id);
    {
        std::ifstream in(COMPACT);
        std::string   golden;
        std::getline(in, golden);
        std::lock_guard<std::mutex> lock(g_mutex);
        law(!g_compacted.empty() && g_compacted.back() == golden,
            "a line that compacts asks the summary the page asks: " +
                (g_compacted.empty() ? std::string("none") : g_compacted.back()));
    }
    law(after.size() == 4 && after[2].role == ROLE_CLI && after[2].ok && after[2].output.empty() &&
            after[3].role == ROLE_ASSISTANT && after[3].parent == after[2].id && after[3].compaction &&
            after[3].rounds.size() == 1 && after[3].rounds[0].text == "S" && after[3].rounds[0].kept == 1 &&
            !after[3].error,
        "the summary is written alone after the line that asks it, its entry holding so");
    law(!agent_answer(typed.id, after[2].id).empty() && agent_answer(typed.id, after[3].id).empty(),
        "a summary writes itself again after its line, a line no message to answer");
    after = waited(typed.id);
    law(after.size() == 5 && after[4].parent == after[2].id && after[4].rounds.size() == 1 &&
            after[4].rounds[0].kept == 1,
        "the summary written again enters beside the one it had");
    engine_run("set models compaction-preserve-steps e/m 3", ENGINE_ADMIN);
    law(agent_command(typed.id, "compact").empty(), "a line with nothing to compact starts");
    after = waited(typed.id);
    law(after.back().role == ROLE_ASSISTANT && after.back().rounds.empty() &&
            after.back().error == std::optional<std::string>("Nothing to compact"),
        "a line with nothing to compact fails its turn, asking nothing");
    engine_run("set models compaction-preserve-steps e/m 1", ENGINE_ADMIN);
    // the line dropped, the summary hangs from the answer before it and still
    // writes itself again from there
    acted("drop", "{\"id\":" + json_quote(typed.id) + ",\"entry\":" + json_quote(after[2].id) + "}");
    after = waited(typed.id);
    law(after[2].compaction && after[2].parent == after[1].id && agent_answer(typed.id, after[2].id).empty(),
        "a summary whose line is dropped writes itself again");
    after = waited(typed.id);
    law(after.back().parent == after[1].id && after.back().compaction && after.back().rounds.size() == 1 &&
            after.back().rounds[0].kept == 1 && !after.back().error,
        "a summary whose line is dropped writes itself again after the answer it now follows");
    // a summary whose line was the first entry, dismissed: its retry follows no
    // entry and is refused, the conversation left as it was
    conversation lone;
    lone.id = random_uuid();
    conversation_entry lone_line;
    lone_line.role  = ROLE_CLI;
    lone_line.input = "compact";
    lone_line.ok    = true;
    const std::string line_id =
        lone.entries[conversation_append(lone, std::nullopt, lone_line, random_uuid(), clock_now())].id;
    conversation_entry lone_reply;
    lone_reply.role       = ROLE_ASSISTANT;
    lone_reply.compaction = true;
    lone_reply.error      = "Nothing to compact";
    const std::string reply_id =
        lone.entries[conversation_append(lone, lone.leaf, lone_reply, random_uuid(), clock_now())].id;
    conversation_drop(lone, line_id);
    library_create(lone);
    httplib::Request  retry_req;
    httplib::Response retry_res;
    retry_req.body = "{\"id\":\"" + lone.id + "\",\"entry\":\"" + reply_id + "\"}";
    sync_action(retry_req, retry_res, "retry");
    law(retry_res.status == 400 && retry_res.body.find("follows no entry") != std::string::npos &&
            !agent_busy(lone.id) && waited(lone.id).size() == 1,
        "a retry of a summary that follows no entry is refused: " + std::to_string(retry_res.status) + " " +
            retry_res.body);
    // a summary the output limit cuts fails its turn, never a boundary
    conversation cut;
    cut.id = random_uuid();
    conversation_entry asked_cut;
    asked_cut.text = "cut";
    conversation_append(cut, std::nullopt, asked_cut, random_uuid(), clock_now());
    conversation_append(cut, cut.leaf, first_reply, random_uuid(), clock_now());
    library_create(cut);
    law(agent_command(cut.id, "compact").empty(), "a line whose summary is cut starts");
    after = waited(cut.id);
    law(after.back().compaction && after.back().rounds.empty() &&
            after.back().error == std::optional<std::string>("Endpoint e cut the summary at its output limit"),
        "a summary the output limit cuts fails its turn, never a boundary");
    // the model asks a compaction through its config tool: the history folds
    // before its next request
    conversation folding;
    folding.id = random_uuid();
    conversation_entry fold;
    fold.text = "fold";
    const std::string folded =
        folding.entries[conversation_append(folding, std::nullopt, fold, random_uuid(), clock_now())].id;
    library_create(folding);
    law(agent_answer(folding.id, folded).empty(), "a turn that folds starts");
    after = waited(folding.id);
    law(after.size() == 2 && after[1].rounds.size() == 3 && after[1].rounds[0].calls.size() == 1 &&
            after[1].rounds[0].calls[0].ok == true && after[1].rounds[1].text == "S" && after[1].rounds[1].kept == 1 &&
            after[1].rounds[2].text == "done" && !after[1].error,
        "a batch of the model that compacts folds the history before its next request");
    engine_run("set models compaction-preserve-steps e/m 2", ENGINE_ADMIN);

    library_follower watching;
    library_follow(watching, 0, clock_now());
    const auto resynced = [&] {
        return library_follow(watching, 0, clock_now()).find("{\"set\":[],") == 0;
    };
    engine_run("set endpoints key t9 llama.cpp", ENGINE_ADMIN);
    const bool added = resynced();
    engine_run("set endpoints key t9 sk-new-4321", ENGINE_ADMIN);
    const bool replaced = resynced() && seal_text("llama.cpp sk-new-4321", keychain_secrets()) == "llama.cpp <removed>";
    engine_run("set endpoints url other http://other/v1\nset endpoints key other sk-new-4321", ENGINE_ADMIN);
    const bool shared = library_follow(watching, 0, clock_now()).empty();
    engine_run("no endpoints t9", ENGINE_ADMIN);
    const bool stays =
        library_follow(watching, 0, clock_now()).empty() && seal_text("sk-new-4321", keychain_secrets()) == "<removed>";
    engine_run("no endpoints other", ENGINE_ADMIN);
    law(added && replaced && shared && stays && resynced() &&
            seal_text("sk-new-4321", keychain_secrets()) == "sk-new-4321" &&
            library_follow(watching, 0, clock_now()).empty(),
        "only a change of the active secrets sends a page every conversation again");

    conversation gone;
    gone.id = random_uuid();
    conversation_entry vanish;
    vanish.text = "vanish";
    conversation_append(gone, std::nullopt, vanish, random_uuid(), clock_now());
    library_create(gone);
    const std::string asked_gone = gone.entries[0].id;
    law(agent_answer(gone.id, asked_gone).empty(), "a turn that vanishes starts");
    for (int i = 0; i < 1000 && agent_busy(gone.id); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    bool found = false;
    library_each([&](const conversation & x) { found = found || x.id == gone.id; });
    law(!agent_busy(gone.id) && !found, "a conversation erased once its round streamed stops its turn");

    // a stop ends at once a turn whose endpoint took the request and answers
    // nothing yet
    conversation mute;
    mute.id = random_uuid();
    conversation_entry hush;
    hush.text = "silent";
    conversation_append(mute, std::nullopt, hush, random_uuid(), clock_now());
    library_create(mute);
    const std::string asked_mute = mute.entries[0].id;
    law(agent_answer(mute.id, asked_mute).empty(), "a turn sent to a silent endpoint starts");
    for (int i = 0; i < 500 && !g_silent; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto stopping = std::chrono::steady_clock::now();
    agent_stop(mute.id);
    for (int i = 0; i < 300 && agent_busy(mute.id); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    law(g_silent && !agent_busy(mute.id) && std::chrono::steady_clock::now() - stopping < std::chrono::seconds(1),
        "a stop ends at once a turn whose endpoint answers nothing yet");

#if defined(CPPHTTPLIB_OPENSSL_SUPPORT)
    // a stop ends at once a turn whose endpoint takes the connection and
    // never answers its TLS handshake: a socket that listens, its first
    // byte of ClientHello read to know the turn is in the handshake
    const auto  shy = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in where{};
    where.sin_family      = AF_INET;
    where.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size        = sizeof(where);
    bind(shy, reinterpret_cast<sockaddr *>(&where), sizeof(where));
    listen(shy, 1);
    getsockname(shy, reinterpret_cast<sockaddr *>(&where), &size);
    engine_run("set endpoints url shy https://127.0.0.1:" + std::to_string(ntohs(where.sin_port)) +
                   "/v1\nset chat model shy/x",
               ENGINE_ADMIN);
    conversation shaking;
    shaking.id = random_uuid();
    conversation_entry hello;
    hello.text = "hello";
    conversation_append(shaking, std::nullopt, hello, random_uuid(), clock_now());
    library_create(shaking);
    const std::string asked_shaking = shaking.entries[0].id;
    law(agent_answer(shaking.id, asked_shaking).empty(),
        "a turn sent to an endpoint that never answers its TLS handshake starts");
    const auto peer      = accept(shy, nullptr, nullptr);
    char       client[1] = {};
    const bool shaken    = recv(peer, client, 1, 0) == 1;
    const auto halting   = std::chrono::steady_clock::now();
    agent_stop(shaking.id);
    for (int i = 0; i < 300 && agent_busy(shaking.id); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    law(shaken && !agent_busy(shaking.id) && std::chrono::steady_clock::now() - halting < std::chrono::seconds(1),
        "a stop ends at once a turn whose endpoint never answers its TLS handshake");
#    if defined(_WIN32)
    closesocket(peer);
    closesocket(shy);
#    else
    close(peer);
    close(shy);
#    endif
    engine_run("set chat model e/m\nno endpoints shy", ENGINE_ADMIN);
#endif

    // a stop set before a client is made refuses it, so nothing connects; a
    // stop that comes once the client is made, before its request goes out,
    // which httplib forgets, ends the request at once: a socket that listens
    // is asked for no connection by the first, and never answers the second
    {
        const auto  idle = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in at{};
        at.sin_family      = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t length   = sizeof(at);
        bind(idle, reinterpret_cast<sockaddr *>(&at), sizeof(at));
        listen(idle, 1);
        getsockname(idle, reinterpret_cast<sockaddr *>(&at), &length);
        remote r;
        r.url     = "http://127.0.0.1:" + std::to_string(ntohs(at.sin_port)) + "/v1";
        r.timeout = 30;
        api_stop early;
        early.stop();
        std::string path;
        bool        refused = false;
        try {
            api_client(r, early, path);
        } catch (const api_error & e) {
            refused = std::string(e.what()) == TURN_STOPPED;
        }
        fd_set  ready;
        timeval none{ 0, 0 };
        FD_ZERO(&ready);
        FD_SET(idle, &ready);
        const bool asked = select((int) idle + 1, &ready, nullptr, nullptr, &none) > 0;
        law(refused && !asked, "a stop set before a client is made refuses it, so nothing connects");
        api_stop   late;
        const auto client = api_client(r, late, path);
        late.stop();
        const auto sending = std::chrono::steady_clock::now();
        const auto res     = client->Get(path);
        law(!res && res.error() == httplib::Error::Canceled &&
                std::chrono::steady_clock::now() - sending < std::chrono::seconds(1),
            "a stop that comes before the request of its client goes out ends it at once");
#if defined(_WIN32)
        closesocket(idle);
#else
        close(idle);
#endif
    }

    // a request to a url no client reaches goes nowhere, and tells why
    {
        remote_request nowhere;
        nowhere.method = "GET";
        nowhere.url    = "http://127.0.0.1:99999/v1";
        api_stop          going;
        bool              answered = false;
        const std::string why      = api_send(
            nowhere, going,
            [&](int, const std::string &, const api_headers &) {
                answered = true;
                return true;
            },
            [](const char *, size_t) { return true; });
        law(!answered && why == "a bad port, or https on a build without TLS",
            "a request to a url no client reaches goes nowhere, and tells why");
    }

    // a stop ends at once a request whose body an endpoint stops reading,
    // its client blocked in a send: the endpoint reads the head and a part
    // of the body, then nothing more
    {
        const auto  deaf = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in at{};
        at.sin_family      = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t length   = sizeof(at);
        bind(deaf, reinterpret_cast<sockaddr *>(&at), sizeof(at));
        listen(deaf, 1);
        getsockname(deaf, reinterpret_cast<sockaddr *>(&at), &length);
        remote r;
        r.url     = "http://127.0.0.1:" + std::to_string(ntohs(at.sin_port)) + "/v1";
        r.timeout = 30;
        api_stop          sending;
        std::atomic<bool> sent_out{ false };
        std::thread       uploading([&] {
            std::string path;
            const auto  client = api_client(r, sending, path);
            client->Post(path, std::string(64u << 20, 'x'), "application/octet-stream");
            sent_out = true;
        });
        const auto        peer = accept(deaf, nullptr, nullptr);
#if defined(_WIN32)
        const DWORD wait = 5000;
        setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&wait), sizeof(wait));
#else
        const timeval wait{ 5, 0 };
        setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
#endif
        size_t heard = 0;
        char   piece[65536];
        while (heard < (1u << 20)) {
            const auto n = recv(peer, piece, sizeof(piece), 0);
            if (n <= 0) {
                break;
            }
            heard += (size_t) n;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        const auto halting = std::chrono::steady_clock::now();
        sending.stop();
        for (int i = 0; i < 100 && !sent_out; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        law(heard >= (1u << 20) && sent_out && std::chrono::steady_clock::now() - halting < std::chrono::seconds(1),
            "a stop ends at once a request whose body the endpoint stops reading");
#if defined(_WIN32)
        closesocket(peer);
        closesocket(deaf);
#else
        close(peer);
        close(deaf);
#endif
        uploading.join();
    }

    // what the sources serve: the models of each endpoint, the tools of this
    // server, of the pages and of each MCP server, a source that fails
    // telling why, shown and completed
    const auto has = [](const words_t & all, const std::string & w) {
        return std::find(all.begin(), all.end(), w) != all.end();
    };
    law(engine_run("show models", ENGINE_ADMIN).text ==
            "! endpoints e\nset models compaction-trigger-tokens e/m 100\nset models compaction-preserve-steps e/m 2",
        "show models lists the models every endpoint serves, by endpoint");
    const std::string tools = engine_run("show tools", ENGINE_ADMIN).text;
    const size_t      kiss  = tools.find("! KiSS\n");
    law(kiss != std::string::npos && tools.find("set tools use config always", kiss) < tools.find("! pages", kiss) &&
            tools.find("! pages\nset tools use client_config ask") != std::string::npos &&
            tools.find("! mcp twin\nset tools use twin/config ask") != std::string::npos &&
            tools.find("! mcp down http://") != std::string::npos,
        "show tools lists the tools of this server, of the pages and of each MCP server, one that fails telling why");
    law(engine_run("show models e/", ENGINE_ADMIN).text ==
            "set models compaction-trigger-tokens e/m 100\nset models compaction-preserve-steps e/m 2",
        "show names a model an endpoint serves by a prefix");
    law(has(engine_suggest("set chat model "), "e/m"), "chat model completes with the models the endpoints serve");
    const words_t use = engine_suggest("set tools use ");
    law(has(use, "view") && has(use, "client_config") && has(use, "config") && has(use, "twin/config"),
        "tools use completes with the tools served");
    law(has(engine_suggest("set files shell "), "bash"), "files shell completes with the shells");

    // completion never waits on a source: it answers with what the sources
    // served last, and the answer of a slow one completes the words typed next
    engine_run("set endpoints url slow " + at + "/slow/v1", ENGINE_ADMIN);
    const auto started = std::chrono::steady_clock::now();
    engine_suggest("set chat model ");
    law(std::chrono::steady_clock::now() - started < std::chrono::milliseconds(500),
        "completion answers at once while a source is slow");
    const auto setting = std::chrono::steady_clock::now();
    engine_run("set models seed e/m 1\nset tools max-rounds 10", ENGINE_ADMIN);
    law(std::chrono::steady_clock::now() - setting < std::chrono::milliseconds(500),
        "a set of an item held or of a key without one asks no source");
    bool late = false;
    for (int i = 0; i < 100 && !late; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        late = has(engine_suggest("set chat model "), "slow/z");
    }
    law(late, "completion offers what a slow source serves once it answers");

    // the process ends at once while a source hangs: the refresh in flight,
    // once the one before it answered, stopped and its thread joined
    engine_run("set endpoints url hung " + at + "/hung/v1", ENGINE_ADMIN);
    for (int i = 0; i < 500 && !g_hanging; i++) {
        engine_suggest("set chat model ");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto ending = std::chrono::steady_clock::now();
    quit_all();
    law(g_hanging && std::chrono::steady_clock::now() - ending < std::chrono::seconds(1),
        "the process ends at once while a source hangs");
    g_released = true;

    server.stop();
    listening.join();
    fs::remove_all(root);
    return laws_told();
}
