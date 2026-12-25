// stop.cpp: stop <id>, the turn that runs in another conversation stopped as
// its user stops it: the conversation stays, with what its model wrote so far

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

static step_t compile_stop(const words_t & args) {
    if (args.empty()) {
        throw incomplete();
    }
    if (args.size() > 1) {
        fail(beyond({ "stop", args[0] }, words_t(args.begin() + 1, args.end())));
    }
    const std::string word = args[0];
    return [word](context & ctx) {
        words_t names;
        library_each([&](const conversation & c) { names.push_back(c.id); });
        const std::string to = choose(word, names, "conversation");
        if (ctx.conversation.empty() && ctx.role != ENGINE_ADMIN) {
            fail("no conversation here");
        }
        if (to == ctx.conversation) {
            fail("a conversation does not stop itself");
        }
        engine_message m;
        m.to     = to;
        m.source = ctx.conversation;
        m.stop   = true;
        ctx.sends.push_back(m);
        return std::string();
    };
}

static words_t next_stop(const completing & c) {
    return c.args.empty() ? words_t{ hint("id") } : words_t{};
}

static command make_stop() {
    command c = { { "stop" }, false, compile_stop, next_stop };
    c.usage   = "<id>";
    c.help    = "stop the answer being written in another conversation";
    c.more =
        "The conversation stays, with what its model wrote so far. Write to it again with send <id>, in a later "
        "call: a turn takes a moment to end.";
    c.example = R"(! a conversation that goes on for too long
show conversations
stop 4f2a)";
    return c;
}

ENGINE_COMMAND(make_stop);
