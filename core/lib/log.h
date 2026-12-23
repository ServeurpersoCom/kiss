#pragma once

// log.h: what the core tells whoever hosts it, one line per event, by the
// module that tells it. Only the host knows how to name a source or read UTC.

#include <cstdint>
#include <string>
#include <vector>

// the levels of a line, each printing those before it: what fails, what
// happens, and the detail of it
enum log_level { LOG_ERROR, LOG_INFO, LOG_DEBUG };

// the names of the levels, in a line and in server log-level
constexpr const char * LOG_LEVELS[] = { "error", "info", "debug" };

// A source labels the action, not the socket that happens to read its
// result. A reply and each queued message keep the source that started it.
struct log_origin {
    std::string source;
    uint64_t    request = 0;
};

struct log_context {
    log_origin  origin;
    std::string conversation = {};
    std::string turn         = {};
    std::string entry        = {};
};

const log_context & log_current();

// Restore the caller when a nested action ends. Across a wait, the work
// carries its own context and installs it again on whichever thread runs it.
class log_scope {
    log_context         context;
    const log_context * previous;

  public:
    explicit log_scope(log_context value);
    ~log_scope();
    log_scope(const log_scope &)             = delete;
    log_scope & operator=(const log_scope &) = delete;
};

// Only the running keys, refreshed outside the log path. Logging never takes
// the lock of the engine, which may itself have something to tell.
void log_seal(const std::vector<std::string> & secrets);

// The host selects the level and writes a single line, already sealed and
// opening on its level.
bool log_enabled(log_level level);
void log_output(log_level level, const char * module, const std::string & line);

#if defined(__GNUC__)
#    define LOG_FORMAT(at) __attribute__((format(printf, at, at + 1)))
#else
#    define LOG_FORMAT(at)
#endif

// an event whose level depends on how it ended
void log_at(log_level level, const char * module, const char * fmt, ...) LOG_FORMAT(3);

void log_error(const char * module, const char * fmt, ...) LOG_FORMAT(2);
void log_info(const char * module, const char * fmt, ...) LOG_FORMAT(2);
void log_debug(const char * module, const char * fmt, ...) LOG_FORMAT(2);
