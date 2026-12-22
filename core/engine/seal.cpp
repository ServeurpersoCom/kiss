// seal.cpp: a text, JSON and a stream of events, every secret read <removed>

#include "engine/seal.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string_view>

std::string seal_text(const std::string & text, const words_t & secrets) {
    std::string out = text;
    for (const std::string & s : secrets) {
        for (size_t at = out.find(s); at != std::string::npos; at = out.find(s, at + std::strlen(REMOVED))) {
            out.replace(at, s.size(), REMOVED);
        }
    }
    return out;
}

// a string or a name of a property sealed where it stands, its text rewritten
// only when it holds a secret
static void seal_string(yyjson_mut_doc * doc, yyjson_mut_val * v, const words_t & secrets) {
    const std::string_view text(yyjson_mut_get_str(v), yyjson_mut_get_len(v));
    if (std::none_of(secrets.begin(), secrets.end(),
                     [&](const std::string & s) { return text.find(s) != std::string_view::npos; })) {
        return;
    }
    const std::string sealed = seal_text(std::string(text), secrets);
    yyjson_mut_set_strn(v, yyjson_mut_get_str(yyjson_mut_strncpy(doc, sealed.data(), sealed.size())), sealed.size());
}

static void seal_value(yyjson_mut_doc * doc, yyjson_mut_val * v, const words_t & secrets) {
    size_t           i, n;
    yyjson_mut_val * k;
    yyjson_mut_val * x;
    if (yyjson_mut_is_str(v)) {
        seal_string(doc, v, secrets);
    } else if (yyjson_mut_is_arr(v)) {
        yyjson_mut_arr_foreach(v, i, n, x) {
            seal_value(doc, x, secrets);
        }
    } else if (yyjson_mut_is_obj(v)) {
        yyjson_mut_obj_foreach(v, i, n, k, x) {
            seal_string(doc, k, secrets);
            seal_value(doc, x, secrets);
        }
    }
}

void seal_doc(yyjson_mut_doc * doc, const words_t & secrets) {
    seal_value(doc, yyjson_mut_doc_get_root(doc), secrets);
}

bool seal_json(const std::string & text, const words_t & secrets, std::string & out) {
    const std::shared_ptr<yyjson_doc> in(yyjson_read(text.data(), text.size(), YYJSON_READ_NUMBER_AS_RAW),
                                         yyjson_doc_free);
    if (!in) {
        return false;
    }
    const std::shared_ptr<yyjson_mut_doc> doc(yyjson_doc_mut_copy(in.get(), nullptr), yyjson_mut_doc_free);
    seal_doc(doc.get(), secrets);
    size_t                      len = 0;
    const std::shared_ptr<char> json(yyjson_mut_write(doc.get(), 0, &len), free);
    if (!json) {
        return false;
    }
    out.assign(json.get(), len);
    return true;
}

std::string seal_body(const std::string & body, const words_t & secrets) {
    std::string json;
    return seal_json(body, secrets, json) ? json : seal_text(body, secrets);
}

// where the first event of a stream ends, after the blank line that closes
// it, a line ending in CRLF, LF or CR; npos while it is not whole
static size_t event_end(const std::string & s) {
    for (size_t at = 0;;) {
        const size_t eol = s.find_first_of("\r\n", at);
        if (eol == std::string::npos || (s[eol] == '\r' && eol + 1 == s.size())) {
            return std::string::npos;
        }
        const size_t next = eol + (s.compare(eol, 2, "\r\n") == 0 ? 2 : 1);
        if (eol == at) {
            return next;
        }
        at = next;
    }
}

// what opens a data line of an event
static const char * const DATA = "data:";

// an event sealed: its data lines joined as a client joins them, sealed as
// JSON when they are, its other lines as they are written, every line ending
// in LF
static std::string sealed_event(const std::string & event, const words_t & secrets) {
    words_t     data;
    std::string out;
    for (size_t at = 0; at < event.size();) {
        const size_t      eol  = std::min(event.find_first_of("\r\n", at), event.size());
        const std::string line = event.substr(at, eol - at);
        at                     = eol + (event.compare(eol, 2, "\r\n") == 0 ? 2 : 1);
        if (starts_with(line, DATA)) {
            const size_t n = std::strlen(DATA);
            data.push_back(line.substr(line.compare(n, 1, " ") == 0 ? n + 1 : n));
        } else if (!line.empty()) {
            out += seal_text(line, secrets) + "\n";
        }
    }
    std::string json;
    if (!data.empty() && seal_json(join(data, "\n"), secrets, json)) {
        out += std::string(DATA) + " " + json + "\n";
    } else {
        for (const std::string & d : data) {
            out += std::string(DATA) + " " + seal_text(d, secrets) + "\n";
        }
    }
    return out + "\n";
}

std::string seal_events::feed(const char * data, size_t n) {
    pending.append(data, n);
    std::string out;
    for (size_t end; (end = event_end(pending)) != std::string::npos; pending.erase(0, end)) {
        out += sealed_event(pending.substr(0, end), secrets);
    }
    return out;
}

std::string seal_events::end() {
    pending.clear();
    return "";
}
