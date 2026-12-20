#pragma once
// api.h: the client of every remote server, the one place of the server
// that sends a request: what stops a request, a request sent as whoever asks
// it wrote it, and for whoever waits, the model list of an endpoint, the
// tools of an MCP server and a call of one, each asked and waited for

#include "engine/engine.h"
#include "httplib.h"
#include "lib/mcp.h"
#include "lib/models.h"
#include "lib/protocol.h"
#include "lib/remote.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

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

// a request sent: head takes the status of the answer, what that status says
// and its headers, piece each piece of its body, either ending the request
// once it answers false; why no answer came, the request ended before its
// head: the stop set, a url no client reaches, or what the connection says
std::string api_send(const remote_request &                                                     sent,
                     api_stop &                                                                 stop,
                     const std::function<bool(int, const std::string &, const api_headers &)> & head,
                     const std::function<bool(const char *, size_t)> &                          piece);

// the ids of the models an endpoint serves, its list asked and waited for;
// throws why it lists none
std::vector<std::string> api_models(const endpoint & e, api_stop & stop);

// the seconds given pass, or fewer once the stop is set
void api_pause(api_stop & stop, double seconds);

// the tools an MCP server serves, the server asked and waited for; throws why
// it serves none
std::vector<mcp_tool> mcp_tools(const remote & r, api_stop & stop);

// what the user answers to an input a server asks for before a call goes on,
// the input as JSON, a form whose fields are text or yes: their response as
// JSON, {"action":"accept","content":{...}} or {"action":"cancel"}
using mcp_answer = std::function<std::string(const std::string & input)>;

// a call of a tool of an MCP server, its arguments a JSON object, the server
// asked and waited for, answer giving what the user answers each time the
// server asks them, partial taking the partial results a server of the
// 2026-07-28 era gives while it runs; throws why it did not answer
mcp_outcome mcp_call(const remote &       r,
                     const std::string &  name,
                     const std::string &  args,
                     api_stop &           stop,
                     const mcp_answer &   answer,
                     const tool_partial & partial);
