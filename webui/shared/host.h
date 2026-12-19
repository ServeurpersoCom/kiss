#pragma once
// host.h: what the engine of the server keeps through the page that hosts it:
// its configurations, the startup-config and the saves, and the
// conversations, all held by the page, which gives them before a batch and
// takes back what the batch wrote, erased and forgot

#include "engine/engine.h"
#include "lib/conversation.h"

#include <map>
#include <string>
#include <vector>

// a configuration as the page keeps it: its lines and when it was written,
// in milliseconds since the epoch
struct host_kept {
    std::string text;
    double      date = 0;
};

// what the page keeps now, the configurations by name and its conversations,
// newest first
void host_give(const std::map<std::string, host_kept> & kept, const std::vector<conversation> & conversations);

// what the batches wrote, by name, erased and forgot since the page last
// took it, which this empties
struct host_taken {
    std::map<std::string, std::string> written;
    std::vector<std::string>           erased;
    std::vector<std::string>           forgotten;
};

host_taken host_take();

// the sources of a module the page answers itself, between two attempts of a
// batch: none is ever asked from here
std::vector<engine_group> host_sourced(const engine_reader &);

// what the engine logged as an error since the page last took it, which this
// empties: the page has no console of a server, it tells them itself
std::vector<std::string> host_logged();
