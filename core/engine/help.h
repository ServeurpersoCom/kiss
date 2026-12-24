#pragma once
// help.h: what the CLI tells of itself, read the same by a person and by a
// model: each command, module and key says what it is where it is declared,
// and nothing else lists them

#include "engine/text.h"

#include <optional>

// what help tells of the words after it, or of the line a ? ends: nothing, the
// commands and the modules; all, everything; a command by its path; a module,
// or one of its keys
std::string help_of(const words_t & words);

// the words help takes first: all, the commands, the modules
words_t help_words();

// the words of a line a ? asks the help of, none when the ? is text, the end of
// a value; the line without its filter
std::optional<words_t> help_asked(const std::string & head);

// the commands, modules and keys that say nothing of themselves
words_t help_missing();
