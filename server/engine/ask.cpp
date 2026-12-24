// ask.cpp: the batch as the server runs it: the sources of its modules asked
// outside the lock of the engine, and the servers it names asked in the
// background for what they serve

#include "engine/engine.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "lib/clock.h"
#include "lib/library.h"
#include "lib/listing.h"
#include "lib/log.h"
#include "lib/quit.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <ratio>
#include <set>

// the groups the sources of a module serve for a configuration; a source that
// throws fails its module, so an item stays refused
static std::vector<engine_group> sourced(const std::string & module, const std::string & server, const layer & at) {
    log_debug("Engine", "Querying source %s %s", module.c_str(), server.c_str());
    try {
        return find_module(module)->items(reader(at), server);
    } catch (const std::exception & e) {
        return {
            { module, {}, e.what() }
        };
    }
}

// the servers asked in the background now, each as it is named
static std::mutex            g_asking_mutex;
static std::set<std::string> g_asking;

// the servers never asked, and with failed those that failed, asked in threads
// of their own, their answers remembered
static void refresh(bool failed) {
    const layer now = engine_running();
    for (const listing & l : listing_due(reader(now), failed)) {
        const std::string           key = l.module + "\n" + l.server + "\n" + l.signature;
        std::lock_guard<std::mutex> lock(g_asking_mutex);
        if (g_asking.insert(key).second) {
            quit_thread([l, now, key] {
                sourced(l.module, l.server, now);
                std::lock_guard<std::mutex> held(g_asking_mutex);
                g_asking.erase(key);
            });
        }
    }
}

// whether the configuration moved since the servers it names were looked at, as
// it did at the start
static std::atomic<bool> g_moved{ true };

void engine_tend() {
    static auto last = std::chrono::steady_clock::now();
    if (g_moved.exchange(false)) {
        refresh(false);
    }
    const std::chrono::duration<double, std::ratio<60>> pause(std::stod(*engine_get(REFRESH_RETRY)));
    if (pause.count() > 0 && std::chrono::steady_clock::now() - last >= pause) {
        refresh(true);
        last = std::chrono::steady_clock::now();
    }
}

// who lets go the conversations a batch erases, none while no host named
// itself
static std::function<void(const words_t &)> g_erase;

void engine_erasing(std::function<void(const words_t &)> erase) {
    g_erase = std::move(erase);
}

static std::function<engine_told(const engine_message &)> g_send;

void engine_sending(std::function<engine_told(const engine_message &)> send) {
    g_send = std::move(send);
}

// a batch stops without applying anything when a step reads the items of a
// module whose sources have not answered: they are asked here, outside the
// lock of the engine, as they ask over the network, and the batch runs again
// with what they answered
engine_result engine_run(const std::string &           text,
                         engine_role                   role,
                         const engine_typed &          typed,
                         const std::string &           conversation,
                         const std::function<bool()> & alive) {
    engine_answers answers;
    for (;;) {
        engine_wants  wants;
        engine_result r = engine_attempt(text, role, typed, conversation, alive, answers, wants, clock_now());
        if (wants.empty()) {
            g_moved = true;
            // out of the lock of the engine, as the host stops turns that read
            // the configuration
            if (!r.forgot.empty()) {
                if (g_erase) {
                    g_erase(r.forgot);
                } else {
                    library_remove(r.forgot);
                }
            }
            for (const engine_message & m : r.sends) {
                const engine_told told = g_send ? g_send(m) : engine_told{ false, "% no conversation answers here" };
                r.ok                   = r.ok && told.first;
                r.text += (r.text.empty() ? "" : "\n") + told.second;
            }
            return r;
        }
        for (const engine_asked & asked : wants.sources) {
            answers.groups[asked] = sourced(asked.module, asked.server, asked.at);
        }
    }
}

std::vector<std::string> engine_suggest(const std::string & text, const std::string & conversation) {
    return engine_complete(text, {}, conversation);
}
