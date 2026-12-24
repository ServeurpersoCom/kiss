// show-diff.cpp: show diff <config> <config>

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"

// from one configuration to another: the running-config as the batch leaves
// it, the startup-config as it is kept now, or a save
static step_t compile_show_diff(const words_t & args) {
    if (args.size() < 2) {
        throw incomplete();
    }
    if (args.size() > 2) {
        fail(beyond({ "show", "diff", args[0], args[1] }, words_t(args.begin() + 2, args.end())));
    }
    const words_t words = args;
    return [words](context & ctx) {
        const words_t     configs = engine_configs();
        const std::string from    = choose(words[0], configs, "configuration");
        const std::string to      = choose(words[1], configs, "configuration");
        const words_t     lines   = diff(engine_config(ctx, from), engine_config(ctx, to));
        return lines.empty() ? comment("no difference") : join(lines, "\n");
    };
}

static words_t next_show_diff(const completing & c) {
    return c.args.size() < 2 ? engine_configs() : words_t{};
}

static command make_show_diff() {
    command c = {
        { "show", "diff" },
        false, compile_show_diff, next_show_diff
    };
    c.usage   = "<config> <config>";
    c.help    = "compare two configurations";
    c.more    = R"(running-config: the settings in use now
startup-config: the settings saved for the next start
any other name: a save)";
    c.example = R"(! what has changed since the last write
show diff startup-config running-config)";
    return c;
}

ENGINE_COMMAND(make_show_diff);
