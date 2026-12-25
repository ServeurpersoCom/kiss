// write.cpp: write memory, IOS's way to save, write alone the same: the
// running-config as the batch leaves it kept as the startup-config once the batch
// holds, as copy running-config startup-config writes it and asks it; write
// <module> <key> [name], one key kept alone, write <module> <name>, an item
// whole, the startup-config else as it was; write erase, IOS's erase startup-config, as erase does it

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "lib/remote.h"

#include <algorithm>

static const char * const MEMORY = "memory";
static const char * const ERASE  = "erase";

// what the running-config holds under one stored key, its value, its no line
// or nothing, as the layer kept is to hold it
static void take(layer & kept, const layer & draft, const std::string & s) {
    const auto set = draft.find(s);
    if (set == draft.end()) {
        kept.erase(s);
    } else {
        kept[s] = set->second;
    }
}

// the layer kept once the batch holds, once whoever sends it may write it
static void keep(context & ctx, const std::string & what, const layer & kept) {
    // what stays in the startup-config may still name what the user removed
    const std::string broken = schema_validate(reader(kept));
    if (!broken.empty()) {
        fail(std::string(STARTUP_CONFIG) + ": " + broken);
    }
    if (engine_confirmed(ctx, "write " + what, "write " + what + " to " + STARTUP_CONFIG, false, "wrote")) {
        ctx.copies.push_back({ what, STARTUP_CONFIG, kept });
    }
}

// the items a write names: an item the running-config took back is still
// one the startup-config holds, which lets it go the same way
static words_t items(const layer & draft, const layer & kept, const std::string & module) {
    words_t names = reader(draft).names(module);
    for (const std::string & name : reader(kept).names(module)) {
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    }
    return names;
}

// one key as the running-config holds it enters the startup-config, which
// keeps its other lines but those a server that leaves takes with it: what a
// batch saves of a configuration it leaves unsaved; write <module> <name>
// keeps an item of a collection whole, every key of it in one write, a
// server with the key it just took
static step_t compile_key(const words_t & args) {
    const std::string module = schema_module(args[0]);
    if (find_module(module)->here) {
        fail("no configuration holds the keys of " + module);
    }
    if (args.size() == 2 && collection(module)) {
        // the word names an item, though it reads as a key of the module
        // too: a server may be named key; such a key alone, which misses its
        // name, keeps nothing
        const std::string key   = schema_key_after(module, args[1], false);
        const bool        named = !key.empty() && find_key(module + " " + key)->named;
        if (key.empty() || named) {
            const std::string word = args[1];
            return [module, word, key, named](context & ctx) {
                layer         kept  = startup_layer();
                const words_t names = items(ctx.draft, kept, module);
                const bool    is    = std::find(names.begin(), names.end(), word) != names.end();
                if (named && !is) {
                    fail(module + " " + key + " misses its name");
                }
                const std::string item = choose(word, names, module);
                for (const std::string & s : item_keys(module, item)) {
                    take(kept, ctx.draft, s);
                }
                remote_removed(kept, module, item, &ctx.draft);
                keep(ctx, module + " " + item, kept);
                return std::string();
            };
        }
    }
    const key_words kw = schema_read(args);
    if (!kw.rest.empty()) {
        fail(beyond({ "write", kw.key }, kw.rest));
    }
    return [kw](context & ctx) {
        layer             kept = startup_layer();
        const std::string item = kw.item.empty() ? "" : choose(kw.item, items(ctx.draft, kept, kw.module), kw.module);
        const std::string s    = stored(kw.key, item);
        take(kept, ctx.draft, s);
        remote_removed(kept, kw.module, item, kw.def->kind == ENGINE_URL ? &ctx.draft : nullptr);
        keep(ctx, s, kept);
        return std::string();
    };
}

static step_t compile_write(const words_t & args) {
    if (args.size() > 1) {
        return compile_key(args);
    }
    if (args.size() == 1) {
        const std::string word = pick(args[0], { MEMORY, ERASE }, "write");
        if (word.empty()) {
            return compile_key(args);
        }
        if (word == ERASE) {
            const auto [erase, rest] = resolve({ ERASE, STARTUP_CONFIG });
            return erase->compile(rest);
        }
    }
    return [](context & ctx) {
        engine_copy(ctx, RUNNING_CONFIG, STARTUP_CONFIG, ctx.draft);
        return std::string();
    };
}

// memory or erase, or the words of a key a configuration holds
static words_t next_write(const completing & c) {
    words_t out = schema_next(c.config, c.args, false, true, {});
    if (c.args.empty()) {
        out.erase(std::remove_if(out.begin(), out.end(), [](const std::string & m) { return find_module(m)->here; }),
                  out.end());
        out.insert(out.begin(), { MEMORY, ERASE });
    }
    return out;
}

static command make_write() {
    command c = { { "write" }, false, compile_write, next_write, true };
    c.usage   = "[<key> [name] | <module> <name> | erase]";
    c.help    = "save the settings for the next start";
    c.more    = R"(A setting applies as soon as it is set, but it is lost at the next start if it is not saved.

write: save all the settings
write <key> [name]: save one setting only
write <module> <name>: save one item only, with all its settings
write erase: delete what was saved, so the next start uses the defaults

Removing a server from startup-config removes its model settings or tool permissions too.
Saving a server or its URL also drops settings for models and tools that no longer have any in running-config.)";
    c.example = R"(set model hugging-face/Qwen/Qwen4-35B-A3B
! save the model only
write model
! save one endpoint only, with its url, its key and the rest
write endpoints hugging-face
! save everything
write)";
    return c;
}

ENGINE_COMMAND(make_write);
