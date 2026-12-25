// scan-pause.cpp: the seconds between two tries of a server that did not list
// what it serves; a module that is one key

#include "engine/engine.h"
#include "lib/listing.h"

static engine_module make_scan_pause() {
    engine_key pause("", ENGINE_NUMBER);
    pause.min   = 0;
    pause.max   = ENGINE_SECONDS_MAX;
    pause.reset = "300";
    pause.help  = "how long to wait before scanning again a server that did not answer";
    pause.takes = "seconds";

    engine_module m;
    m.name = SCAN_PAUSE;
    m.help = "how long to wait before scanning again a server that did not answer";
    m.more =
        "KiSS scans each server for its models or its tools when it starts and when you add one. With 0, a server that "
        "did not answer is scanned again only by scan.";
    m.example = "set scan-pause 60";
    m.keys    = { pause };
    return m;
}

ENGINE_MODULE(make_scan_pause);
