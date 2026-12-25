// models.cpp: the models of the endpoints: the endpoints the configuration
// names, the model list of one as it is asked and read, and the endpoint and
// the model set model names

#include "lib/models.h"

#include "lib/json.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <mutex>

// the command that fixes a key that names no model
static std::string model_fix(const char * key) {
    return std::string("set ") + key + " <endpoint[/model]>";
}

// the endpoint and the model a value names: endpoint/model, or an endpoint
// alone, its one model left for its list to tell
static std::pair<std::string, std::string> named(const std::string & value) {
    return value.find(REMOTE_SEPARATOR) == std::string::npos ? std::make_pair(value, std::string()) :
                                                               remote_item(value);
}

std::vector<endpoint> models_endpoints(const engine_reader & config) {
    std::vector<endpoint> out;
    for (const std::string & name : config.names("endpoints")) {
        endpoint e;
        e.speaks  = api_protocol(config.get("endpoints protocol", name).value_or(""));
        e.server  = remote_of(config, "endpoints", name, e.speaks->key);
        e.retries = std::stoi(*config.get("endpoints max-retries", name));
        e.pause   = std::stod(*config.get("endpoints retry-pause", name));
        out.push_back(e);
    }
    return out;
}

// what KiSS remembers of each endpoint, by its name: what a request to it went
// with, the models it listed last, each as its list writes it, and why it
// failed since, if it did
struct listed_t {
    std::string signature;
    api_named   list;
    std::string why;
};

static std::mutex                      g_mutex;
static std::map<std::string, listed_t> g_listed;
// the number of the last ask each endpoint was sent, every ask numbered, as
// those of an MCP server are: what one asked before answers late replaces
// nothing
static std::map<std::string, uint64_t> g_last;
static uint64_t                        g_asks = 0;

models_asked models_ask(const endpoint & e) {
    models_asked a;
    a.asked        = e;
    a.sent.method  = "GET";
    a.sent.url     = reply_url(e, e.speaks->models);
    a.sent.headers = reply_headers(e);
    a.sent.timeout = std::min(e.server.timeout, LISTING_TIMEOUT);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_last[e.server.name] = a.number = ++g_asks;
    return a;
}

void models_head(models_asked & a, int status, const std::string & said, const api_headers & headers) {
    a.status = status;
    a.said   = said;
    a.type   = api_header(headers, TYPE_HEADER);
}

void models_piece(models_asked & a, const char * piece, size_t n) {
    a.body.append(piece, n);
}

// what is remembered of an endpoint as it is named now, none when it was never
// asked so; read under the lock
static const listed_t * remembered(const endpoint & e) {
    const auto it = g_listed.find(e.server.name);
    return it != g_listed.end() && it->second.signature == remote_signature(e.server) ? &it->second : nullptr;
}

api_named models_kept(const endpoint & e) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const listed_t *            held = remembered(e);
    return held ? held->list : api_named{};
}

std::optional<std::string> models_why(const endpoint & e) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const listed_t *            held = remembered(e);
    return held ? std::optional(held->why) : std::nullopt;
}

void models_forget(const words_t & named) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto it = g_listed.begin(); it != g_listed.end();) {
        it = std::find(named.begin(), named.end(), it->first) == named.end() ? g_listed.erase(it) : std::next(it);
    }
    for (auto it = g_last.begin(); it != g_last.end();) {
        it = std::find(named.begin(), named.end(), it->first) == named.end() ? g_last.erase(it) : std::next(it);
    }
}

std::vector<engine_group> models_known(const engine_reader & config) {
    std::vector<engine_group> out;
    for (const endpoint & e : models_endpoints(config)) {
        words_t ids;
        for (const auto & listed : models_kept(e)) {
            ids.push_back(listed.first);
        }
        engine_group g = models_group(e.server.name, ids, models_why(e).value_or(ENGINE_UNASKED));
        // the models set stand under their endpoint until it lists its own
        for (const std::string & item : !g.error.empty() && g.names.empty() ? config.names("models") : words_t{}) {
            if (remote_item(item).first == e.server.name) {
                g.names.push_back(item);
            }
        }
        out.push_back(g);
    }
    return out;
}

