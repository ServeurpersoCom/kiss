#pragma once
// remote.h: a server an item of a module names: its url, the header that
// carries its key, its headers, its seconds, and the rules every such module
// holds

#include "engine/engine.h"
#include "engine/values.h"
#include "lib/protocol.h"

#include <string>
#include <utility>
#include <vector>

// an item as it names its server
struct remote {
    std::string name;
    std::string url;
    // the header that carries the key, when the item has one
    bool        keyed = false;
    std::string header;
    std::string value;
    // Name: value pairs split by ;
    std::string headers;
    double      timeout = 0;
};

// a route a KiSS server publishes as a resource, kiss:proxy/<name>, its _meta
// telling whether the route holds a key
constexpr const char * ROUTE_URI        = "kiss:proxy/";
constexpr const char * ROUTE_KEYED_META = "kiss/keyed";

// an item a batch sends through a proxy: its name, the MCP server its proxy
// names, and whether it holds a key
struct remote_route {
    std::string name;
    std::string proxy;
    bool        keyed = false;
};

// the items of a module the configuration a batch writes sends through a
// proxy they did not go through before, one of the MCP servers of the
// configuration whose servers are asked: each is to find its route there
std::vector<remote_route> remote_rerouted(const std::string &              module,
                                          const engine_reader &            config,
                                          const engine_reader &            before,
                                          const std::vector<std::string> & servers);

// why the item of a module does not go through the proxy it names, empty when
// it does: the KiSS server the proxy names lists, among its resources, as
// JSON, the route of the name of the item, one with a key when the item
// holds one, so the server it names keeps taking what the item sends
std::string remote_routed(const std::string & module,
                          const std::string & name,
                          const std::string & proxy,
                          bool                keyed,
                          const std::string & listed);

// what a request to the server of an item goes with: its url, the header its
// key goes by, its key and its headers; what is kept of a server, its
// session or its tools, stands while this does
inline std::string remote_signature(const remote & r) {
    return r.url + "\n" + (r.keyed ? r.header : "") + "\n" + r.value + "\n" + r.headers;
}

// a request to a remote server as whoever hosts KiSS sends it, the one thing
// a host does on a network: its method, its whole url, its headers, its body,
// and the seconds the server is given to answer; the host hands back the head
// of the answer, its status, what that status says and its headers, then the
// pieces of its body, then how it ended, telling why when no head came
struct remote_request {
    std::string method;
    std::string url;
    api_headers headers;
    std::string body;
    double      timeout = 0;
};

// between a server and what an item names there, a model of an endpoint or a
// tool of an MCP server: hf/Qwen, exa/search; the name of a server holds none
constexpr char REMOTE_SEPARATOR = '/';

// the server an item names, before the first separator, and what it names
// there, both empty for an item that holds none
std::pair<std::string, std::string> remote_item(const std::string & item);

// a server that left a configuration takes what is set of its models or its
// tools with it. With running, a write of that server or of its url: what is
// set of them and no longer in the running-config leaves too
void remote_removed(layer &             draft,
                    const std::string & module,
                    const std::string & server,
                    const layer *       running = nullptr);

// the seconds a server has to list what it serves, whatever a reply or a call
// of it may take, so one that never answers holds nobody
constexpr double LISTING_TIMEOUT = 10;

// the item of a module, its key placed as its auth-header says, else as
// fallback says; on a host that gives the module a proxy key, an item that
// sets it names the route of its name on the KiSS server the proxy names, at
// proxy/<name> beside the MCP of that server, with its key and its headers
remote remote_of(const engine_reader & config,
                 const std::string &   module,
                 const std::string &   name,
                 const std::string &   fallback);

// why the items of a module break its rules: a url not set, unless a host
// that gives the module a proxy key set that one, a proxy that names no KiSS
// server among the MCP servers, an auth-header
// that is neither Header nor Header: Scheme, headers that are no Name: value
// pairs, or that name one the client writes itself or the header of the key;
// empty when they hold
std::string remote_rules(const engine_reader &                                   config,
                         const std::string &                                     module,
                         const std::function<std::string(const std::string &)> & fallback);

// why the url of an item of a module is no base a path follows, an endpoint
// or a route, empty when each is: it holds a ? or a #, which the path would
// come after
std::string remote_based(const engine_reader & config, const std::string & module);

// https://host:port/path as httplib takes it: the part it connects to, then
// the path of every request
void remote_split(const std::string & url, std::string & host, std::string & path);
