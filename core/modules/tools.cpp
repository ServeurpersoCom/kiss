// tools.cpp: the tools module, which every host runs: every setting of a
// tool the agent of its host calls; a tool of this
// host is named here by its own name, bash, view, as an interface of a
// router is, the name <hostname>_server_bash being how a client sees it, and
// a tool of an MCP server by its item, exa/search; its items, the tools of
// this host, of the pages and of every MCP server, as sources/tools.cpp asks
// them

#include "lib/tools.h"

#include "engine/engine.h"
#include "engine/text.h"

static engine_module make_tools() {
    // the rounds of tool calls a turn takes at most
    engine_key rounds("max-rounds", ENGINE_NUMBER);
    rounds.min     = 1;
    rounds.integer = true;
    rounds.reset   = "1000";

    // the bytes of the text of a call the model reads, its head and its tail
    // sharing them, the bytes between counted
    engine_key output("max-output", ENGINE_NUMBER);
    output.min     = 2;
    output.integer = true;
    output.reset   = "65536";

    // the bytes of the output a call shows while it runs
    engine_key shown("max-shown", ENGINE_NUMBER);
    shown.min     = 0;
    shown.integer = true;
    shown.reset   = "4194304";

    // never, the model does not see the tool; ask, each call asks the user;
    // always, it runs
    engine_key use("use", ENGINE_ENUM);
    use.named  = true;
    use.values = words_t(std::begin(TOOL_USES), std::end(TOOL_USES));
    use.reset  = USE_ASK;
    use.guard  = true;

    rounds.help  = "the rounds of tool calls in a reply at most";
    output.help  = "the text of a call the model reads at most";
    output.takes = "bytes";
    shown.help   = "the text a call shows while it runs at most";
    shown.takes  = "bytes";
    use.help     = "never hides it, ask asks the user at each call, always runs it";
    use.item     = "tool";

    engine_module m;
    m.name    = "tools";
    m.help    = "what the model may use";
    m.more    = "A tool of an MCP server is named by both, exa/web_search_exa.";
    m.example = R"(show tools
set tools use bash ask)";
    m.keys    = { rounds, output, shown, use };
    return m;
}

ENGINE_MODULE(make_tools);
