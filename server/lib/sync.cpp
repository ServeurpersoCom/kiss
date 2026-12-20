// sync.cpp: the stream of events a page follows the conversations by, and
// the actions of its user as they come over HTTP

#include "lib/sync.h"

#include "engine/engine.h"
#include "engine/keychain.h"
#include "lib/agent.h"
#include "lib/clock.h"
#include "lib/http.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/listener.h"
#include "lib/log.h"
#include "lib/quit.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

// how long a stream waits for a change before it looks whether the page is
// still there, and how long it stays silent at most, an empty message telling
// a page that waits it is still there
static const int TICK_MS = 1000;
static const int IDLE_MS = 15000;

// how long a read waits once its stream is closed: the least a wait takes,
// so a frame the page trickles ends at the first byte not there yet
static const std::chrono::microseconds CLOSED_WAIT{ 1 };

// the one action the server answers beside those of lib/actions: the words
// that complete a line a page types
static const char * const COMPLETE = "complete";

// a page follows the conversations attached, running the lines the agent
// calls the config tool of the pages with while its stream lasts. One thread
// reads what the page sends: its first message, then the answers to the pings
// and its Close, each read waiting a tick at most, and no more once the
// stream is closed, so it ends within a tick of the close, whether the page
// never answers the Close or trickles a frame it never ends; this one waits
// for the first message, sends the events, and closes the stream once the
// page leaves, the listener moves or the process ends
void sync_events(const httplib::Request &                                req,
                 httplib::ws::WebSocket &                                ws,
                 const std::function<std::string(const std::string &)> & admit) {
    const unsigned          epoch = listener_epoch();
    const std::string       from  = req.remote_addr;
    std::mutex              mutex;
    std::condition_variable said;
    std::string             first;
    bool                    heard = false;
    std::atomic<bool>       gone{ false };
    ws.set_read_timeout(std::chrono::milliseconds(TICK_MS));
    std::thread reader([&] {
        std::string message;
        for (httplib::ws::ReadResult r; (r = ws.read(message)) != httplib::ws::Fail && ws.is_open();) {
            if (r == httplib::ws::Timeout) {
                continue;
            }
            std::lock_guard<std::mutex> lock(mutex);
            if (!heard) {
                first = message;
                heard = true;
                said.notify_all();
            }
        }
        std::lock_guard<std::mutex> lock(mutex);
        gone = true;
        said.notify_all();
    });
    const auto  open = [&] {
        return !gone && listener_epoch() == epoch && !quit_ending();
    };
    const auto closing = [&](httplib::ws::CloseStatus status, const std::string & reason) {
        ws.close(status, reason);
        ws.set_read_timeout(CLOSED_WAIT);
        reader.join();
    };
    bool said_first = false;
    {
        std::unique_lock<std::mutex> lock(mutex);
        while (!heard && open()) {
            said.wait_for(lock, std::chrono::milliseconds(TICK_MS));
        }
        said_first = heard;
    }
    const std::string why = said_first ? admit(first) : "the page sent no headers";
    if (!why.empty()) {
        log_error("HTTP", "Refused %s: %s", from.c_str(), why.c_str());
        closing(httplib::ws::CloseStatus::PolicyViolation, why);
        return;
    }
    library_follower f;
    agent_attach();
    log_info("Sync", "%s follows the conversations", from.c_str());
    for (int idle = 0; open();) {
        const std::string events = library_follow(f, TICK_MS, keychain_known(), clock_now());
        idle                     = events.empty() ? idle + TICK_MS : 0;
        if ((!events.empty() || idle >= IDLE_MS) && !ws.send(events)) {
            break;
        }
        idle = idle >= IDLE_MS ? 0 : idle;
    }
    agent_detach();
    closing(httplib::ws::CloseStatus::Normal, "");
    log_info("Sync", "%s leaves", from.c_str());
}

std::string sync_actions() {
    return actions_names() + "|" + COMPLETE;
}

// the words that complete a line being typed, {line} and the id of the
// conversation it is typed in when it is typed in one, answered {words}
static void complete(const httplib::Request & req, httplib::Response & res) {
    const json_doc doc  = json_read(req.body);
    yyjson_val *   line = yyjson_obj_get(doc ? yyjson_doc_get_root(doc.get()) : nullptr, "line");
    if (!yyjson_is_str(line)) {
        res.status = httplib::StatusCode::BadRequest_400;
        res.set_content("the body holds no line\n", TEXT_TYPE);
        return;
    }
    const json_mut   made = json_new();
    yyjson_mut_val * out  = yyjson_mut_obj(made.get());
    yyjson_mut_val * list = yyjson_mut_obj_add_arr(made.get(), out, "words");
    yyjson_mut_doc_set_root(made.get(), out);
    // the line is typed in the conversation the body names, when it names one
    const std::string id = json_text(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "id"));
    for (const std::string & w : engine_suggest(json_text(line), id)) {
        yyjson_mut_arr_add_strncpy(made.get(), list, w.data(), w.size());
    }
    res.set_content(json_write(made), JSON_TYPE);
}

void sync_action(const httplib::Request & req, httplib::Response & res, const std::string & name) {
    if (name == COMPLETE) {
        complete(req, res);
        return;
    }
    const action_done done  = agent_act(name, req.body);
    const std::string named = conversation_shown(done.id);
    if (done.status) {
        log_error("Sync", "%s %s %s: %s", req.remote_addr.c_str(), name.c_str(), named.c_str(), done.why.c_str());
        res.status = done.status;
        res.set_content(done.why + "\n", TEXT_TYPE);
        return;
    }
    log_info("Sync", "%s %s %s", req.remote_addr.c_str(), name.c_str(), named.c_str());
    if (!done.created.empty()) {
        res.set_content("{\"id\":" + json_quote(done.created) + "}", JSON_TYPE);
        return;
    }
    res.status = httplib::StatusCode::NoContent_204;
}
