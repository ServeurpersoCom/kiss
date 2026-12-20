// api.cpp: the client of every endpoint: the model list, and the request of
// a reply sent in the protocol the endpoint speaks

#include "lib/api.h"

#include "engine/text.h"
#include "lib/http.h"
#include "lib/json.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

// the command that fixes a chat model that names no endpoint
static const char * const MODEL_FIX = "set chat model <endpoint/model>";

std::vector<endpoint> api_endpoints(const engine_reader & config) {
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

static std::condition_variable g_woken;

// every stop alive, and whether the process stops them all
static std::mutex           g_stops_mutex;
static std::set<api_stop *> g_stops;
static bool                 g_quit = false;

api_stop::api_stop() {
    std::lock_guard<std::mutex> lock(g_stops_mutex);
    g_stops.insert(this);
    stopped = g_quit;
}

api_stop::~api_stop() {
    std::lock_guard<std::mutex> lock(g_stops_mutex);
    g_stops.erase(this);
}

// the clients of a stop it reaches, the stop marked stopped first, so a
// waiting pause wakes and a request that goes out later refuses to; they are
// stopped outside every lock, as a stop waits for a client that connects
static void reached(api_stop & s, std::vector<std::shared_ptr<httplib::Client>> & out) {
    s.stopped = true;
    std::lock_guard<std::mutex> lock(s.mutex);
    for (const std::weak_ptr<httplib::Client> & c : s.clients) {
        if (const auto client = c.lock()) {
            out.push_back(client);
        }
    }
    g_woken.notify_all();
}

void api_quit() {
    std::vector<std::shared_ptr<httplib::Client>> clients;
    {
        std::lock_guard<std::mutex> lock(g_stops_mutex);
        g_quit = true;
        for (api_stop * s : g_stops) {
            reached(*s, clients);
        }
    }
    for (const auto & client : clients) {
        client->stop();
    }
}

void api_stop::stop() {
    std::vector<std::shared_ptr<httplib::Client>> held;
    reached(*this, held);
    for (const auto & client : held) {
        client->stop();
    }
}

std::shared_ptr<httplib::Client> api_client(const remote & r, api_stop & stop, std::string & path) {
    if (stop.stopped) {
        throw api_error(TURN_STOPPED);
    }
    std::string host;
    remote_split(r.url, host, path);
    const auto client = std::make_shared<httplib::Client>(host);
    if (!client->is_valid()) {
        throw api_error(r.url + " cannot be reached: a bad port, or https on a build without TLS", ENDPOINT_URL_FIX);
    }
    const std::chrono::duration<double> timeout(r.timeout);
    client->set_connection_timeout(timeout);
    client->set_read_timeout(timeout);
    // httplib forgets a stop that comes before its request goes out, so the
    // client stops itself once the request makes its socket, when the stop
    // came by then
    client->set_socket_options([&stop, held = std::weak_ptr<httplib::Client>(client)](socket_t) {
        if (stop.stopped) {
            if (const auto self = held.lock()) {
                self->stop();
            }
        }
    });
    std::lock_guard<std::mutex> lock(stop.mutex);
    stop.clients.erase(std::remove_if(stop.clients.begin(), stop.clients.end(),
                                      [](const std::weak_ptr<httplib::Client> & c) { return c.expired(); }),
                       stop.clients.end());
    stop.clients.push_back(client);
    return client;
}

// the headers of a request as httplib takes them
static httplib::Headers taken(const api_headers & h) {
    return httplib::Headers(h.begin(), h.end());
}

httplib::Headers remote_headers(const remote & r) {
    return taken(remote_carried(r));
}

// the path of a request: the url of the endpoint, its last slash dropped,
// then the path of the protocol
static std::string joined(const std::string & base, const char * path) {
    return base.substr(0, base.find_last_not_of('/') + 1) + path;
}

// the models an endpoint serves, by id, each as its list writes it, JSON
static api_named api_list(const endpoint & e, api_stop & stop) {
    std::string      base;
    const auto       client = api_client(e.server, stop, base);
    httplib::Request req;
    req.method                = "GET";
    req.path                  = joined(base, e.speaks->models);
    req.headers               = taken(reply_headers(e));
    const httplib::Result res = client->send(req);
    if (stop.stopped) {
        throw api_error(TURN_STOPPED);
    }
    if (!res) {
        throw api_error(e.server.url + " does not answer", ENDPOINT_URL_FIX);
    }
    const std::string type = res->get_header_value("Content-Type");
    if (res->status != httplib::StatusCode::OK_200) {
        throw reply_failure(e, res->status, httplib::status_message(res->status), type, res->body);
    }
    if (type.find("json") == std::string::npos) {
        throw api_error(e.server.url + " answers a web page, not an LLM", ENDPOINT_URL_FIX);
    }
    api_named      out;
    const json_doc doc = json_read(res->body);
    size_t         i, n;
    yyjson_val *   m;
    yyjson_arr_foreach(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "data"), i, n, m) {
        yyjson_val * id = yyjson_obj_get(m, "id");
        if (yyjson_is_str(id)) {
            const std::string json = json_write(m);
            out.emplace_back(yyjson_get_str(id), json);
        }
    }
    return out;
}

