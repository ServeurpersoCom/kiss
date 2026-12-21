// doors.cpp: see doors.h

#include "lib/doors.h"

#include "engine/keychain.h"
#include "lib/remote.h"

#include <algorithm>

// the status of a server that takes no request without the right key
static const int HTTP_UNAUTHORIZED = 401;

static bool among(const std::vector<std::string> & all, const std::string & one) {
    return std::find(all.begin(), all.end(), one) != all.end();
}

doors_step doors_next(const engine_reader &            config,
                      const std::vector<door> &        answered,
                      const std::vector<std::string> & given,
                      const std::vector<std::string> & typed) {
    doors_step                     step;
    const std::vector<std::string> named = config.names("mcp");
    step.again                           = named.size() != answered.size();
    for (const door & d : answered) {
        step.again = step.again || !among(named, d.server) ||
                     remote_signature(remote_of(config, "mcp", d.server, BEARER)) != d.signature;
    }
    if (step.again) {
        return step;
    }
    for (const door & d : answered) {
        if (d.status != HTTP_UNAUTHORIZED) {
            continue;
        }
        step.locked = true;
        if (step.ask.empty() && !among(given, d.server)) {
            step.ask = d.server;
            step.why = "The server " + d.server +
                       (among(typed, d.server) ? " refused that key" : " takes no request without its key");
        }
    }
    if (step.ask.empty()) {
        for (const door & d : answered) {
            if (!d.failed && among(typed, d.server)) {
                step.keep.push_back(d.server);
            }
        }
    }
    return step;
}
