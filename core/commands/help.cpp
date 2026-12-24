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
    c.help    = "show the help: a summary, a command or a setting, or everything";
    c.example = R"(! a command
help erase
! a group of settings, then one of them
help endpoints
help endpoints timeout
! the same thing while typing a line
set endpoints ?)";
    return c;
}

ENGINE_COMMAND(make_help);
