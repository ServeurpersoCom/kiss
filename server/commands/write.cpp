// write.cpp: write memory, IOS's way to save, write alone the same: the
// running-config as the batch leaves it kept as the startup-config once the batch
// holds, as copy running-config startup-config writes it and asks it; write
// <module> <key> [name], one key kept alone, the startup-config else as it
// was; write erase, IOS's erase startup-config, as erase does it

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

static const char * const MEMORY = "memory";
static const char * const ERASE  = "erase";

// one key as the running-config holds it, its value, its no line or nothing,
// enters the startup-config, which keeps every other line it had: what a
// batch saves of a configuration it leaves unsaved, a key a server just took
static step_t compile_key(const words_t & args) {
    const key_words kw = schema_read(args);
    if (!kw.rest.empty()) {
        fail(beyond({ "write", kw.key }, kw.rest));
    }
    return [kw](context & ctx) {
        const std::string item = kw.item.empty() ? "" : choose(kw.item, reader(ctx.draft).names(kw.module), kw.module);
        const std::string s    = stored(kw.key, item);
        layer             kept = startup_layer();
        const auto        set  = ctx.draft.find(s);
        if (set == ctx.draft.end()) {
            kept.erase(s);
        } else {
            kept[s] = set->second;
        }
        if (engine_confirmed(ctx, "write " + s, "write " + s + " to " + STARTUP_CONFIG, false)) {
            ctx.copies.push_back({ s, STARTUP_CONFIG, kept });
        }
        return std::string();
    };
}

static step_t compile_write(const words_t & args) {
    if (args.size() > 1) {
        return compile_key(args);
    }
    if (args.size() == 1 && choose(args[0], { MEMORY, ERASE }, "write") == ERASE) {
        const auto [erase, rest] = resolve({ ERASE, STARTUP_CONFIG });
        return erase->compile(rest);
    }
    return [](context & ctx) {
        engine_copy(ctx, RUNNING_CONFIG, STARTUP_CONFIG, ctx.draft);
        return std::string();
    };
}

// memory or erase, or the words of a key
static words_t next_write(const completing & c) {
    words_t out = schema_next(c.config, c.args, false, true, {});
    if (c.args.empty()) {
        out.insert(out.begin(), { MEMORY, ERASE });
    }
    return out;
}

static command make_write() {
    return { { "write" }, false, compile_write, next_write, true };
}

ENGINE_COMMAND(make_write);
