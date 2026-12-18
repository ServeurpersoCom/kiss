#pragma once
// api.h: the client of every endpoint, the twin of api.ts of the page: the
// model list, and a request streamed in the protocol the endpoint speaks

#include "engine/engine.h"
#include "httplib.h"
#include "lib/protocol.h"
#include "lib/remote.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

// what a turn, a request or a call the user stopped says
constexpr const char * TURN_STOPPED = "Stopped";

// an endpoint: a remote server, the protocol it speaks, the times a reply is
// asked again and the seconds between two of them
struct endpoint {
    remote           server;
    const protocol * speaks  = nullptr;
    int              retries = 0;
    double           pause   = 0;
};

// every endpoint the configuration names, sorted by name
std::vector<endpoint> api_endpoints(const engine_reader & config);

// what stops a request: a flag, so no client is made once it is set and a
// request whose socket is made after it stops there, and the clients
// themselves, each stopped at once, which ends a request at whatever step it
// stands; every stop alive is known, so api_quit stops them all, and one made
// once it did is stopped from the start
struct api_stop {
    std::atomic<bool>                           stopped{ false };
    std::mutex                                  mutex;
    std::vector<std::weak_ptr<httplib::Client>> clients;

    api_stop();
    ~api_stop();
    api_stop(const api_stop &)             = delete;
    api_stop & operator=(const api_stop &) = delete;

    void stop();
};

// stops every stop alive and every one made from now on
void api_quit();

// a client of a remote server, its seconds those of the item, which the stop
// stops, and which lives no longer than the stop; path is the path of its url;
// none once the stop is set, TURN_STOPPED thrown instead
std::shared_ptr<httplib::Client> api_client(const remote & r, api_stop & stop, std::string & path);

// the headers of an item, then its key
httplib::Headers remote_headers(const remote & r);

// the events of a stream as its pieces come, its lines ending in LF, CR LF or
// CR alike: the data lines of each, joined by LF, handed to event once a
// blank line ends it
struct api_events {
    std::string              line;
    std::vector<std::string> data;
    bool                     cr = false;

    // false once event answers false, the stream read far enough
    bool feed(const char * piece, size_t n, const std::function<bool(const std::string &)> & event);
};

// the ids of the models an endpoint serves; throws why it lists none
std::vector<std::string> api_models(const endpoint & e, api_stop & stop);

// what an endpoint lists of one model, kept for the life of the server, a
// list that failed asked again; empty when it lists no such model
std::string api_describe(const endpoint & e, const std::string & model, api_stop & stop);

// the endpoint and the model chat model names, endpoint/model; empty, the
// one model of the one endpoint
std::pair<endpoint, std::string> api_pick(const std::vector<endpoint> & all,
                                          const std::string &           chosen,
                                          api_stop &                    stop);

// a request streamed, one delta per event, asked again while the endpoint
// answers a status that passes, as many times as it takes, retrying told the
// status, the attempt and how many the endpoint takes; throws what goes wrong
void api_chat(const endpoint &                               e,
              const api_request &                            r,
              api_stop &                                     stop,
              const std::function<void(const api_delta &)> & delta,
              const std::function<void(int, int, int)> &     retrying);