std::vector<std::string> api_models(const endpoint & e, api_stop & stop) {
    std::vector<std::string> out;
    for (const auto & m : api_list(e, stop)) {
        out.push_back(m.first);
    }
    return out;
}

std::string api_describe(const endpoint & e, const std::string & model, api_stop & stop) {
    static std::mutex                       m;
    static std::map<std::string, api_named> lists;
    const std::string                       id = joined(e.server.url, e.speaks->models) + " " + e.server.value;
    api_named                               all;
    {
        std::lock_guard<std::mutex> lock(m);
        const auto                  it = lists.find(id);
        if (it != lists.end()) {
            all = it->second;
        }
    }
    if (all.empty()) {
        all = api_list(e, stop);
        std::lock_guard<std::mutex> lock(m);
        lists[id] = all;
    }
    for (const auto & listed : all) {
        if (listed.first == model) {
            return listed.second;
        }
    }
    return "";
}

std::pair<endpoint, std::string> api_pick(const std::vector<endpoint> & all,
                                          const std::string &           chosen,
                                          api_stop &                    stop) {
    if (all.empty()) {
        throw api_error("no endpoint yet", ENDPOINT_URL_FIX);
    }
    if (chosen.empty()) {
        const auto models = all.size() == 1 ? api_list(all[0], stop) : api_named{};
        if (models.size() != 1) {
            throw api_error("chat model is not set", MODEL_FIX);
        }
        return { all[0], models[0].first };
    }
    const size_t cut = chosen.find(MODEL_SEPARATOR);
    for (const endpoint & e : all) {
        if (cut != std::string::npos && chosen.substr(0, cut) == e.server.name) {
            return { e, chosen.substr(cut + std::strlen(MODEL_SEPARATOR)) };
        }
    }
    throw api_error("chat model " + chosen + " names no endpoint", MODEL_FIX);
}

std::string api_post(const reply_asked &                                                        asked,
                     api_stop &                                                                 stop,
                     const std::function<bool(int, const std::string &, const std::string &)> & head,
                     const std::function<bool(const char *, size_t)> &                          piece) {
    const endpoint & e = asked.asked;
    std::string      base;
    const auto       client = api_client(e.server, stop, base);
    httplib::Request req;
    req.method           = "POST";
    req.path             = joined(base, e.speaks->path);
    req.headers          = taken(asked.headers);
    req.body             = asked.body;
    req.response_handler = [&](const httplib::Response & res) {
        return head(res.status, httplib::status_message(res.status), res.get_header_value("Content-Type"));
    };
    req.content_receiver = [&](const char * data, size_t n, size_t, size_t) {
        return piece(data, n);
    };
    return httplib::to_string(client->send(req).error());
}

void api_pause(api_stop & stop, double seconds) {
    std::unique_lock<std::mutex> lock(stop.mutex);
    g_woken.wait_for(lock, std::chrono::duration<double>(seconds), [&] { return stop.stopped.load(); });
}
