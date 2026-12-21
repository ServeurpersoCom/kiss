// pulse.cpp: the clock of one turn of the agent

#include "lib/pulse.h"

#include "lib/json.h"

#include <cmath>
#include <memory>

pulse pulse_start(double now) {
    pulse p;
    p.since = now;
    p.start = now;
    return p;
}

void pulse_mark(pulse & p, const char * phase, const std::string & name, double now) {
    if (p.phase == phase && p.name == name) {
        return;
    }
    p.phase = phase;
    p.name  = name;
    p.since = now;
}

void pulse_retry(pulse & p, const std::string & name, int status, int attempt, int attempts, double now) {
    pulse_mark(p, PHASE_RETRYING, name, now);
    p.status   = status;
    p.attempt  = attempt;
    p.attempts = attempts;
}

void pulse_begin(pulse & p, double now) {
    if (p.begun < 0) {
        p.begun = now;
    }
}

void pulse_chunk(pulse & p, bool token, double now) {
    p.last = now;
    if (!token) {
        return;
    }
    if (p.first < 0) {
        p.first = now;
    }
    p.tokens++;
}

void pulse_close(pulse & p, std::optional<double> usage) {
    const bool   told = p.begun >= 0;
    const double from = told ? p.begun : p.first;
    p.begun           = -1;
    if (from < 0) {
        return;
    }
    p.total += usage ? *usage : p.tokens;
    // a round whose endpoint never told when it began is timed from its
    // first chunk, which held tokens written before it: that chunk takes the
    // time of the others, and a round of one chunk is timed by nothing
    const double spent = p.last - from;
    p.generation += told ? spent : p.tokens > 1 ? spent * p.tokens / (p.tokens - 1) : 0;
    p.first  = -1;
    p.tokens = 0;
}

void pulse_held(pulse & p, double ms) {
    p.since += ms;
    p.start += ms;
}

std::optional<conversation_stats> pulse_stats(pulse & p, double now) {
    const double last = p.last;
    pulse_close(p, std::nullopt);
    if (last < 0) {
        return std::nullopt;
    }
    return conversation_stats{ p.total, std::round(p.generation), std::round(now - p.start), std::nullopt };
}

std::string pulse_json(const pulse & p, const std::string & id, const std::string & entry) {
    const auto at = [](double t) {
        return (int64_t) std::llround(t);
    };
    const json_mut   doc = json_new();
    yyjson_mut_val * o   = yyjson_mut_obj(doc.get());
    yyjson_mut_doc_set_root(doc.get(), o);
    json_put(doc.get(), o, "id", id);
    json_put(doc.get(), o, "entry", entry);
    yyjson_mut_obj_add_int(doc.get(), o, "round", p.round);
    yyjson_mut_obj_add_strcpy(doc.get(), o, "phase", p.phase.c_str());
    json_put(doc.get(), o, "name", p.name);
    yyjson_mut_obj_add_int(doc.get(), o, "status", p.status);
    yyjson_mut_obj_add_int(doc.get(), o, "attempt", p.attempt);
    yyjson_mut_obj_add_int(doc.get(), o, "attempts", p.attempts);
    yyjson_mut_obj_add_int(doc.get(), o, "since", at(p.since));
    if (p.first < 0) {
        yyjson_mut_obj_add_null(doc.get(), o, "first");
        yyjson_mut_obj_add_null(doc.get(), o, "last");
    } else {
        yyjson_mut_obj_add_int(doc.get(), o, "first", at(p.first));
        yyjson_mut_obj_add_int(doc.get(), o, "last", at(p.last));
    }
    // an endpoint that tells when its model begins streams chunks that are no
    // tokens, and counts them itself once the round ends
    if (p.begun < 0) {
        yyjson_mut_obj_add_int(doc.get(), o, "tokens", (int64_t) std::llround(p.tokens));
    } else {
        yyjson_mut_obj_add_null(doc.get(), o, "tokens");
    }
    return json_write(doc);
}
