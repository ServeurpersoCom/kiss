// show-startup.cpp: show startup-config

#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

// what the host starts with, as it is kept now, over what its site sets
static step_t compile_show_startup(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "show", STARTUP_CONFIG }, args));
    }
    return [](context &) {
        const words_t lines = layer_lines(over_factory(startup_layer()), false);
        return lines.empty() ? comment("every key is at its default") : join(lines, "\n");
    };
}

static command make_show_startup() {
    command c = {
        { "show", STARTUP_CONFIG },
        false, compile_show_startup, nullptr
    };
    c.help = "show the settings saved for the next start";
    c.more = "They are saved with write. Until then, KiSS starts with its defaults.";
    return c;
}

ENGINE_COMMAND(make_show_startup);
