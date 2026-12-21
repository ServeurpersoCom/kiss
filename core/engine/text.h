#pragma once
// text.h: the words of the engine: the constants of the grammar, the notes a
// line prints and the errors it raises

#include <string>
#include <vector>

using words_t = std::vector<std::string>;

constexpr const char * COMMENT_PREFIX = "!";
// what a secret reads where it would show
constexpr const char * REMOVED        = "<removed>";
constexpr const char * ERROR_PREFIX   = "% ";
// what opens a line of a change: what goes, then what comes
constexpr const char * GONE_PREFIX    = "- ";
constexpr const char * COME_PREFIX    = "+ ";
constexpr const char * PIPE           = "|";
constexpr const char * RUNNING_CONFIG = "running-config";
constexpr const char * STARTUP_CONFIG = "startup-config";
constexpr const char * ALL            = "all";
// the two commands a configuration is written in
constexpr const char * SET            = "set";
constexpr const char * NO             = "no";

// a command that misses words: a lone line lists what may follow instead of
// failing
struct incomplete {};

[[noreturn]] void fail(const std::string & message);

// a line of output that is not a command: a heading, a note, a warning
std::string comment(const std::string & text);

// a word that names what to type where a completion lists it, <name>, and
// whether a word is one
std::string hint(const std::string & what);
bool        hinted(const std::string & word);

std::string lower(std::string s);
// a text as a line to the user opens: command -> Command
std::string capital(std::string s);
bool        starts_with(const std::string & s, const std::string & prefix);
std::string join(const words_t & words, const char * sep);
words_t     split(const std::string & text, char sep);
std::string trim(const std::string & s);

std::string beyond(const words_t & head, const words_t & rest);

// a date to the minute, in the time of the machine, from milliseconds since
// the epoch
std::string local_time(double ms);
