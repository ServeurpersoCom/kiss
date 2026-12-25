// proxies.cpp: the proxies module: the servers this server proxies, MCP
// servers and LLM endpoints alike, each at proxy/<name> of this server: the
// URL of the server, the key sent to it and the header that carries it, more
// headers, and the seconds the server may stay silent

#include "engine/engine.h"
#include "engine/keychain.h"
#include "engine/parse.h"
#include "engine/text.h"
#include "lib/log.h"
#include "lib/remote.h"

// the seconds a proxied server may stay silent, ten less than the 310 the page
// waits on a call of an MCP server
static const char * const PROXY_TIMEOUT = "300";

// a route is a path of this server, so its name is a word a path takes
static std::string validate(const engine_reader & config) {
    for (const std::string & route : config.names("proxies")) {
        if (!plain_word(route, "_-")) {
            return "proxies " + route + ": a route name takes a-z, 0-9, _ and - only, as a path does";
        }
    }
    const std::string why = remote_based(config, "proxies");
    return !why.empty() ? why :
                          remote_rules(config, "proxies", [](const std::string &) { return std::string(BEARER); });
}

static void apply(const engine_reader & config) {
    for (const std::string & route : config.names("proxies")) {
        log_info("Proxy", "Configured route proxy/%s", route.c_str());
    }
}

// where a client reaches a route
static words_t notes(const engine_reader & config, const std::string & route) {
    return { comment("proxy/" + route + " proxies " + config.get("proxies url", route).value_or("")) };
}

static engine_module make_proxies() {
    engine_key url("url", ENGINE_URL);
    url.named = true;

    engine_key key("key", ENGINE_SECRET);
    key.named = true;

    // the header that carries the key, Header or Header: Scheme
    engine_key auth("auth-header", ENGINE_STRING);
    auth.named = true;
    auth.reset = BEARER;

    engine_key headers("headers", ENGINE_STRING);
    headers.named = true;

    engine_key timeout("timeout", ENGINE_NUMBER);
    timeout.named   = true;
    timeout.min     = 1;
    timeout.max     = ENGINE_SECONDS_MAX;
    timeout.integer = true;
    timeout.reset   = PROXY_TIMEOUT;

    url.help      = "the address of the server to reach";
    key.help      = "its key, which stays here and is not given to the pages";
    auth.help     = "the HTTP header that carries the key";
    auth.takes    = "Header: Scheme";
    headers.help  = "extra HTTP headers, separated by ;";
    headers.takes = "Name: value; ...";
    timeout.help  = "how long to wait when the server sends nothing";
    timeout.takes = "seconds";

    engine_module m;
    m.name = "proxies";
    m.help = "servers that pages reach through this one, without knowing their keys";
    m.more =
        R"(The page then uses the same name, with this server as the way to it. If this server is called backend in the mcp settings of the page, type there:
set endpoints proxy hugging-face backend)";
    m.example  = R"(set proxies url hugging-face https://router.huggingface.co/v1
set proxies key hugging-face)";
    m.keys     = { url, key, auth, headers, timeout };
    m.validate = validate;
    m.apply    = apply;
    m.notes    = notes;
    return m;
}

ENGINE_MODULE(make_proxies);
