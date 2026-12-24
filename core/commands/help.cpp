// help.cpp: help [word], what the CLI tells of itself; a line that ends on ?
// asks the same of its words

#include "engine/help.h"

#include "engine/registry.h"

static step_t compile_help(const words_t & args) {
    const std::string told = help_of(args);
    return [told](context &) {
        return told;
    };
}

static words_t next_help(const completing & c) {
    return c.args.empty() ? help_words() : words_t{};
}

static command make_help() {
    command c = { { "help" }, false, compile_help, next_help };
    c.usage   = "[word] | all";
    c.help    = "this help, or the one of a word";
    c.example = R"(! a command, a module, one key
help erase
help endpoints
help endpoints timeout
! the same, asked from the line being typed
set endpoints ?)";
    return c;
}

ENGINE_COMMAND(make_help);
