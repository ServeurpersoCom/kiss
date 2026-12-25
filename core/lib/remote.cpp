// remote.cpp: a server an item of a module names, and the rules of such items

#include "lib/remote.h"

#include "engine/keychain.h"
#include "engine/schema.h"
#include "engine/text.h"
#include "lib/json.h"

#include <algorithm>

// the module of the MCP servers, one of which a proxy names, and the key that
// names it
static const char * const SERVERS   = "mcp";
static const char * const PROXY_KEY = "proxy";

// the path of a KiSS server where it proxies a server, beside its MCP
static const char * const PROXY_PATH = "proxy/";

// the headers a client writes itself, which an item never sets
static const char * const OWN_HEADERS[] = { "host", "content-length", "transfer-encoding", "connection" };

// why the headers of an item do not read, Name: value; Name: value, none of
// them the header of its key, empty when they do
static std::string header_problem(const std::string & headers,
                                  const std::string & keyed,
                                  const std::string & module,
                                  const std::string & item) {
    for (const std::string & pair : split(headers, ';')) {
        const std::string h     = trim(pair);
        const size_t      colon = h.find(':');
        if (h.empty()) {
            continue;
        }
        std::string token, none;
        if (colon == std::string::npos || !placement(trim(h.substr(0, colon)), token, none)) {
            return "\"" + h + "\" is not Name: value";
        }
        if (trim(h.substr(colon + 1)).empty()) {
            return "\"" + token + "\" is not Name: value";
        }
        const std::string name = lower(trim(h.substr(0, colon)));
        for (const char * own : OWN_HEADERS) {
            if (name == own) {
                return name + " is written by the client";
            }
        }
        if (name == lower(keyed)) {
            return trim(h.substr(0, colon)) + " is the header " + module + " auth-header " + item + " writes";
        }
    }
    return "";
}

std::pair<std::string, std::string> remote_item(const std::string & item) {
    const size_t cut = item.find(REMOTE_SEPARATOR);
    if (cut == std::string::npos) {
        return {};
    }
    return { item.substr(0, cut), item.substr(cut + 1) };
}

// the module whose items a server of a module serves, each named after it:
// the models of an endpoint, the tools of an MCP server; empty for a module
// that holds no server
static std::string remote_serves(const std::string & module) {
    return module == "endpoints" ? "models" : module == SERVERS ? "tools" : "";
}

void remote_removed(layer & draft, const std::string & module, const std::string & server, const layer * running) {
    const std::string items = remote_serves(module);
    if (items.empty()) {
        return;
    }
    const reader  config(draft);
    const words_t names = config.names(module);
    words_t       keep;
    if (std::find(names.begin(), names.end(), server) != names.end()) {
        if (!running) {
            return;
        }
        keep = reader(*running).names(items);
    }
    for (const std::string & item : config.names(items)) {
        if (remote_item(item).first != server || std::binary_search(keep.begin(), keep.end(), item)) {
            continue;
        }
        // a setting under the one taken back goes too, so a server set
        // again under that name inherits nothing
        for (const std::string & s : item_keys(items, item)) {
            if (below_holds(s)) {
                draft[s] = std::nullopt;
            } else {
                draft.erase(s);
            }
        }
    }
}

std::string remote_rules(const engine_reader &                                   config,
                         const std::string &                                     module,
                         const std::function<std::string(const std::string &)> & fallback) {
    for (const std::string & name : config.names(module)) {
        if (name.find(REMOTE_SEPARATOR) != std::string::npos) {
            return module + " " + name + ": a name cannot contain " + REMOTE_SEPARATOR;
        }
    }
    // a host whose items may go through a KiSS server gives them a proxy key:
    // an item then has a url or a proxy, and its proxy names such a server,
    // another item of the MCP servers that has a url and no proxy itself
    const bool proxied = find_key(module + " " + PROXY_KEY) != nullptr;
    const auto proxy   = [&](const std::string & of, const std::string & name) {
        return proxied ? config.get(of + " " + PROXY_KEY, name) : std::nullopt;
    };
    words_t       unset;
    const words_t names = config.names(module);
    for (const std::string & name : names) {
        if (!config.get(module + " url", name) && !(proxied && proxy(module, name))) {
            unset.push_back(name);
        }
    }
    if (!unset.empty()) {
        return module + " url " + join(unset, " ") + " is not set";
    }
    for (const std::string & name : proxied ? names : words_t{}) {
        const auto through = proxy(module, name);
        if (!through) {
            continue;
        }
        if (module == SERVERS && *through == name) {
            return module + " proxy " + name + " names the server itself";
        }
        if (!config.get(std::string(SERVERS) + " url", *through)) {
            words_t servers;
            for (const std::string & s : config.names(SERVERS)) {
                if (config.get(std::string(SERVERS) + " url", s) && !proxy(SERVERS, s)) {
                    servers.push_back(s);
                }
            }
            return module + " proxy " + name + ": no " + SERVERS + " " + *through +
                   " -> a proxy names the KiSS server holding route " + name + ", one of " + SERVERS + " " +
                   join(servers, " ");
        }
        if (proxy(SERVERS, *through)) {
            return module + " proxy " + name + ": " + SERVERS + " " + *through + " has a proxy itself";
        }
    }
    for (const std::string & name : names) {
        const std::string auth = config.get(module + " auth-header", name).value_or(fallback(name));
        std::string       keyed, scheme;
        if (!placement(auth, keyed, scheme)) {
            return module + " auth-header " + name + ": \"" + auth + "\" is not Header or Header: Scheme";
        }
        const std::string problem =
            header_problem(config.get(module + " headers", name).value_or(""), keyed, module, name);
        if (!problem.empty()) {
            return module + " headers " + name + ": " + problem;
        }
    }
    return "";
}

