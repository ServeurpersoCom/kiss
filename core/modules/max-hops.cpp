// max-hops.cpp: how many messages the models of conversations send each other
// in a row, none of the user between them; a module that is one key

#include "engine/engine.h"
#include "lib/conversation.h"

static engine_module make_max_hops() {
    engine_key hops("", ENGINE_NUMBER);
    hops.min     = 0;
    hops.max     = 1000000;
    hops.integer = true;
    hops.reset   = "100";
    hops.guard   = true;

    hops.help  = "how many messages models can send each other in a row, with no message from the user";
    hops.takes = "number";

    engine_module m;
    m.name    = MAX_HOPS;
    m.help    = "how many messages models can send each other in a row";
    m.more    = "A message from the user resets the count. With 0, models cannot send messages.";
    m.example = "set max-hops 200";
    m.keys    = { hops };
    return m;
}

ENGINE_MODULE(make_max_hops);
