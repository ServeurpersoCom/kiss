// conversation.cpp: the conversation module: what the conversation a batch
// runs in keeps of its own, its model over the default one, its title, and the
// messages it scheduled, each by the moment it enters at, once; no
// configuration holds it

#include "lib/conversation.h"

#include "engine/engine.h"
#include "engine/text.h"
#include "lib/models.h"

static std::string named(const std::string & model) {
    return model.empty() ? "an empty model names nothing -> no " + std::string(CONVERSATION_MODEL) : "";
}

static std::string titled(const std::string & title) {
    if (trim(title).empty()) {
        return "a title holds a word at least";
    }
    if (title.find('\n') != std::string::npos) {
        return "a title holds one line";
    }
    if (conversation_cut(title, TITLE_LENGTH) != title) {
        return "a title holds " + std::to_string(TITLE_LENGTH) + " characters at most";
    }
    return "";
}

static std::string scheduled(const std::string & message) {
    return trim(message).empty() ? "a message holds a word at least" : "";
}

static std::string validate(const engine_reader & config) {
    return models_named(config, CONVERSATION_MODEL);
}

static engine_module make_conversation() {
    engine_key model("model", ENGINE_STRING);
    model.of    = "models";
    model.over  = DEFAULT_MODEL;
    model.check = named;

    engine_key title("title", ENGINE_STRING);
    title.check = titled;

    engine_key at("at", ENGINE_STRING);
    at.named  = true;
    at.moment = true;
    at.check  = scheduled;

    engine_module m;
    m.name     = "conversation";
    m.keys     = { model, title, at };
    m.validate = validate;
    m.here     = true;
    return m;
}

ENGINE_MODULE(make_conversation);
