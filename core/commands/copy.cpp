// copy.cpp: copy from a configuration to another: the running-config, the
// startup-config, or a save by its name

#include "engine/archive.h"
#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

// the source names a configuration, a prefix being enough; the target names
// the running-config or the startup-config the same way, else a save by its
// whole name, which it may create. A copy to the running-config replaces the
// draft; another writes its file once the batch holds and, from an MCP
// client, the user says yes
static step_t compile_copy(const words_t & args) {
    if (args.size() < 2) {
        throw incomplete();
    }
    if (args.size() > 2) {
        fail(beyond({ "copy", args[0], args[1] }, words_t(args.begin() + 2, args.end())));
    }
    const std::string word   = args[0];
    const std::string picked = pick(args[1], { RUNNING_CONFIG, STARTUP_CONFIG }, "configuration");
    const std::string to     = picked.empty() ? args[1] : picked;
    if (picked.empty() && !archive_names(to)) {
        fail("\"" + to + "\" is not a save name");
    }
    return [word, to](context & ctx) {
        const std::string from = choose(word, engine_configs(), "configuration");
        if (from == to) {
            fail("copy needs two different configurations");
        }
        const layer copied = engine_config(ctx, from);
        if (to == RUNNING_CONFIG) {
            ctx.draft = copied;
            return std::string();
        }
        engine_copy(ctx, from, to, copied);
        return std::string();
    };
}

static words_t next_copy(const completing & c) {
    words_t names = c.args.size() < 2 ? engine_configs() : words_t{};
    if (c.args.size() == 1) {
        names.push_back(hint("name"));
    }
    return names;
}

static command make_copy() {
    command c = { { "copy" }, false, compile_copy, next_copy, true };
    c.usage   = "<from> <to>";
    c.help    = "replace a configuration with a copy of another";
    c.more    = R"(running-config: the settings in use now
startup-config: the settings saved for the next start
any other name: a save)";
    c.example = R"(! save the settings under the name lab
copy running-config lab
! go back to them later
copy lab running-config)";
    return c;
}

ENGINE_COMMAND(make_copy);
