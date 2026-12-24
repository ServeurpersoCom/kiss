// changes.cpp: the changes of the library, counted as it tells them

#include "lib/changes.h"

#include "lib/library.h"

#include <chrono>
#include <condition_variable>
#include <mutex>

static std::mutex              g_mutex;
static std::condition_variable g_changed;
static uint64_t                g_changes = 0;

void library_changed() {
    std::lock_guard<std::mutex> lock(g_mutex);
    ++g_changes;
    g_changed.notify_all();
}

uint64_t changes_wait(uint64_t seen, int wait_ms) {
    std::unique_lock<std::mutex> lock(g_mutex);
    g_changed.wait_for(lock, std::chrono::milliseconds(wait_ms), [&] { return g_changes != seen; });
    return g_changes;
}