// the url of a route of a KiSS server, beside its MCP: the url of that MCP,
// what follows its last slash replaced by proxy/<name>, as a browser resolves
// one against the other
static std::string route_url(const std::string & mcp, const std::string & name) {
    const std::string url   = mcp.substr(0, mcp.find_first_of("?#"));
    const size_t      host  = url.find("://");
    const size_t      slash = url.find_last_of('/');
    const bool        bare  = host != std::string::npos && slash < host + 3;
    return (bare ? url + "/" : url.substr(0, slash == std::string::npos ? 0 : slash + 1)) + PROXY_PATH + name;
}

// an item as it names its server itself
static remote direct(const engine_reader & config,
                     const std::string &   module,
                     const std::string &   name,
                     const std::string &   fallback) {
    remote r;
    r.name    = name;
    r.url     = config.get(module + " url", name).value_or("");
    r.keyed   = credential(config, config.get(module + " auth-header", name).value_or(fallback), module, name, r.header,
                           r.value);
    r.headers = config.get(module + " headers", name).value_or("");
    r.timeout = std::stod(*config.get(module + " timeout", name));
    return r;
}

remote remote_of(const engine_reader & config,
                 const std::string &   module,
                 const std::string &   name,
                 const std::string &   fallback) {
    const remote own   = direct(config, module, name, fallback);
    const auto through = find_key(module + " " + PROXY_KEY) ? config.get(module + " " + PROXY_KEY, name) : std::nullopt;
    if (!through) {
        return own;
    }
    // an item with a proxy goes through the route of its name on the KiSS
    // server the proxy names, with the key and the headers of that server, in
    // its own seconds, its own url and key waiting until it goes direct again
    remote r  = direct(config, SERVERS, *through, BEARER);
    r.name    = name;
    r.url     = route_url(r.url, name);
    r.timeout = own.timeout;
    return r;
}

std::string remote_based(const engine_reader & config, const std::string & module) {
    for (const std::string & name : config.names(module)) {
        if (config.get(module + " url", name).value_or("").find_first_of("?#") != std::string::npos) {
            return module + " url " + name + ": a base URL cannot contain ? or #";
        }
    }
    return "";
}

void remote_split(const std::string & url, std::string & host, std::string & path) {
    const size_t slash = url.find('/', url.find("://") + 3);
    host               = url.substr(0, slash);
    path               = slash == std::string::npos ? "/" : url.substr(slash);
}

std::string remote_routed(const std::string & module,
                          const std::string & name,
                          const std::string & proxy,
                          bool                keyed,
                          const std::string & listed) {
    const json_doc doc = json_read(listed);
    size_t         i, n;
    yyjson_val *   route;
    yyjson_arr_foreach(yyjson_obj_get(doc ? yyjson_doc_get_root(doc.get()) : nullptr, "resources"), i, n, route) {
        if (json_text(yyjson_obj_get(route, "uri")) != ROUTE_URI + name) {
            continue;
        }
        if (keyed && !yyjson_is_true(yyjson_obj_get(yyjson_obj_get(route, "_meta"), ROUTE_KEYED_META))) {
            return module + " " + name + " holds a key, route " + name + " of mcp " + proxy +
                   " holds none -> set proxies key " + name + " on mcp " + proxy;
        }
        return "";
    }
    return "mcp " + proxy + " has no route " + name + " -> set proxies url " + name + " <url> on mcp " + proxy;
}

std::vector<remote_route> remote_rerouted(const std::string &              module,
                                          const engine_reader &            config,
                                          const engine_reader &            before,
                                          const std::vector<std::string> & servers) {
    std::vector<remote_route> out;
    for (const std::string & name : config.names(module)) {
        const auto proxy = config.get(module + " proxy", name);
        if (!proxy || proxy == before.get(module + " proxy", name) ||
            std::find(servers.begin(), servers.end(), *proxy) == servers.end()) {
            continue;
        }
        out.push_back({ name, *proxy, config.get(module + " key", name).has_value() });
    }
    return out;
}
