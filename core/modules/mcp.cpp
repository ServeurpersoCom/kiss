// mcp.cpp: the mcp module, which the page runs too: the MCP servers whose
// tools the agent of its host calls: the Streamable HTTP url, the key and the header that carries it, more headers, and the seconds
// a call may take

#include "engine/engine.h"
#include "engine/keychain.h"
#include "lib/remote.h"

static std::string validate(const engine_reader & config) {
    return remote_rules(config, "mcp", [](const std::string &) { return std::string(BEARER); });
}

static engine_module make_mcp() {
    engine_key url("url", ENGINE_URL);
    url.named = true;

    engine_key key("key", ENGINE_SECRET);
    key.named = true;

    // the header that carries the key, Header or Header: Scheme
    engine_key auth("auth-header", ENGINE_STRING);
    auth.named = true;
    auth.reset = BEARER;

    // sent with every request, Name: value pairs split by ;
    engine_key headers("headers", ENGINE_STRING);
    headers.named = true;

    // seconds a call of a tool may take
    engine_key timeout("timeout", ENGINE_NUMBER);
    timeout.named = true;
    timeout.min   = 0.1;
    timeout.reset = "310";

    url.help      = "its address";
    key.help      = "its key";
    auth.help     = "the header that carries the key";
    auth.takes    = "Header: Scheme";
    headers.help  = "more headers, split by ;";
    headers.takes = "Name: value; ...";
    timeout.help  = "how long a call may take";
    timeout.takes = "seconds";

    engine_module m;
    m.name     = "mcp";
    m.help     = "the MCP servers, whose tools the model gets";
    m.example  = R"(set mcp url exa https://mcp.exa.ai/mcp
set mcp key exa
! only for a server with a key: KiSS then asks the user for it
show tools
set tools use exa/web_search_exa always)";
    m.keys     = { url, key, auth, headers, timeout };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_mcp);
