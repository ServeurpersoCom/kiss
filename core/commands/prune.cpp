// prune.cpp: prune, every message out of the thread of the conversation the
// batch runs in gone, once whoever sends it says yes, as an erase asks it; the
// thread is the one the model answers in while it does

#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

static step_t compile_prune(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "prune" }, args));
    }
    return [](context & ctx) {
        std::string tip  = library_live(ctx.conversation);
        size_t      gone = 0;
        if (!library_read(ctx.conversation, [&](const conversation & c) {
                tip  = tip.empty() ? c.leaf.value_or("") : tip;
                gone = c.entries.size() - conversation_path(c, tip).size();
            })) {
            fail("no conversation here");
        }
        if (!gone) {
            fail("no other branch");
        }
        // the yes names the thread and how much leaves: a branch that grew
        // since the question is asked anew
        const std::string count = std::to_string(gone) + (gone == 1 ? " message" : " messages");
        if (!engine_confirmed(ctx, "prune " + tip + " " + count, "prune the other branches, " + count, true,
                              "pruned")) {
            return std::string();
        }
        ctx.thread = tip;
        return GONE_PREFIX + count;
    };
}

static command make_prune() {
    command c = { { "prune" }, false, compile_prune, nullptr, true };
    c.help    = "delete the old versions of edited messages and retried answers";
    c.more =
        R"(When a message is edited or an answer retried, the old version is kept, with everything that followed it. prune deletes these old versions. The conversation stays as it is displayed now.

KiSS asks for confirmation first. What is deleted cannot be recovered.)";
    return c;
}

ENGINE_COMMAND(make_prune);
