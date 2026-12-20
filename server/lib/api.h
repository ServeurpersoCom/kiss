#pragma once
// api.h: the client of every endpoint, the twin of api.ts of the page: the
// model list, and the request of a reply sent in the protocol the endpoint
// speaks

#include "engine/engine.h"
#include "httplib.h"
#include "lib/protocol.h"
#include "lib/remote.h"
#include "lib/reply.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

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

// a request of a reply sent, a POST of its body with its headers to the path
// of the protocol of the endpoint: head takes the status of the answer, what
// that status says and the type of its body, piece each piece of its body,
// either ending the request once it answers false; why no answer came, as
// reply_end takes it; throws what keeps the request from going out
std::string api_post(const reply_asked &                                                        asked,
                     api_stop &                                                                 stop,
                     const std::function<bool(int, const std::string &, const std::string &)> & head,
                     const std::function<bool(const char *, size_t)> &                          piece);

// the seconds given pass, or fewer once the stop is set
void api_pause(api_stop & stop, double seconds);
