// show-running.cpp: show running-config [all]

#include "commands/show.h"
#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

// IOS show running-config: every line the running configuration holds over
// the factory configuration, those of the site of the host among them, as the
// line that sets it; all, every key of every
// module with the value in force, as show <module> lists it, by source
static step_t compile_show_running(const words_t & args) {
    if (!args.empty() && pick(args[0], { ALL }, "word").empty()) {
        fail(beyond({ "show", RUNNING_CONFIG }, args));
    }
    if (args.size() > 1) {
        fail(beyond({ "show", RUNNING_CONFIG, ALL }, words_t(args.begin() + 1, args.end())));
    }
    const bool every = args.size() == 1;
    return [every](context & ctx) {
        if (every) {
            words_t shown;
            for (const std::string & m : module_names()) {
                if (find_module(m)->here) {
                    continue;
                }
                shown.push_back(show_module(reader(ctx.draft), m, "", "", engine_sourced(ctx, m)));
            }
            return join(shown, "\n");
        }
        const words_t lines = layer_lines(over_factory(ctx.draft), false);
        return lines.empty() ? comment("every key is at its default") : join(lines, "\n");
    };
}

static words_t next_show_running(const completing & c) {
    return c.args.empty() ? words_t{ ALL } : words_t{};
}

static command make_show_running() {
    command c = {
        { "show", RUNNING_CONFIG },
        false, compile_show_running, next_show_running
    };
    c.usage   = "[all]";
    c.help    = "show the settings in use now";
    c.more    = "Only the settings that differ from the defaults are listed. With all, every setting is.";
    c.example = R"(show running-config
! every setting about endpoints, defaults included
show running-config all | include endpoints)";
    return c;
}

ENGINE_COMMAND(make_show_running);
