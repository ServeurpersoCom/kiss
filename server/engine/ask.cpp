// ask.cpp: the batch as the server runs it: the sources of its modules asked
// outside the lock of the engine, in threads, their answers kept a few
// seconds

#include "engine/engine.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "lib/clock.h"
#include "lib/library.h"
#include "lib/quit.h"

#include <chrono>
#include <mutex>
#include <set>

// the items the sources of a module serve, asked for the running
// configuration as it is, outside the lock, as they ask over the network, and
// kept a few seconds for that configuration, as completion asks them on every
// word typed
static const int SOURCED_KEPT_S = 10;

struct sourced_t {
    layer                                 at;
    std::chrono::steady_clock::time_point when;
    std::vector<engine_group>             groups;
    bool                                  asking = false;
};

static std::mutex                       g_sourced_mutex;
static std::map<std::string, sourced_t> g_sourced;

static bool fresh(const sourced_t & k, const layer & now) {
    return !k.groups.empty() && k.at == now &&
           std::chrono::steady_clock::now() - k.when < std::chrono::seconds(SOURCED_KEPT_S);
}

// the groups the sources of a module serve for a configuration; a source that
// throws fails its module, so an item stays refused
static std::vector<engine_group> groups_of(
    const std::string &                                                     name,
    const std::function<std::vector<engine_group>(const engine_reader &)> & items,
    const layer &                                                           now) {
    try {
        return items(reader(now));
    } catch (const std::exception & e) {
        return {
            { name, {}, e.what() }
        };
    }
}

// the groups the sources serve for a configuration, asked now when the cache
// holds none fresh for it
static std::vector<engine_group> sourced(const engine_module & m, const layer & now) {
    {
        std::lock_guard<std::mutex> lock(g_sourced_mutex);
        const auto                  it = g_sourced.find(m.name);
        if (it != g_sourced.end() && fresh(it->second, now)) {
            log_debug("Engine", "Reusing source %s", m.name.c_str());
            return it->second.groups;
        }
    }
    log_debug("Engine", "Querying source %s", m.name.c_str());
    const std::vector<engine_group> groups = groups_of(m.name, m.items, now);
    std::lock_guard<std::mutex>     lock(g_sourced_mutex);
    sourced_t &                     k = g_sourced[m.name];
    k.at                              = now;
    k.when                            = std::chrono::steady_clock::now();
    k.groups                          = groups;
    return groups;
}

// the groups the cache holds now, whatever their age, a stale cache asked
// again in a thread of its own, as completion never waits on the network: the
// words typed next complete with the answer
static std::vector<engine_group> sourced_now(const engine_module & m) {
    const layer                 now = engine_running();
    std::lock_guard<std::mutex> lock(g_sourced_mutex);
    sourced_t &                 k = g_sourced[m.name];
    if (!fresh(k, now) && !k.asking) {
        k.asking = true;
        quit_thread([name = m.name, items = m.items, now, context = log_current()] {
            const log_scope                 scope(context);
            const std::vector<engine_group> groups = groups_of(name, items, now);
            std::lock_guard<std::mutex>     held(g_sourced_mutex);
            g_sourced[name] = { now, std::chrono::steady_clock::now(), groups, false };
        });
    }
    return k.groups;
}

// the items every module with sources knows now, by module
static engine_known known_items() {
    engine_known out;
    for (const engine_module & m : schema_modules()) {
        if (m.items) {
            for (const engine_group & g : sourced_now(m)) {
                out[m.name].insert(out[m.name].end(), g.names.begin(), g.names.end());
            }
        }
    }
    return out;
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
            answers.groups[asked] = sourced(*find_module(asked.first), asked.second);
        }
    }
}

std::vector<std::string> engine_suggest(const std::string & text, const std::string & conversation) {
    return engine_complete(text, known_items(), {}, conversation);
}
