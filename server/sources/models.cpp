// models.cpp: the sources of the models module: the models every endpoint
// serves, endpoint/model

#include "engine/engine.h"
#include "lib/api.h"

#include <thread>

// the models of every endpoint at once, by endpoint, each asked in a thread
// of its own, one that fails holding why
static std::vector<engine_group> models_items(const engine_reader & config) {
    const std::vector<endpoint> all = models_endpoints(config);
    std::vector<engine_group>   out(all.size());
    std::vector<std::thread>    asking;
    for (size_t i = 0; i < all.size(); i++) {
        asking.emplace_back([&all, &out, i] {
            out[i].group = "endpoints " + all[i].server.name;
            try {
                api_stop stop;
                for (const std::string & id : api_models(all[i], stop)) {
                    out[i].names.push_back(all[i].server.name + MODEL_SEPARATOR + id);
                }
            } catch (const std::exception & e) {
                out[i].error = e.what();
            }
        });
    }
    for (std::thread & t : asking) {
        t.join();
    }
    return out;
}

ENGINE_SOURCE("models", models_items);
