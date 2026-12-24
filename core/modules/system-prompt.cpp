// system-prompt.cpp: the system prompt, sent first in every request, none when
// empty; a module that is one key, which the page runs too

#include "engine/engine.h"

static engine_module make_system_prompt() {
    engine_key text("", ENGINE_STRING);
    text.reset = "";

    engine_module m;
    m.name = "system-prompt";
    m.keys = { text };
    return m;
}

ENGINE_MODULE(make_system_prompt);
