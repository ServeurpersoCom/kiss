// max-hops.cpp: how many messages the models of conversations send each other
// in a row, none of the user between them; a module that is one key

#include "engine/engine.h"
#include "lib/conversation.h"

static engine_module make_max_hops() {
    engine_key hops("", ENGINE_NUMBER);
    hops.min     = 0;
    hops.max     = 1000000;
    hops.integer = true;
    hops.reset   = "30";
    hops.guard   = true;

    hops.help  = "how many messages models may send each other before the user writes again";
    hops.takes = "number";

    engine_module m;
    m.name    = MAX_HOPS;
    m.help    = "the messages models may send each other in a row";
    m.more    = "A message of the user starts the count again. 0 keeps models from sending any.";
    m.example = "set max-hops 50";
    m.keys    = { hops };
    return m;
}

ENGINE_MODULE(make_max_hops);
