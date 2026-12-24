// models.cpp: the models module: every setting of a model, the model named as
// the item endpoint/model as set model takes it, the parameters of a request
// under their own names, each sent only when set and only by a protocol that
// sends it, then when its history compacts, the tokens a request holds once
// answered that fold it before the next, none never, and the last steps a
// summary keeps, none when unset; its items, the models every endpoint
// serves, endpoint/model, as sources/models.cpp asks them; the page runs it
// too

#include "engine/engine.h"
#include "engine/text.h"
#include "lib/compaction.h"
#include "lib/protocol.h"

// every model is one of an endpoint, and none holds a parameter the protocol
// of its endpoint never sends
static std::string validate(const engine_reader & config) {
    for (const std::string & item : config.names("models")) {
        std::optional<std::string> endpoint;
        for (const std::string & name : config.names("endpoints")) {
            endpoint = starts_with(item, name + MODEL_SEPARATOR) ? name : endpoint;
        }
        if (!endpoint) {
            return "models " + item + " names no endpoint -> no models " + item;
        }
        const std::string speaks = config.get("endpoints protocol", *endpoint).value_or("");
        for (const protocol * p : api_protocols()) {
            for (const std::string & key : speaks == p->name ? p->drops : std::vector<std::string>{}) {
                if (config.get("models " + key, item)) {
                    return "models " + key + " " + item + ": " + p->name + " never sends it -> no models " + key + " " +
                           item;
                }
            }
        }
    }
    return "";
}

static engine_key number(const char * name, const char * help, double min, std::optional<double> max, bool integer) {
    engine_key k(name, ENGINE_NUMBER);
    k.help    = help;
    k.item    = "endpoint/model";
    k.named   = true;
    k.min     = min;
    k.max     = max;
    k.integer = integer;
    return k;
}

static engine_module make_models() {
    engine_key seed("seed", ENGINE_NUMBER);
    seed.named   = true;
    seed.integer = true;

    // as the template of the model reads it: low, medium, high or its own
    engine_key effort("reasoning_effort", ENGINE_STRING);
    effort.named = true;

    seed.help    = "the same seed, the same reply";
    seed.item    = "endpoint/model";
    effort.help  = "how much it thinks, low, medium, high or its own";
    effort.takes = "word";
    effort.item  = "endpoint/model";

    engine_module m;
    m.name     = "models";
    m.help     = "the settings of each model, sent only when set";
    m.example  = R"(show models
set models temperature hugging-face/Qwen/Qwen4-35B-A3B 0.7
set models compaction-trigger-tokens hugging-face/Qwen/Qwen4-35B-A3B 200000)";
    m.keys     = { number("temperature", "how much it varies", 0, std::nullopt, false),
                   number("top_p", "the likeliest tokens up to that share", 0, 1, false),
                   number("top_k", "that many of the likeliest tokens", 0, std::nullopt, true),
                   number("min_p", "the tokens at least that likely beside the best", 0, 1, false),
                   number("max_tokens", "the length of a reply at most", 1, std::nullopt, true),
                   number("presence_penalty", "less of what was said", -2, 2, false),
                   number("frequency_penalty", "less of what was said often", -2, 2, false),
                   seed,
                   effort,
                   number(COMPACTION_TRIGGER, "summarize the history once a request holds that many tokens", 1,
                          std::nullopt, true),
                   number(COMPACTION_PRESERVE, "the last steps a summary leaves as written", 0, std::nullopt, true) };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_models);
