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
    c.help    = "summarize the history of this conversation";
    c.more    = R"(The model then reads the summary and the last messages. The thread keeps every one.
models compaction-trigger-tokens does it by itself, at the size you choose.)";
    return c;
}

ENGINE_COMMAND(make_compact);
