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
    timeout.max   = ENGINE_SECONDS_MAX;
    timeout.reset = "310";

    url.help      = "its address";
    key.help      = "its key, if it needs one";
    auth.help     = "the HTTP header that carries the key";
    auth.takes    = "Header: Scheme";
    headers.help  = "extra HTTP headers, separated by ;";
    headers.takes = "Name: value; ...";
    timeout.help  = "how long a tool call can last";
    timeout.takes = "seconds";

    engine_module m;
    m.name     = "mcp";
    m.help     = "the MCP servers, which give tools to the model";
    m.example  = R"(set mcp url exa https://mcp.exa.ai/mcp
! only if the server needs a key: KiSS then asks the user for it
set mcp key exa
! list the tools, then let the model use one without asking
show tools
set tools use exa/web_search_exa always)";
    m.keys     = { url, key, auth, headers, timeout };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_mcp);
