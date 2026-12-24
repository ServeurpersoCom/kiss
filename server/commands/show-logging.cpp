// show-logging.cpp: show logging, the last lines of the log as server
// log-buffer keeps them, as IOS shows its logging buffer

#include "engine/registry.h"
#include "engine/run.h"
#include "lib/log-server.h"

static step_t compile_show_logging(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "show", "logging" }, args));
    }
    return [](context &) {
        std::string kept = log_buffered();
        if (kept.empty()) {
            return comment("no log kept, server log-buffer is 0 or nothing happened yet");
        }
        kept.pop_back();
        return kept;
    };
}

static command make_show_logging() {
    command c = {
        { "show", "logging" },
        false, compile_show_logging, nullptr
    };
    c.help    = "the last lines of the log";
    c.more    = R"(server log-buffer sets how much is kept, server log-level how much is said.)";
    c.example = R"(show logging | include error)";
    return c;
}

ENGINE_COMMAND(make_show_logging);
