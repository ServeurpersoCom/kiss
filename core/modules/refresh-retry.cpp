// refresh-retry.cpp: the minutes between two tries of a server that did not
// list what it serves; a module that is one key

#include "engine/engine.h"
#include "lib/listing.h"

static engine_module make_refresh_retry() {
    engine_key minutes("", ENGINE_NUMBER);
    minutes.min   = 0;
    minutes.max   = 1440;
    minutes.reset = "5";
    minutes.help  = "how long to wait before asking again a server that did not answer";
    minutes.takes = "minutes";

    engine_module m;
    m.name = REFRESH_RETRY;
    m.help = "how long to wait before asking again a server that did not answer";
    m.more =
        "KiSS asks each server for its models or its tools when it starts and when you add one. With 0, a server that "
        "did not answer is asked again only by refresh.";
    m.example = "set refresh-retry 1";
    m.keys    = { minutes };
    return m;
}

ENGINE_MODULE(make_refresh_retry);
