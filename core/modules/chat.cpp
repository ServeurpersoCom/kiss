// chat.cpp: the chat module, which the page runs too: the model the agent of
// its host answers with, in a conversation without one of its own, its
// system prompt, and the messages that enter every conversation by themselves

#include "engine/engine.h"
#include "lib/models.h"

static std::string validate(const engine_reader & config) {
    for (const std::string & count : config.names("chat")) {
        if (count.find_first_not_of("0123456789") != std::string::npos || count[0] == '0' || count.size() > 6) {
            return "chat automation " + count + " counts no messages of the user -> set chat automation 2 <message>";
        }
    }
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

    // a message that enters as one of the user, once a conversation, after the
    // reply to their message of the number that names it
    engine_key automation("automation", ENGINE_STRING);
    automation.named = true;

    engine_module m;
    m.name     = "chat";
    m.keys     = { model, system, automation };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_chat);
