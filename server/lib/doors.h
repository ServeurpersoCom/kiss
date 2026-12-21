#pragma once
// doors.h: how the MCP servers of a configuration stand to their keys once
// each was asked its tools, and what a page that unlocks them does next: it
// asks the key of a server that takes no request without the right one, and
// keeps a server that serves its tools with the key typed

#include "engine/engine.h"

#include <string>
#include <vector>

// a server as it answered: the signature it was asked under, the status it
// answered, none when it did not, and whether it failed to list its tools
struct door {
    std::string server;
    std::string signature;
    int         status = 0;
    bool        failed = false;
};

// what comes next: every server asked again, one named anew while it answered
// telling nothing of the server named now; or the key of a server asked, with
// why, as the card tells it; or nothing left to ask, the servers to keep,
// those that serve their tools with the key typed for them; and whether a
// server takes no request without its key
struct doors_step {
    bool                     again  = false;
    bool                     locked = false;
    std::string              ask;
    std::string              why;
    std::vector<std::string> keep;
};

// given names the servers whose key the user gave none for, typed those a key
// was typed for
doors_step doors_next(const engine_reader &            config,
                      const std::vector<door> &        answered,
                      const std::vector<std::string> & given,
                      const std::vector<std::string> & typed);
