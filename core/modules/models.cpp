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
#include "lib/remote.h"

#include <algorithm>

// every model is one of an endpoint, and none holds a parameter the protocol
// of its endpoint never sends
static std::string validate(const engine_reader & config) {
    const words_t endpoints = config.names("endpoints");
    for (const std::string & item : config.names("models")) {
        const std::string endpoint = remote_item(item).first;
        if (std::find(endpoints.begin(), endpoints.end(), endpoint) == endpoints.end()) {
            return "models " + item + " names no endpoint -> no models " + item;
        }
        const std::string speaks = config.get("endpoints protocol", endpoint).value_or("");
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

    seed.help    = "with the same seed, the same question gets the same answer, if the server supports it";
    seed.item    = "endpoint/model";
    effort.help  = "how much the model thinks: low, medium, high, or another level it accepts";
    effort.takes = "word";
    effort.item  = "endpoint/model";

    engine_module m;
    m.name     = "models";
    m.help     = "the parameters of each model";
    m.more     = "A parameter that is not set is not sent, and the server uses its own value.";
    m.example  = R"(set models temperature hugging-face/Qwen/Qwen4-35B-A3B 0.7
! summarize automatically from 200,000 tokens
set models compaction-trigger-tokens hugging-face/Qwen/Qwen4-35B-A3B 200000)";
    m.keys     = { number("temperature", "how random the answers are, 0 being the most predictable", 0, std::nullopt,
                          false),
                   number("top_p", "choose only among the most likely tokens, up to this total probability", 0, 1, false),
                   number("top_k", "choose only among this number of the most likely tokens", 0, std::nullopt, true),
                   number("min_p", "ignore the tokens less likely than this fraction of the most likely one", 0, 1, false),
                   number("max_tokens", "the maximum length of an answer, in tokens", 1, std::nullopt, true),
                   number("presence_penalty", "above 0, avoid the words already used", -2, 2, false),
                   number("frequency_penalty", "above 0, avoid the words already used often", -2, 2, false),
                   seed,
                   effort,
                   number(COMPACTION_TRIGGER,
                          "summarize the old messages automatically when the conversation reaches this number of tokens", 1,
                          std::nullopt, true),
                   number(COMPACTION_PRESERVE,
                          "how many of the last steps the summary leaves as they are, a step being a message or one round "
                              "of an answer",
                          0, std::nullopt, true) };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_models);
