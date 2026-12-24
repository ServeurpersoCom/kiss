// system-prompt.cpp: the system prompt, sent first in every request, none when
// empty; a module that is one key, which the page runs too

#include "engine/engine.h"

static engine_module make_system_prompt() {
    engine_key text("", ENGINE_STRING);
    text.reset = "";

    text.help = "what the model reads first";

    engine_module m;
    m.name    = "system-prompt";
    m.help    = "what the model reads first";
    m.keys    = { text };
    m.example = R"(set system-prompt "Answer in French, in a few words"
! none
no system-prompt)";
    return m;
}

ENGINE_MODULE(make_system_prompt);
