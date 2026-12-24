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

    model.help  = "the model that answers here, in place of model";
    model.takes = "endpoint/model";
    title.help  = "its title, 60 characters at most";
    at.help     = "a message sent later, once: 09:00, 2026-12-31T09:00, +30m, +2h, +1d";
    at.takes    = "message";
    at.item     = "moment";

    engine_module m;
    m.name     = "conversation";
    m.help     = "this conversation alone: its model, its title, messages sent later";
    m.more     = R"(It is kept at once, no write needed.

A message sent later wakes the model with nobody there, so it says all there is
to do, and a tool that asks the user is refused. A KiSS server alone sends one.)";
    m.example  = R"(set conversation title "PR 391: 502 on login"
set conversation at +30m "Look whether the build is done"
set conversation at 09:00 "Tell me what is new"
show conversation
no conversation at 09:00)";
    m.keys     = { model, title, at };
    m.validate = validate;
    m.here     = true;
    return m;
}

ENGINE_MODULE(make_conversation);
