// api.cpp: the client of every remote server: the stop of a request, the
// request sent, and the model list of an endpoint, the tools of an MCP server
// and a call of one waited for

#include "lib/api.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>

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

// why no client reaches a url
static const char * const UNREACHED = "a bad port, or https on a build without TLS";

// a client of a url, the seconds it gives its server, which the stop stops
// and which lives no longer than the stop, path the path of the url; none
// once the stop is set, or when no client reaches the url, why telling which
static std::shared_ptr<httplib::Client> made(const std::string & url,
                                             double              timeout,
                                             api_stop &          stop,
                                             std::string &       path,
                                             std::string &       why) {
    if (stop.stopped) {
        why = TURN_STOPPED;
        return nullptr;
    }
    std::string host;
    remote_split(url, host, path);
    const auto client = std::make_shared<httplib::Client>(host);
    if (!client->is_valid()) {
        why = UNREACHED;
        return nullptr;
    }
    const std::chrono::duration<double> waited(timeout);
    client->set_connection_timeout(waited);
    client->set_read_timeout(waited);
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

std::shared_ptr<httplib::Client> api_client(const remote & r, api_stop & stop, std::string & path) {
    std::string why;
    const auto  client = made(r.url, r.timeout, stop, path, why);
    if (!client && why == TURN_STOPPED) {
        throw api_error(why);
    }
    if (!client) {
        throw api_error(r.url + " cannot be reached: " + why, ENDPOINT_URL_FIX);
    }
    return client;
}

// the headers of a request as httplib takes them
static httplib::Headers taken(const api_headers & h) {
    return httplib::Headers(h.begin(), h.end());
}

httplib::Headers remote_headers(const remote & r) {
    return taken(remote_carried(r));
}

std::string api_send(const remote_request &                                                     sent,
                     api_stop &                                                                 stop,
                     const std::function<bool(int, const std::string &, const api_headers &)> & head,
                     const std::function<bool(const char *, size_t)> &                          piece) {
    std::string path, why;
    const auto  client = made(sent.url, sent.timeout, stop, path, why);
    if (!client) {
        return why;
    }
    httplib::Request req;
    req.method           = sent.method;
    req.path             = path;
    req.headers          = taken(sent.headers);
    req.body             = sent.body;
    req.response_handler = [&](const httplib::Response & res) {
        return head(res.status, httplib::status_message(res.status),
                    api_headers(res.headers.begin(), res.headers.end()));
    };
    req.content_receiver = [&](const char * data, size_t n, size_t, size_t) {
        return piece(data, n);
    };
    return httplib::to_string(client->send(req).error());
}

std::vector<std::string> api_models(const endpoint & e, api_stop & stop) {
    models_asked      asked      = models_ask(e);
    const std::string unanswered = api_send(
        asked.sent, stop,
        [&](int status, const std::string & said, const api_headers & headers) {
            models_head(asked, status, said, headers);
            return true;
        },
        [&](const char * piece, size_t n) {
            models_piece(asked, piece, n);
            return true;
        });
    if (stop.stopped) {
        throw api_error(TURN_STOPPED);
    }
    std::vector<std::string> out;
    for (const auto & m : models_end(asked, unanswered)) {
        out.push_back(m.first);
    }
    return out;
}

// an MCP server asked, driven until it is done: each exchange it awaits
// sent, the user answering each input it asks them; throws why it fails
static void driven(mcp_asked & m, api_stop & stop, const mcp_answer & answer, const tool_partial & partial) {
    while (m.state != MCP_DONE) {
        if (m.state == MCP_ASKING) {
            mcp_answered(m, answer(mcp_input(m)));
            continue;
        }
        const std::string unanswered = api_send(
            m.exchange.sent, stop,
            [&](int status, const std::string & said, const api_headers & headers) {
                return mcp_head(m, status, said, headers);
            },
            [&](const char * piece, size_t n) { return mcp_piece(m, piece, n, partial); });
        if (stop.stopped) {
            throw api_error(TURN_STOPPED);
        }
        mcp_end(m, unanswered);
    }
}

std::vector<mcp_tool> mcp_tools(const remote & r, api_stop & stop) {
    mcp_asked m = mcp_ask(r);
    driven(m, stop, nullptr, nullptr);
    return m.tools;
}

mcp_outcome mcp_call(const remote &       r,
                     const std::string &  name,
                     const std::string &  args,
                     api_stop &           stop,
                     const mcp_answer &   answer,
                     const tool_partial & partial) {
    mcp_asked m = mcp_ask(r, name, args);
    driven(m, stop, answer, partial);
    return m.outcome;
}

void api_pause(api_stop & stop, double seconds) {
    std::unique_lock<std::mutex> lock(stop.mutex);
    g_woken.wait_for(lock, std::chrono::duration<double>(seconds), [&] { return stop.stopped.load(); });
}
