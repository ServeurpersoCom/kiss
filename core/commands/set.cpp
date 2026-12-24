// set.cpp: set <module> <key> [name] <value>, a set line

#include "engine/moment.h"
#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

#include <algorithm>

static words_t next_set(const completing & c) {
    return schema_next(c.config, c.args, true, false, c.known);
}

// between a server and its item in the name of the item: hf/Qwen
static const char SERVER_SEPARATOR = '/';

// an item a line names: one the draft already holds, one KiSS remembers, or
// one the server it names serves now, that server alone asked; a module
// without items, or any at the start, takes any name
static void admit(context & ctx, const std::string & module, const std::string & item) {
    const auto & remembers = find_module(module)->known;
    if (item.empty() || !remembers || !ctx.wants) {
        return;
    }
    const auto holds = [&](const words_t & names) {
        return std::find(names.begin(), names.end(), item) != names.end();
    };
    if (holds(reader(ctx.draft).names(module))) {
        return;
    }
    const std::string server = item.substr(0, item.find(SERVER_SEPARATOR));
    words_t           known;
    bool              served = false;
    for (const engine_group & g : remembers(reader(engine_asks_draft(ctx.role) ? ctx.draft : *ctx.before))) {
        known.insert(known.end(), g.names.begin(), g.names.end());
        served = served || g.group.substr(g.group.find(' ') + 1) == server;
    }
    if (holds(known)) {
        return;
    }
    std::string failed;
    if (served) {
        const auto * groups = engine_sourced(ctx, module, server);
        if (!groups) {
            return;
        }
        known.clear();
        for (const engine_group & g : *groups) {
            known.insert(known.end(), g.names.begin(), g.names.end());
            failed += g.error.empty() ? "" : ", " + g.group + ": " + g.error;
        }
        if (holds(known)) {
            return;
        }
    }
    fail("unknown " + module + " \"" + item + "\"" + (failed.empty() ? did_you_mean(item, known) : failed));
}

// set server listen-port 9000, an item admitted first. A model may write the
// lines of an MCP client, so a secret never comes in one: set proxies key
// deepwiki, without its value, asks whoever sends it to type it, out of every
// history, and the batch runs again with what they typed
static step_t compile_set(const words_t & args) {
    const key_words   kw   = schema_read(args);
    const engine_kind kind = kw.def->kind;
    const std::string s    = stored(kw.key, kw.item);
    if (kw.rest.empty() && kind != ENGINE_SECRET) {
        throw incomplete();
    }
    const std::string module = kw.module;
    const std::string item   = kw.item;
    if (kw.rest.empty()) {
        const std::string key = kw.key;
        return [s, key, module, item](context & ctx) {
            admit(ctx, module, item);
            const auto typed = ctx.typed.find(s);
            if (typed == ctx.typed.end()) {
                ctx.asks.push_back(s);
                return std::string();
            }
            ctx.draft[s] = schema_parse(key, typed->second);
            return comment("the user typed " + s);
        };
    }
    const std::string value = schema_parse(kw.key, join(kw.rest, " "));
    if (kw.def->moment) {
        const std::string key = kw.key;
        return [key, value, module, item](context & ctx) {
            layer & kept = engine_layer(ctx, module);
            if (ctx.now <= 0) {
                fail("a page may close, only a KiSS server keeps a schedule");
            }
            kept[stored(key, moment_read(item, ctx.now))] = value;
            return std::string();
        };
    }
    return [s, value, kind, module, item](context & ctx) {
        admit(ctx, module, item);
        if (kind == ENGINE_SECRET && ctx.role == ENGINE_MCP) {
            fail(s + " is a secret, a typed value would reach the model -> set " + s + " alone asks the user");
        }
        engine_layer(ctx, module)[s] = value;
        return std::string();
    };
}

static command make_set() {
    command c = { { SET }, true, compile_set, next_set };
    c.usage   = "<key> [name] <value>";
    c.help    = "change a setting";
    c.more    = "To list the settings of a group: help endpoints";
    c.example = R"(set endpoints url hugging-face https://router.huggingface.co/v1
set endpoints key hugging-face
! KiSS then asks the user for the key, out of the chat
set model hugging-face/Qwen/Qwen4-35B-A3B)";
    return c;
}

ENGINE_COMMAND(make_set);
