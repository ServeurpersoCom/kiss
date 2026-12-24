// endpoints.cpp: the endpoints module, which the page runs too: the LLM
// servers the agent of its host talks to: the URL, the protocol it speaks, the key and the header that carries it, more headers,
// the seconds it has, and how a reply is asked again

#include "engine/engine.h"
#include "lib/protocol.h"
#include "lib/remote.h"

// the protocol an item speaks, as its key falls back to the header of it
static std::string fallback(const engine_reader & config, const std::string & name) {
    return api_protocol(config.get("endpoints protocol", name).value_or(""))->key;
}

static std::string validate(const engine_reader & config) {
    return remote_rules(config, "endpoints", [&](const std::string & name) { return fallback(config, name); });
}

static engine_module make_endpoints() {
    engine_key url("url", ENGINE_URL);
    url.named = true;

    // how the endpoint speaks, a file of protocols/ by its name
    engine_key speaks("protocol", ENGINE_ENUM);
    speaks.named = true;
    for (const protocol * p : api_protocols()) {
        speaks.values.push_back(p->name);
    }
    speaks.reset = speaks.values[0];

    engine_key key("key", ENGINE_SECRET);
    key.named = true;

    // the header that carries the key, Header or Header: Scheme, the one of
    // the protocol unless set
    engine_key auth("auth-header", ENGINE_STRING);
    auth.named = true;

    // sent with every request, Name: value pairs split by ;
    engine_key headers("headers", ENGINE_STRING);
    headers.named = true;

    // seconds the endpoint may stay silent
    engine_key timeout("timeout", ENGINE_NUMBER);
    timeout.named = true;
    timeout.min   = 0.1;
    timeout.reset = "120";

    // the times a reply is asked again while the endpoint answers a status
    // that passes, 0 never, and the seconds between two of them
    engine_key retries("max-retries", ENGINE_NUMBER);
    retries.named   = true;
    retries.min     = 0;
    retries.integer = true;
    retries.reset   = "1800";

    engine_key pause("retry-pause", ENGINE_NUMBER);
    pause.named = true;
    pause.min   = 0;
    pause.reset = "2";

    url.help      = "its address, /v1 included";
    speaks.help   = "the API it speaks";
    key.help      = "its key";
    auth.help     = "the header that carries the key, the one of the protocol unless set";
    auth.takes    = "Header: Scheme";
    headers.help  = "more headers, split by ;";
    headers.takes = "Name: value; ...";
    timeout.help  = "how long it may stay silent";
    timeout.takes = "seconds";
    retries.help  = "how many times a busy endpoint is asked again";
    pause.help    = "the wait between two of them";
    pause.takes   = "seconds";

    engine_module m;
    m.name     = "endpoints";
    m.help     = "the LLM servers";
    m.example  = R"(set endpoints url hugging-face https://router.huggingface.co/v1
set endpoints key hugging-face
! KiSS then asks the user for the key, out of the chat
show models
set model hugging-face/Qwen/Qwen4-35B-A3B
! one of this machine
set endpoints url local http://127.0.0.1:8080/v1)";
    m.keys     = { url, speaks, key, auth, headers, timeout, retries, pause };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_endpoints);
