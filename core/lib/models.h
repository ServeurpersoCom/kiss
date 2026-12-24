#pragma once
// models.h: the models of the endpoints, nothing of it reaching a socket: the
// endpoints the configuration names, the model list of one as it is asked,
// whoever hosts it sending the request and handing back what comes of it, and
// the endpoint and the model set model names

#include "engine/engine.h"
#include "lib/protocol.h"
#include "lib/remote.h"
#include "lib/reply.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

// every endpoint the configuration names, sorted by name
std::vector<endpoint> models_endpoints(const engine_reader & config);

// the model list of an endpoint as it is asked: the request it sends, a GET
// of the path of its protocol, and what came of it so far: the status it
// answered, none before its head, what that status says, the type of its
// body, and that body
struct models_asked {
    endpoint       asked;
    remote_request sent;
    int            status = 0;
    std::string    said;
    std::string    type;
    std::string    body;
};

// the model list an endpoint is asked
models_asked models_ask(const endpoint & e);

// the head of the answer: its status, what that status says, its headers
void models_head(models_asked & a, int status, const std::string & said, const api_headers & headers);

// a piece of the body of the answer
void models_piece(models_asked & a, const char * piece, size_t n);

// the answer ended, unanswered telling why when no head came: the models the
// endpoint serves, by id, each as its list writes it, JSON; throws why it
// lists none, a list cut short or that does not read among them
api_named models_end(const models_asked & a, const std::string & unanswered);

// the key that names the model of every conversation without one of its own
constexpr const char * DEFAULT_MODEL = "model";

// why the value of a key that names a model, endpoint/model, names no endpoint
// of the configuration, empty when it does or names nothing; the model itself
// is left to the endpoint
std::string models_named(const engine_reader & config, const char * key);

// the endpoint and the model a key names, endpoint/model; empty, the one
// endpoint, its model left empty for its list to tell; throws why it names
// none
std::pair<endpoint, std::string> models_pick(const std::vector<endpoint> & all,
                                             const std::string &           chosen,
                                             const char *                  key = DEFAULT_MODEL);

// the one model a list holds, the model of an endpoint set model does not
// name; throws when the list holds none, or several
std::string models_only(const api_named & list);

// the models an endpoint lists as the source of the models module names
// them: the group of the endpoint, each model as the item set model takes,
// endpoint/model, and why the endpoint failed, when it did
engine_group models_group(const std::string &              endpoint,
                          const std::vector<std::string> & ids,
                          const std::string &              error);

// what KiSS remembers of an endpoint while its url, key and headers stay: the
// models it listed last, by id, and why it failed since, empty when it did not,
// none when it was never asked; an answer that ends keeps them
void                       models_keep(const endpoint & e, const words_t & ids, const std::string & why);
words_t                    models_kept(const endpoint & e);
std::optional<std::string> models_why(const endpoint & e);

// the models of every endpoint as KiSS remembers them, asking none: what the
// models module knows
std::vector<engine_group> models_known(const engine_reader & config);

// what a list says of one model, JSON, empty when it lists no such model
std::string models_described(const api_named & list, const std::string & model);
