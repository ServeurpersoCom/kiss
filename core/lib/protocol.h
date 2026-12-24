#pragma once
// protocol.h: how an endpoint speaks, the C++ the page shares with the
// server: a request as a protocol writes it and an event of a stream as it
// reads it, nothing of it reaching a socket, a file or a clock

#include "lib/conversation.h"
#include "lib/json.h"

#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// the content types KiSS reads and answers
constexpr const char * JSON_TYPE   = "application/json";
constexpr const char * TEXT_TYPE   = "text/plain";
constexpr const char * EVENTS_TYPE = "text/event-stream";

// the header that names the type of a body, and the status of an answer that
// went
constexpr const char * TYPE_HEADER = "Content-Type";
constexpr int          HTTP_OK     = 200;

// between the endpoint and its model in the item of a model: e/m
constexpr const char * MODEL_SEPARATOR = "/";

// what an endpoint answered wrong, with the command that fixes it when the
// configuration is the cause; why tells it to the log in the words of KiSS
// alone, set apart when the message quotes what the server wrote
struct api_error : std::runtime_error {
    api_error(const std::string & message, std::string f = "", std::string w = "") :
        std::runtime_error(message),
        fix(std::move(f)),
        why(w.empty() ? message : std::move(w)) {}

    std::string fix;
    std::string why;
};

// what the log tells of an exception
inline std::string api_why(const std::exception & e) {
    const api_error * a = dynamic_cast<const api_error *>(&e);
    return a ? a->why : e.what();
}

// names, each with the JSON it goes with: the parameters of a model, the
// models an endpoint lists
using api_named = std::vector<std::pair<std::string, std::string>>;

// a tool as a request offers it: its name, what it does, the JSON schema of
// its arguments
struct api_tool {
    std::string name;
    std::string description;
    std::string input;
};

// one request of a turn: the model, the system prompt, the history, the
// tools, the parameters set for the model, each a JSON value, and what its
// endpoint lists of the model, JSON, empty when the protocol reads none; its
// messages stand where the conversation holds them, so a body is written while
// it is read
struct api_request {
    std::string                       model;
    std::string                       system;
    std::vector<conversation_message> messages;
    std::vector<api_tool>             tools;
    api_named                         parameters;
    std::string                       info;
};

// the JSON of a parameter of a request, empty when it holds none of the name
inline std::string api_parameter(const api_request & r, const char * name) {
    for (const auto & p : r.parameters) {
        if (p.first == name) {
            return p.second;
        }
    }
    return "";
}

// an image as a data URL
inline std::string api_data_url(const conversation_image & image) {
    return "data:" + image.mime + ";base64," + image.data;
}

// a piece of a call as the stream gives it, by its index
struct api_call_piece {
    int         index = 0;
    std::string id;
    std::string name;
    std::string args;
};

// a refusal can come in pieces, whole, or both
enum api_stop_kind { API_REASON, API_REFUSAL_PIECE, API_REFUSAL };

// what one event of a stream tells: text, thinking, pieces of calls, an item
// the protocol needs back as it came, JSON, the tokens the endpoint counted,
// the tokens the request holds, its prompt and what it generated, how its
// cache counted the prompt, as the log writes it, whether the output limit cut
// the answer, the end, or an error
struct api_delta {
    std::string                 content;
    std::string                 reasoning;
    std::vector<api_call_piece> calls;
    std::string                 opaque;
    std::optional<double>       usage;
    std::optional<double>       context;
    std::string                 cache;
    // the endpoint tells that the model begins to generate, before any piece
    // of what it writes
    bool                        begun = false;
    // what stopped the stream, as a reason or a refusal
    std::string                 stop;
    api_stop_kind               stop_kind = API_REASON;
    bool                        cut       = false;
    bool                        end       = false;
    std::optional<std::string>  error;
};

// the headers of a request by their names, whatever their case
struct api_caseless {
    bool operator()(const std::string & a, const std::string & b) const;
};

using api_headers = std::multimap<std::string, std::string, api_caseless>;

// the value of a header, empty when none of that name is carried
inline std::string api_header(const api_headers & h, const std::string & name) {
    const auto it = h.find(name);
    return it == h.end() ? "" : it->second;
}

// a protocol: its name, the paths of a reply and of the model list, whether
// it reads what the list says of a model, the header of the key unless
// auth-header says, the headers it adds to those of the endpoint, those a
// browser adds too unless the endpoint names them, the parameters of models
// it never sends, the body of a request, which throws what keeps it from
// being written, and a reader of the data of each event, which tells nothing
// of an event it skips; last ends the stream
struct protocol {
    const char * name;
    const char * path;
    const char * models;
    bool         described;
    const char * key;
    void (*headers)(api_headers & h);
    api_named                browser;
    std::vector<std::string> drops;
    json_mut (*body)(const api_request & r);
    std::function<std::optional<api_delta>(const std::string & data)> (*reader)();
    const char * last;
};

// the protocols of KiSS
const std::vector<const protocol *> & api_protocols();

// the protocol a name names, the first one when it names none
const protocol * api_protocol(const std::string & name);
