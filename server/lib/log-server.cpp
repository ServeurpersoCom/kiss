// log-server.cpp: the log of the server

#include "lib/log-server.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <deque>
#include <mutex>

static std::mutex       g_mutex;
static std::atomic<int> g_level{ LOG_DEBUG };
static log_editor       g_editor{ nullptr, nullptr };

// the last lines, their bytes within g_buffer; until the configuration sets
// it, every line stays, so show logging holds the start of the server
static std::deque<std::string> g_kept;
static size_t                  g_kept_bytes = 0;
static size_t                  g_buffer     = SIZE_MAX;

static void trim_kept() {
    while (!g_kept.empty() && g_kept_bytes > g_buffer) {
        g_kept_bytes -= g_kept.front().size();
        g_kept.pop_front();
    }
}

static void clear() {
    if (g_editor.clear) {
        g_editor.clear();
    }
}

static void draw() {
    if (g_editor.draw) {
        g_editor.draw();
    }
}

bool log_enabled(log_level level) {
    return level <= g_level;
}

static std::string timestamp() {
    using namespace std::chrono;
    const auto        now  = system_clock::now();
    const auto        sec  = time_point_cast<seconds>(now);
    const std::time_t time = system_clock::to_time_t(sec);
    std::tm           utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    char date[32];
    std::strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &utc);
    char ms[16];
    std::snprintf(ms, sizeof(ms), ".%03dZ", (int) duration_cast<milliseconds>(now - sec).count());
    return std::string(date) + ms;
}

void log_output(log_level, const char * module, const std::string & line) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::string           text = "[" + std::string(module) + "] " + timestamp() + " " + line + "\n";
    clear();
    fputs(text.c_str(), stderr);
    fflush(stderr);
    draw();
    if (g_buffer) {
        g_kept.push_back(text);
        g_kept_bytes += text.size();
        trim_kept();
    }
}

void log_level_set(log_level level) {
    g_level = level;
}

void log_buffer_set(size_t bytes) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_buffer = bytes;
    trim_kept();
}

std::string log_buffered() {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::string                 out;
    for (const std::string & l : g_kept) {
        out += l;
    }
    return out;
}

void log_console(const std::string & text) {
    std::lock_guard<std::mutex> lock(g_mutex);
    clear();
    fputs(text.c_str(), stdout);
    fflush(stdout);
    draw();
}

void log_attach(log_editor editor) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_editor = editor;
}

void log_with(const std::function<void()> & f) {
    std::lock_guard<std::mutex> lock(g_mutex);
    f();
}
