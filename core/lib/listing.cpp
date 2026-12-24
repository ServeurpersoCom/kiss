// listing.cpp: the servers that have not listed what they serve

#include "lib/listing.h"

#include "engine/keychain.h"
#include "lib/mcp.h"
#include "lib/models.h"

std::vector<listing> listing_due(const engine_reader & config, bool failed) {
    std::vector<listing> out;
    const auto           due = [&](const char * module, const remote & r, const std::optional<std::string> & why) {
        if (!why || (failed && !why->empty())) {
            out.push_back({ module, r.name, remote_signature(r), why.value_or("") });
        }
    };
    for (const endpoint & e : models_endpoints(config)) {
        due("models", e.server, models_why(e));
    }
    for (const std::string & name : config.names("mcp")) {
        const remote r = remote_of(config, "mcp", name, BEARER);
        due("tools", r, mcp_why(r));
    }
    return out;
}
