// conversation.cpp: the conversation module: what the conversation a batch
// runs in keeps of its own, its model over the default one, its title, and the
// messages it scheduled, each by the moment it enters at, once; no
// configuration holds it

#include "lib/conversation.h"

#include "engine/engine.h"
#include "engine/moment.h"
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
    at.check  = conversation_wordless;

    model.help  = "the model of this conversation, instead of the one set with set model";
    model.takes = "endpoint[/model]";
    title.help  = "its title, up to 60 characters";
    at.help     = std::string("send a message later, once, after a delay: ") + DELAY_FORMS +
              ". To cancel it, name its moment as show conversation gives it, in UTC";
    at.takes = "message";
    at.item  = "delay";

    engine_module m;
    m.name     = "conversation";
    m.help     = "the settings of this conversation only";
    m.more     = R"(They are saved with the conversation: write is not needed.

A scheduled message wakes the model up, and the user may not be there. So write in it everything the model needs to know. Tools that need the approval of the user are refused in that answer.
Scheduling needs a KiSS server: a page alone cannot do it.)";
    m.example  = R"(set conversation title "PR 391: 502 on login"
set conversation at +30m "Check whether the build is done"
set conversation at +1d "Tell me what is new"
! see them, then cancel one by its moment
show conversation
no conversation at 2026-12-26T09:30Z)";
    m.keys     = { model, title, at };
    m.validate = validate;
    m.here     = true;
    return m;
}

ENGINE_MODULE(make_conversation);
