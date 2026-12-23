// chat.cpp: the chat module, which the page runs too: the model the agent of
// its host answers with, in a conversation without one of its own, and its
// system prompt

#include "engine/engine.h"
#include "lib/models.h"

static std::string validate(const engine_reader & config) {
    return models_named(config, CHAT_MODEL);
}

static engine_module make_chat() {
    // endpoint/model; empty: the one model of the one endpoint
    engine_key model("model", ENGINE_STRING);
    model.of    = "models";
    model.reset = "";

    // sent first in every request, none when empty
    engine_key system("system-prompt", ENGINE_STRING);
    system.reset = "";

    engine_module m;
    m.name     = "chat";
    m.keys     = { model, system };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_chat);
