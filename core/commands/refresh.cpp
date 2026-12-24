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
            // only what a server lists is remembered
            const auto * groups = m.known ? engine_sourced(ctx, m.name) : nullptr;
            if (!groups) {
                continue;
            }
            for (const engine_group & g : *groups) {
                // a group of one word is of this host, which asks nobody for it
                if (g.group.find(' ') == std::string::npos) {
                    continue;
                }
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
        R"(KiSS asks each endpoint for its models and each MCP server for its tools, and remembers the answers. show models and show tools then read them.
Use it after adding a server, or when a server has changed.)";
    c.example = R"(refresh
show models
show tools)";
    return c;
}

ENGINE_COMMAND(make_refresh);
