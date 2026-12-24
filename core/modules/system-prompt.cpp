// system-prompt.cpp: the system prompt, sent first in every request, none when
// empty; a module that is one key, which the page runs too

#include "engine/engine.h"

static engine_module make_system_prompt() {
    engine_key text("", ENGINE_STRING);
    text.reset = "";

    text.help = "the instructions the model reads before every conversation";

    engine_module m;
    m.name    = "system-prompt";
    m.help    = "the instructions the model reads before every conversation";
    m.keys    = { text };
    m.example = R"(set system-prompt "Answer in French, in a few words"
! remove it
no system-prompt)";
    return m;
}

ENGINE_MODULE(make_system_prompt);
