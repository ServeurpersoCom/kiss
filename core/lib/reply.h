#pragma once
// reply.h: a reply of an endpoint as it is asked, nothing of it reaching a
// socket or a clock: whoever hosts it sends the request and hands back what
// comes of it, the head of the answer, the pieces of its body, then how it
// ended; the reply reads the stream, one delta per event, and tells whether
// the host asks again, after what pause

#include "engine/text.h"
#include "lib/protocol.h"
#include "lib/remote.h"

#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// what a turn, a request or a call the user stopped says
constexpr const char * TURN_STOPPED = "Stopped";

// the command that fixes an endpoint which is no LLM, or does not answer
constexpr const char * ENDPOINT_URL_FIX = "set endpoints url <name> <url>";

// an endpoint: a remote server, the protocol it speaks, the times a reply is
// asked again and the seconds between two of them
struct endpoint {
    remote           server;
    const protocol * speaks  = nullptr;
    int              retries = 0;
    double           pause   = 0;
};

// the headers of an item, then its key
api_headers remote_carried(const remote & r);

// what a request to an endpoint carries: the key and the headers of the
// endpoint, with those of its protocol
api_headers reply_headers(const endpoint & e);

// the url of a path of the protocol of an endpoint: the url of the endpoint,
// its last slash dropped, then the path
std::string reply_url(const endpoint & e, const char * path);

// what an endpoint answered wrong: the server's own JSON error message, else
// its text, else what the status says, with the command that fixes it when
// the configuration is the cause
api_error reply_failure(const endpoint &    e,
                        int                 status,
                        const std::string & said,
                        const std::string & type,
                        const std::string & body);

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

// a reply as it is asked: the request every attempt sends, a POST to the path
// of the protocol of the endpoint, the attempt made now, from 1, and what
// came of it so far
struct reply_asked {
    endpoint                                                          asked;
    remote_request                                                    sent;
    std::function<std::optional<api_delta>(const std::string & data)> read;
    int                                                               attempt = 1;
    // the status the attempt answered, none before its head, what that status
    // says, the type of its body, the body of an answer that is no stream,
    // the events of one that is, whether its last event came, and what broke
    // the reading
    int                                                               status  = 0;
    std::string                                                       said;
    std::string                                                       type;
    std::string                                                       http_body;
    // what stopped the stream, and the refusal it may carry even on HTTP 200
    std::string                                                       stop;
    std::string                                                       refusal;
    api_events                                                        events;
    bool                                                              ended = false;
    std::exception_ptr                                                broke;
};

// the reply a request asks of an endpoint, its body sealed, whatever the
// history holds; throws what keeps the body from being written
reply_asked reply_ask(const endpoint & e, const api_request & r, const words_t & secrets);

// the head of the answer to the attempt: its status, what that status says,
// its headers; false when the body is not worth reading, a web page
bool reply_head(reply_asked & a, int status, const std::string & said, const api_headers & headers);

// a piece of the body of the answer, each event it ends a delta as it comes;
// false once the reply is read far enough, its last event come or the
// reading broken
bool reply_piece(reply_asked & a, const char * piece, size_t n, const std::function<void(const api_delta &)> & delta);

// the endpoint asked again: the status that passes, the attempt it answered,
// how many the endpoint takes, and the seconds to wait before the next
struct reply_again {
    int    status   = 0;
    int    attempt  = 0;
    int    attempts = 0;
    double pause    = 0;
};

// the attempt ended, unanswered telling why when no head came: none once the
// reply is whole, or the next attempt to make after its pause, while the
// endpoint answers a status that passes before it streamed anything, so
// nothing repeats; throws what went wrong, what broke the reading first
std::optional<reply_again> reply_end(reply_asked & a, const std::string & unanswered);
