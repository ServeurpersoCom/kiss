// compact.cpp: compact, the conversation the batch runs in compacting its
// history once the batch holds: the steps the model reads but the preserved
// last ones fold into a summary, as they do once a request reaches the
// trigger of the model; typed by the user, a turn of its own writes the
// summary, run by the model, it folds before its next request

#include "engine/registry.h"
#include "engine/run.h"

static step_t compile_compact(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "compact" }, args));
    }
    return [](context & ctx) {
        if (ctx.conversation.empty()) {
            fail("no conversation here");
        }
        ctx.compact = true;
        return std::string();
    };
}

static command make_compact() {
    command c = { { "compact" }, false, compile_compact, nullptr };
    c.help    = "replace the old messages with a summary, to free room for the model";
    c.more =
        R"(The model then reads the summary and the last messages instead of the whole conversation. The user still sees every message.
To do it automatically past a certain size: set models compaction-trigger-tokens)";
    return c;
}

ENGINE_COMMAND(make_compact);
