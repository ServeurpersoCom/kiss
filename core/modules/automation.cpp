// automation.cpp: the automations, each a message that enters every
// conversation as one of the user, once, after the reply to their message of
// the number that names it; a module that is one key, which the page runs too

#include "engine/engine.h"

static std::string validate(const engine_reader & config) {
    for (const std::string & count : config.names("automation")) {
        if (count.find_first_not_of("0123456789") != std::string::npos || count[0] == '0' || count.size() > 6) {
            return "automation " + count + " counts no messages of the user -> set automation 2 <message>";
        }
    }
    return "";
}

static engine_module make_automation() {
    engine_key message("", ENGINE_STRING);
    message.named = true;

    message.help = "a message sent by itself after that many of the user, once a conversation";
    message.item = "count";

    engine_module m;
    m.name     = "automation";
    m.help     = "messages sent by themselves in every conversation";
    m.example  = R"(set automation 10 "Note what we decided in your memory")";
    m.keys     = { message };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_automation);
