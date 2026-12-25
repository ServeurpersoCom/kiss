#pragma once
// models.h: the models of the endpoints, nothing of it reaching a socket: the
// endpoints the configuration names, the model list of one as it is asked,
// whoever hosts it sending the request and handing back what comes of it, and
// the endpoint and the model set model names

#include "engine/engine.h"
#include "lib/protocol.h"
#include "lib/remote.h"
#include "lib/reply.h"

#include <cstdint>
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
    // the number of this ask among all of them
    uint64_t       number = 0;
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

// the error when the value of a key, endpoint/model or an endpoint alone,
// names no endpoint of the configuration, or ends on the separator; empty
// when it names one, or when the key is not set. The model is not checked:
// the endpoint knows it
std::string models_named(const engine_reader & config, const char * key);

// what a value lacks to name a model: "endpoint" when it names no endpoint of
// the configuration, "model" when nothing follows its separator, else empty
std::string models_lacks(const engine_reader & config, const std::string & value);

// the endpoint and the model a key names, endpoint/model; an endpoint alone,
// or empty, the one endpoint, its model left empty for its list to tell;
// throws why it names none
std::pair<endpoint, std::string> models_pick(const std::vector<endpoint> & all,
                                             const std::string &           chosen,
                                             const char *                  key = DEFAULT_MODEL);

// the only model of a list, for an endpoint set without a model; throws when
// the list holds none or several, telling how many and the key to set
std::string models_only(const std::string & endpoint, const api_named & list, const char * key = DEFAULT_MODEL);

// the models an endpoint lists as the source of the models module names
// them: the group of the endpoint, each model as the item set model takes,
// endpoint/model, and why the endpoint failed, when it did
engine_group models_group(const std::string &              endpoint,
                          const std::vector<std::string> & ids,
                          const std::string &              error);

// what KiSS remembers of an endpoint while its url, key and headers stay.
// models_kept: the models of its last good list. models_why: the error of
// its last ask, empty when it listed, none when it was never asked. Only the
// answer to the last ask counts, and a failed one keeps the list before it
api_named                  models_kept(const endpoint & e);
std::optional<std::string> models_why(const endpoint & e);

// what is remembered of the endpoints the configuration no longer names goes
void models_forget(const words_t & named);

// the models of every endpoint as KiSS remembers them, asking none: what the
// models module knows
std::vector<engine_group> models_known(const engine_reader & config);

// what a list says of one model, JSON, empty when it lists no such model
std::string models_described(const api_named & list, const std::string & model);
