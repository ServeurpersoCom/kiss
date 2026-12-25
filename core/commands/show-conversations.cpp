// show-conversations.cpp: show conversations, newest first, each by its id,
// its date, its title, its own model and the next message it scheduled when it
// has them, the one the batch was sent in marked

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
            // the conversation of the batch as the batch leaves it
            const bool   here = c.id == ctx.conversation;
            conversation shown;
            if (here) {
                library_keeps(shown, ctx.here);
            }
            const conversation & as = here ? shown : c;
            out.push_back(comment((here ? MARK : "") + conversation_shown(c.id) + " " + local_time(c.updated) +
                                  conversation_titled(as.title) + (as.model.empty() ? "" : " on " + as.model) +
                                  (as.scheduled.empty() ? "" : " next " + as.scheduled.begin()->first)));
        });
        return out.empty() ? comment("no conversation yet") : join(out, "\n");
    };
}

static command make_show_conversations() {
    command c = {
        { "show", CONVERSATIONS },
        false, compile_show_conversations, nullptr
    };
    c.help = "list the conversations";
    c.more =
        "Each line gives the id, the date and the title, then the model if the conversation has its own, and the "
        "moment of the next scheduled message, in UTC, if there is one. * marks the current conversation.";
    return c;
}

ENGINE_COMMAND(make_show_conversations);
