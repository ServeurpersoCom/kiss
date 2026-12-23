// log.cpp: one context and one line format for both hosts

#include "lib/log.h"

#include "engine/seal.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <utility>

// the bytes a line holds at most, whatever a peer made it quote, and what
// closes one cut to them
static const size_t      LINE_MAX_BYTES = 1024;
static const std::string CUT            = "...";

static thread_local const log_context * g_current = nullptr;
static std::mutex                       g_lock;
static words_t                          g_keys;

const log_context & log_current() {
    static const log_context empty;
    return g_current ? *g_current : empty;
}

log_scope::log_scope(log_context value) : context(std::move(value)), previous(g_current) {
    g_current = &context;
}

log_scope::~log_scope() {
    g_current = previous;
}

void log_seal(const words_t & secrets) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_keys = secrets;
}

// Blank controls before the terminal, the browser or show logging sees
// them, those UTF-8 writes in two bytes, C2 80 to C2 9F, among them. Never let
// a peer open another line or move the console cursor.
static std::string clean(std::string text) {
    for (size_t i = 0; i < text.size(); i++) {
        const unsigned char c = (unsigned char) text[i];
        if (c < ' ' || c == 127) {
            text[i] = ' ';
        } else if (c == 0xC2 && i + 1 < text.size() && ((unsigned char) text[i + 1] & 0xE0) == 0x80) {
            text[i]     = ' ';
            text[i + 1] = ' ';
        }
    }
    return text;
}

// a line within its bytes, never cut inside a character
static std::string bounded(std::string text) {
    if (text.size() <= LINE_MAX_BYTES) {
        return text;
    }
    size_t end = LINE_MAX_BYTES - CUT.size();
    while (end && ((unsigned char) text[end] & 0xC0) == 0x80) {
        end--;
    }
    return text.substr(0, end) + CUT;
}

static void line(log_level level, const char * module, const char * fmt, va_list args) {
    if (!log_enabled(level)) {
        return;
    }
    va_list copy;
    va_copy(copy, args);
    const int n = vsnprintf(nullptr, 0, fmt, copy);
    va_end(copy);
    if (n < 0) {
        return;
    }
    std::string text((size_t) n, '\0');
    vsnprintf(text.data(), text.size() + 1, fmt, args);
    const log_context & c      = log_current();
    std::string         fields = std::string(LOG_LEVELS[level]) + " ";
    fields += c.origin.source.empty() ? "-" : c.origin.source;
    if (c.origin.request) {
        fields += " req=" + std::to_string(c.origin.request);
    }
    if (!c.conversation.empty()) {
        fields += " c=" + c.conversation;
    }
    if (!c.turn.empty()) {
        fields += " t=" + c.turn;
    }
    if (!c.entry.empty() && c.entry != c.turn) {
        fields += " reply=" + c.entry;
    }
    fields += " " + text;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        fields = seal_text(fields, g_keys);
    }
    log_output(level, module, bounded(clean(std::move(fields))));
}

#define LOG_AT(level)               \
    va_list args;                   \
    va_start(args, fmt);            \
    line(level, module, fmt, args); \
    va_end(args)

void log_at(log_level level, const char * module, const char * fmt, ...) {
    LOG_AT(level);
}

void log_error(const char * module, const char * fmt, ...) {
    LOG_AT(LOG_ERROR);
}

void log_info(const char * module, const char * fmt, ...) {
    LOG_AT(LOG_INFO);
}

void log_debug(const char * module, const char * fmt, ...) {
    LOG_AT(LOG_DEBUG);
}
