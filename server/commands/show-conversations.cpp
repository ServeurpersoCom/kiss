// show-conversations.cpp: show conversations, newest first, each by its id,
// its date and its title when it has one, the one the batch was sent in marked

#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

static const char * const MARK = "* ";

static step_t compile_show_conversations(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "show", CONVERSATIONS }, args));
    }
    return [](context & ctx) {
        words_t out;
        library_each([&](const conversation & c) {
            const std::string mark = c.id == ctx.conversation ? MARK : "";
            out.push_back(
                comment(mark + conversation_shown(c.id) + " " + local_time(c.updated) + conversation_titled(c.title)));
        });
        return out.empty() ? comment("no conversation yet") : join(out, "\n");
    };
}

static command make_show_conversations() {
    return {
        { "show", CONVERSATIONS },
        false, compile_show_conversations, nullptr
    };
}

ENGINE_COMMAND(make_show_conversations);
