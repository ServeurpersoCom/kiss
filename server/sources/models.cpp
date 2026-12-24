// models.cpp: the sources of the models module: the models every endpoint
// serves, endpoint/model

#include "engine/engine.h"
#include "lib/api.h"
#include "lib/log.h"

#include <thread>

// the models of one endpoint, or of every endpoint at once when none is named,
// by endpoint, each asked in a thread of its own, one that fails holding why
static std::vector<engine_group> models_items(const engine_reader & config, const std::string & server) {
    std::vector<endpoint> all;
    for (const endpoint & e : models_endpoints(config)) {
        if (server.empty() || e.server.name == server) {
            all.push_back(e);
        }
    }
    std::vector<engine_group> out(all.size());
    std::vector<std::thread>  asking;
    for (size_t i = 0; i < all.size(); i++) {
        asking.emplace_back([&all, &out, i, context = log_current()] {
            const log_scope scope(context);
            try {
                api_stop stop;
                out[i] = models_group(all[i].server.name, api_models(all[i], stop), "");
            } catch (const std::exception & e) {
                log_error("Engine", "Listing models of %s failed why=%s", all[i].server.name.c_str(),
                          api_why(e).c_str());
                out[i] = models_group(all[i].server.name, {}, e.what());
            }
        });
    }
    for (std::thread & t : asking) {
        t.join();
    }
    return out;
}

ENGINE_SOURCE("models", models_items, models_known);
