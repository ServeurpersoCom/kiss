// refresh.cpp: refresh, the models of every endpoint and the tools of every MCP
// server asked now: the one command that does, show reading what it brought

#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

static step_t compile_refresh(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "refresh" }, args));
    }
    return [](context & ctx) {
        words_t out;
        for (const engine_module & m : schema_modules()) {
            const auto * groups = engine_sourced(ctx, m.name);
            if (!groups) {
                continue;
            }
            for (const engine_group & g : *groups) {
                const size_t      n    = g.names.size();
                const std::string what = n == 1 ? m.name.substr(0, m.name.size() - 1) : m.name;
                out.push_back(comment(g.group + " " + (g.error.empty() ? std::to_string(n) + " " + what : g.error)));
            }
        }
        return out.empty() ? comment("no endpoint nor MCP server yet") : join(out, "\n");
    };
}

static command make_refresh() {
    command c = { { "refresh" }, false, compile_refresh, nullptr };
    c.help    = "ask the servers again for their models and their tools";
    c.more =
        R"(KiSS already asks them when it starts, when you add one, and every refresh-retry minutes when one did not answer.
Use refresh when a server has changed: it asks them all now.)";
    c.example = R"(refresh
show models
show tools)";
    return c;
}

ENGINE_COMMAND(make_refresh);
