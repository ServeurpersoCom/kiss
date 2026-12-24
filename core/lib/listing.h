#pragma once
// listing.h: the servers that have not listed what they serve, which whoever
// hosts KiSS asks in the background, so what reads their lists never waits

#include "engine/engine.h"

#include <string>
#include <vector>

// a server to ask: the module its items are of, models or tools, its name, what
// a request to it goes with, and why it failed, empty when it was never asked
struct listing {
    std::string module;
    std::string server;
    std::string signature;
    std::string why;
};

// the servers of a configuration never asked as they are named now, and with
// failed those that failed too
std::vector<listing> listing_due(const engine_reader & config, bool failed);

// the key of the minutes between two tries of a server that failed
constexpr const char * REFRESH_RETRY = "refresh-retry";
