// shells.cpp: the shells module: a collection of shells, each a command line
// that runs a script read on stdin, with the seconds a run may take and the
// bytes of output it returns; a shell whose program is found nowhere stays
// out, as the log and show shells say

#include "engine/engine.h"
#include "engine/parse.h"
#include "engine/text.h"
#include "lib/job.h"
#include "lib/log.h"

// a shell names a tool, so its name is a word a tool name takes
static std::string validate(const engine_reader & config) {
    for (const std::string & shell : config.names("shells")) {
        if (!plain_word(shell, "_-")) {
            return "shells " + shell + ": a shell name takes a-z, 0-9, _ and - only, as a tool name does";
        }
        if (!config.get("shells command", shell)) {
            return "shells command " + shell + " is not set";
        }
        if (job_argv(config.get("shells command", shell).value_or("")).empty()) {
            return "shells command " + shell + " names no program";
        }
    }
    return "";
}

// what a shell does on this machine: the program it runs, or why it stays out
static std::string found(const engine_reader & config, const std::string & shell) {
    const std::string command = config.get("shells command", shell).value_or("");
    const std::string program = job_find(command);
    return program.empty() ? "left out, " + job_argv(command).front() + " is found nowhere" : "runs " + program;
}

static void apply(const engine_reader & config) {
    for (const std::string & shell : config.names("shells")) {
        log_info("Tools", "Configured shell %s", shell.c_str());
    }
}

static words_t notes(const engine_reader & config, const std::string & shell) {
    return { comment("shell " + shell + " " + found(config, shell)) };
}

static engine_module make_shells() {
    // where a shell runs, the host or a container, a VM, a machine it reaches,
    // is the administrator's: a model never brings a shell back to the host
    engine_key command("command", ENGINE_STRING);
    command.named = true;
    command.admin = true;

    engine_key timeout("timeout", ENGINE_NUMBER);
    timeout.named   = true;
    timeout.min     = 1;
    timeout.max     = ENGINE_SECONDS_MAX;
    timeout.integer = true;
    timeout.reset   = "290";

    command.help  = "the program to start, which reads the commands on its standard input";
    command.takes = "command line";
    command.item  = "shell";
    timeout.help  = "how long a command can run";
    timeout.takes = "seconds";
    timeout.item  = "shell";

    engine_module m;
    m.name     = "shells";
    m.help     = "the shells the model can use, each one a tool";
    m.example  = R"(! a shell on another machine, through ssh
set shells command box "ssh box bash -s")";
    m.keys     = { command, timeout };
    m.validate = validate;
    m.apply    = apply;
    m.notes    = notes;
    return m;
}

ENGINE_MODULE(make_shells);