// the models the endpoint answered; throws why it lists none
static api_named read(const models_asked & a, const std::string & unanswered) {
    const endpoint & e = a.asked;
    if (a.status == 0) {
        throw api_error(e.server.url + " does not answer: " + unanswered, ENDPOINT_URL_FIX);
    }
    if (a.status != HTTP_OK) {
        throw reply_failure(e, a.status, a.said, a.type, a.body);
    }
    if (a.type.find("json") == std::string::npos) {
        throw api_error(e.server.url + " answers a web page, not an LLM", ENDPOINT_URL_FIX);
    }
    // a list is an object whose data holds every model, each an object with its
    // id: anything else is no list, so what was listed before stays
    api_named      out;
    const json_doc doc  = json_read(a.body);
    yyjson_val *   data = yyjson_obj_get(doc ? yyjson_doc_get_root(doc.get()) : nullptr, "data");
    size_t         i, n;
    yyjson_val *   m;
    yyjson_arr_foreach(data, i, n, m) {
        yyjson_val * id = yyjson_obj_get(m, "id");
        if (!yyjson_is_str(id)) {
            data = nullptr;
            break;
        }
        out.emplace_back(yyjson_get_str(id), json_write(m));
    }
    if (!yyjson_is_arr(data)) {
        throw api_error(e.server.url + " sent a model list that does not read");
    }
    return out;
}

// what an ask brought is remembered, unless the endpoint was asked again since:
// its list when it came, else why it did not, the list before it staying
static void keep(const models_asked & a, const api_named * list, const std::string & why) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::string &         name = a.asked.server.name;
    if (g_last[name] != a.number) {
        return;
    }
    listed_t & held = g_listed[name];
    if (held.signature != remote_signature(a.asked.server)) {
        held = { remote_signature(a.asked.server), {}, "" };
    }
    if (list) {
        held.list = *list;
    }
    held.why = why;
}

api_named models_end(const models_asked & a, const std::string & unanswered) {
    try {
        const api_named list = read(a, unanswered);
        keep(a, &list, "");
        return list;
    } catch (const std::exception & e) {
        keep(a, nullptr, e.what());
        throw;
    }
}

std::pair<endpoint, std::string> models_pick(const std::vector<endpoint> & all,
                                             const std::string &           chosen,
                                             const char *                  key) {
    if (all.empty()) {
        throw api_error("no endpoint yet", ENDPOINT_URL_FIX);
    }
    if (chosen.empty()) {
        if (all.size() != 1) {
            throw api_error(std::string(DEFAULT_MODEL) + " is not set", model_fix(DEFAULT_MODEL));
        }
        return { all[0], "" };
    }
    const auto [name, model] = named(chosen);
    for (const endpoint & e : all) {
        if (name == e.server.name) {
            return { e, model };
        }
    }
    throw api_error(std::string(key) + " " + chosen + " names no endpoint", model_fix(key));
}

std::string models_lacks(const engine_reader & config, const std::string & value) {
    const auto [endpoint, model] = named(value);
    const words_t names          = config.names("endpoints");
    if (std::find(names.begin(), names.end(), endpoint) == names.end()) {
        return "endpoint";
    }
    // an endpoint alone is written without the separator
    return model.empty() && value != endpoint ? "model" : "";
}

std::string models_named(const engine_reader & config, const char * key) {
    const std::string value = config.get(key).value_or("");
    const std::string lacks = value.empty() ? "" : models_lacks(config, value);
    if (lacks.empty()) {
        return "";
    }
    return std::string(key) + " " + value + " names no " + lacks + " -> " +
           (lacks == "model" ? std::string("set ") + key + " " + named(value).first : model_fix(key));
}

engine_group models_group(const std::string &              endpoint,
                          const std::vector<std::string> & ids,
                          const std::string &              error) {
    engine_group g{ "endpoints " + endpoint, {}, error };
    for (const std::string & id : ids) {
        g.names.push_back(endpoint + REMOTE_SEPARATOR + id);
    }
    return g;
}

std::string models_only(const std::string & endpoint, const api_named & list, const char * key) {
    if (list.size() != 1) {
        throw api_error(
            "endpoint " + endpoint + " lists " + (list.empty() ? "no model" : std::to_string(list.size()) + " models"),
            std::string("set ") + key + " " + endpoint + REMOTE_SEPARATOR + "<model>");
    }
    return list[0].first;
}

std::string models_described(const api_named & list, const std::string & model) {
    for (const auto & listed : list) {
        if (listed.first == model) {
            return listed.second;
        }
    }
    return "";
}
