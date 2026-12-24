// reply.cpp: a reply of an endpoint as it is asked: the request it sends, the
// stream of each attempt, and whether the endpoint is asked again

#include "lib/reply.h"

#include "engine/seal.h"
#include "lib/json.h"

#include <algorithm>
#include <cstring>

// the statuses a reply reads past the one that went: a key refused, no such
// path, and those of an endpoint busy or down for a while: a timeout, too
// many requests, a server or gateway error, overloaded
static const int KEY_REFUSED[] = { 401, 403 };
static const int HTTP_UNKNOWN  = 404;
static const int TRANSIENT[]   = { 408, 429, 500, 502, 503, 504, 529 };

// the command that fixes an endpoint which refuses the key
static const char * const KEY_FIX = "set endpoints key <name> <key>";
static const char * const DATA    = "data:";

template <size_t N> static bool among(const int (&statuses)[N], int status) {
    return std::find(std::begin(statuses), std::end(statuses), status) != std::end(statuses);
}

api_headers remote_carried(const remote & r) {
    api_headers headers;
    for (const std::string & pair : split(r.headers, ';')) {
        const size_t colon = pair.find(':');
        if (colon != std::string::npos) {
            headers.emplace(trim(pair.substr(0, colon)), trim(pair.substr(colon + 1)));
        }
    }
    if (r.keyed) {
        headers.erase(r.header);
        headers.emplace(r.header, r.value);
    }
    return headers;
}

api_headers reply_headers(const endpoint & e) {
    api_headers h = remote_carried(e.server);
    e.speaks->headers(h);
    return h;
}

std::string reply_url(const endpoint & e, const char * path) {
    return e.server.url.substr(0, e.server.url.find_last_not_of('/') + 1) + path;
}

api_error reply_failure(const endpoint &    e,
                        int                 status,
                        const std::string & said,
                        const std::string & type,
                        const std::string & body) {
    std::string    message = said;
    const json_doc doc     = json_read(body);
    yyjson_val *   told =
        doc ? yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "error"), "message") : nullptr;
    if (yyjson_is_str(told)) {
        message = yyjson_get_str(told);
    } else if (starts_with(type, TEXT_TYPE) && !trim(body).empty()) {
        message = trim(body);
    }
    const std::string fix = among(KEY_REFUSED, status) ? KEY_FIX : status == HTTP_UNKNOWN ? ENDPOINT_URL_FIX : "";
    const std::string why = e.server.url + " answers " + std::to_string(status);
    return api_error(why + " " + message, fix, why);
}

bool api_events::feed(const char * piece, size_t n, const std::function<bool(const std::string &)> & event) {
    for (size_t i = 0; i < n; i++) {
        const char c = piece[i];
        if (cr && c == '\n') {
            cr = false;
            continue;
        }
        cr = c == '\r';
        if (c != '\r' && c != '\n') {
            line += c;
            continue;
        }
        if (!line.empty()) {
            if (starts_with(line, DATA)) {
                const size_t from = strlen(DATA) + (line.size() > strlen(DATA) && line[strlen(DATA)] == ' ' ? 1 : 0);
                data.push_back(line.substr(from));
            }
            line.clear();
            continue;
        }
        if (data.empty()) {
            continue;
        }
        const std::string e = join(data, "\n");
        data.clear();
        if (!event(e)) {
            return false;
        }
    }
    return true;
}

reply_asked reply_ask(const endpoint & e, const api_request & r, const words_t & secrets) {
    reply_asked a;
    a.asked        = e;
    a.sent.method  = "POST";
    a.sent.url     = reply_url(e, e.speaks->path);
    a.sent.headers = reply_headers(e);
    a.sent.headers.emplace(TYPE_HEADER, JSON_TYPE);
    a.sent.timeout      = e.server.timeout;
    const json_mut body = e.speaks->body(r);
    seal_doc(body.get(), secrets);
    a.sent.body = json_write(body);
    a.read      = e.speaks->reader();
    return a;
}

// an endpoint that answers a web page is no LLM
static bool page(const reply_asked & a) {
    return a.status == HTTP_OK && a.type.find("html") != std::string::npos;
}

bool reply_head(reply_asked & a, int status, const std::string & said, const api_headers & headers) {
    a.status = status;
    a.said   = said;
    a.type   = api_header(headers, TYPE_HEADER);
    return !page(a);
}

bool reply_piece(reply_asked & a, const char * piece, size_t n, const std::function<void(const api_delta &)> & delta) {
    if (a.status != HTTP_OK) {
        a.http_body.append(piece, n);
        return true;
    }
    const std::string & url = a.asked.server.url;
    // anything the reading or the delta throws ends the attempt, thrown
    // again once it ended
    try {
        return a.events.feed(piece, n, [&](const std::string & event) {
            std::optional<api_delta> d;
            try {
                d = a.read(trim(event));
            } catch (const std::exception &) {
                const std::string why = url + " sent an event that does not read";
                throw api_error(why + ": " + trim(event), "", why);
            }
            if (d && d->error) {
                const std::string why = url + " broke the stream";
                throw api_error(d->error->empty() ? why + ": " + trim(event) : *d->error, "", why);
            }
            if (d) {
                if (d->stop_kind == API_REFUSAL_PIECE) {
                    a.refusal += d->stop;
                } else if (d->stop_kind == API_REFUSAL) {
                    a.refusal = d->stop;
                } else if (!d->stop.empty()) {
                    a.stop = d->stop;
                }
                delta(*d);
                a.ended = d->end;
            }
            return !a.ended;
        });
    } catch (...) {
        a.broke = std::current_exception();
        return false;
    }
}

std::optional<reply_again> reply_end(reply_asked & a, const std::string & unanswered) {
    const endpoint & e = a.asked;
    if (a.broke) {
        std::rethrow_exception(a.broke);
    }
    if (a.ended) {
        return std::nullopt;
    }
    if (a.status == 0) {
        throw api_error(e.server.url + " does not answer: " + unanswered, ENDPOINT_URL_FIX);
    }
    if (page(a)) {
        throw api_error(e.server.url + " answers a web page, not an LLM", ENDPOINT_URL_FIX);
    }
    if (a.status == HTTP_OK) {
        throw api_error(std::string("the stream ended before ") + e.speaks->last);
    }
    if (!among(TRANSIENT, a.status) || a.attempt > e.retries) {
        throw reply_failure(e, a.status, a.said, a.type, a.http_body);
    }
    const reply_again again{ a.status, a.attempt, e.retries, e.pause };
    a.attempt++;
    a.status = 0;
    a.http_body.clear();
    return again;
}
