// model.cpp: the model the agent of its host answers with, in a conversation
// without one of its own; a module that is one key, which the page runs too

#include "engine/engine.h"
#include "lib/models.h"

static std::string validate(const engine_reader & config) {
    return models_named(config, DEFAULT_MODEL);
}

static engine_module make_model() {
    // endpoint/model; an endpoint alone: its one model; empty: the one model
    // of the one endpoint
    engine_key model("", ENGINE_STRING);
    model.of    = "models";
    model.reset = "";

    model.help  = "the model that answers, except in conversations that have their own";
    model.takes = "endpoint[/model]";

    engine_module m;
    m.name     = DEFAULT_MODEL;
    m.help     = "the model that answers";
    m.more     = "An endpoint alone, without a model, answers with the only model it has.";
    m.example  = R"(show models
set model hugging-face/Qwen/Qwen4-35B-A3B
! a server that runs one model, whatever its name
set model llama-server)";
    m.keys     = { model };
    m.validate = validate;
    return m;
}

ENGINE_MODULE(make_model);
