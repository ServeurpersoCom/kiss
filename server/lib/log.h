#pragma once

// log.h: what the core tells whoever hosts it, one line per event, by the
// module that tells it: a server prints it, a page keeps what fails

// the levels of a line, each printing those before it: what fails, what
// happens, and the detail of it
enum log_level { LOG_ERROR, LOG_INFO, LOG_DEBUG };

#if defined(__GNUC__)
#    define LOG_FORMAT __attribute__((format(printf, 2, 3)))
#else
#    define LOG_FORMAT
#endif

void log_error(const char * module, const char * fmt, ...) LOG_FORMAT;
void log_info(const char * module, const char * fmt, ...) LOG_FORMAT;
void log_debug(const char * module, const char * fmt, ...) LOG_FORMAT;
