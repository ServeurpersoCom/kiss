// tools.cpp: the sources of the tools module: the tools of this server, of the
// pages and of every MCP server

#include "lib/tools.h"

#include "engine/engine.h"
#include "engine/keychain.h"
#include "engine/text.h"
#include "lib/api.h"
#include "lib/log.h"
#include "lib/remote.h"
#include "lib/turn.h"

#include <thread>

// the tools of this server, then the one the pages serve, then those of every
// MCP server at once, by server, each asked in a thread of its own, one that
// fails holding why and the tools it listed last, as the agent serves them,
// each tool of an MCP server by its item, <server>/<name>
static std::vector<engine_group> tools_items(const engine_reader & config) {
    std::vector<engine_group> out = {
        { TOOLS_GROUP, {},                    "" },
        { "pages",     { AGENT_CLIENT_TOOL }, "" }
    };
    for (const tool & t : tools_list(config)) {
        out[0].names.push_back(t.suffix);
    }
    const words_t             names = config.names("mcp");
    std::vector<remote>       servers;
    std::vector<engine_group> mcp(names.size());
    for (const std::string & n : names) {
        servers.push_back(remote_of(config, "mcp", n, BEARER));
    }
    std::vector<std::thread> asking;
    for (size_t i = 0; i < servers.size(); i++) {
        asking.emplace_back([&servers, &mcp, i, context = log_current()] {
            const log_scope scope(context);
            try {
                api_stop stop;
                mcp[i] = mcp_group(servers[i].name, mcp_tools(servers[i], stop), "");
            } catch (const std::exception & e) {
                log_error("Engine", "Listing tools of %s failed why=%s", servers[i].name.c_str(), api_why(e).c_str());
                mcp[i] = mcp_group(servers[i].name, mcp_kept(servers[i]), e.what());
            }
        });
    }
    for (std::thread & t : asking) {
        t.join();
    }
    out.insert(out.end(), mcp.begin(), mcp.end());
    return out;
}

// what this server remembers of them, the tool of the pages among them
static std::vector<engine_group> remembered(const engine_reader & config) {
    std::vector<engine_group> out = tools_known(config);
    out.insert(out.begin() + 1, engine_group{ "pages", { AGENT_CLIENT_TOOL }, "" });
    return out;
}

ENGINE_SOURCE("tools", tools_items, remembered);
