// models.cpp: the models of the endpoints: the endpoints the configuration
// names, the model list of one as it is asked and read, and the endpoint and
// the model set model names

#include "lib/models.h"

#include "lib/json.h"

#include <cstring>
#include <map>
#include <mutex>

// the command that fixes a key that names no model
static std::string model_fix(const char * key) {
    return std::string("set ") + key + " <endpoint/model>";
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

models_asked models_ask(const endpoint & e) {
    models_asked a;
    a.asked        = e;
    a.sent.method  = "GET";
    a.sent.url     = reply_url(e, e.speaks->models);
    a.sent.headers = reply_headers(e);
    a.sent.timeout = e.server.timeout;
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

// the models each endpoint listed last, by its name, with the signature of the
// remote it was then
struct listed_t {
    std::string signature;
    words_t     ids;
};

static std::mutex                      g_mutex;
static std::map<std::string, listed_t> g_listed;

void models_keep(const endpoint & e, const words_t & ids) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_listed[e.server.name] = { remote_signature(e.server), ids };
}

std::optional<words_t> models_kept(const endpoint & e) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto                  it = g_listed.find(e.server.name);
    return it != g_listed.end() && it->second.signature == remote_signature(e.server) ? std::optional(it->second.ids) :
                                                                                        std::nullopt;
}

std::vector<engine_group> models_known(const engine_reader & config) {
    std::vector<engine_group> out;
    for (const endpoint & e : models_endpoints(config)) {
        const auto   ids = models_kept(e);
        engine_group g   = models_group(e.server.name, ids.value_or(words_t{}), ids ? "" : ENGINE_UNASKED);
        // the models set stand under their endpoint until it is asked
        for (const std::string & item : ids ? words_t{} : config.names("models")) {
            if (starts_with(item, e.server.name + MODEL_SEPARATOR)) {
                g.names.push_back(item);
            }
        }
        out.push_back(g);
    }
    return out;
}

api_named models_end(const models_asked & a, const std::string & unanswered) {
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
    api_named      out;
    const json_doc doc = json_read(a.body);
    if (!doc) {
        throw api_error(e.server.url + " sent a model list that does not read");
    }
    size_t       i, n;
    yyjson_val * m;
    yyjson_arr_foreach(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "data"), i, n, m) {
        yyjson_val * id = yyjson_obj_get(m, "id");
        if (yyjson_is_str(id)) {
            out.emplace_back(yyjson_get_str(id), json_write(m));
        }
    }
    words_t ids;
    for (const auto & listed : out) {
        ids.push_back(listed.first);
    }
    models_keep(e, ids);
    return out;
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
    const size_t cut = chosen.find(MODEL_SEPARATOR);
    for (const endpoint & e : all) {
        if (cut != std::string::npos && chosen.substr(0, cut) == e.server.name) {
            return { e, chosen.substr(cut + std::strlen(MODEL_SEPARATOR)) };
        }
    }
    throw api_error(std::string(key) + " " + chosen + " names no endpoint", model_fix(key));
}

std::string models_named(const engine_reader & config, const char * key) {
    const std::string value = config.get(key).value_or("");
    if (value.empty()) {
        return "";
    }
    for (const std::string & name : config.names("endpoints")) {
        if (starts_with(value, name + MODEL_SEPARATOR)) {
            return "";
        }
    }
    return std::string(key) + " " + value + " names no endpoint -> " + model_fix(key);
}

engine_group models_group(const std::string &              endpoint,
                          const std::vector<std::string> & ids,
                          const std::string &              error) {
    engine_group g{ "endpoints " + endpoint, {}, error };
    for (const std::string & id : ids) {
        g.names.push_back(endpoint + MODEL_SEPARATOR + id);
    }
    return g;
}

std::string models_only(const api_named & list) {
    if (list.size() != 1) {
        throw api_error(std::string(DEFAULT_MODEL) + " is not set", model_fix(DEFAULT_MODEL));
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
