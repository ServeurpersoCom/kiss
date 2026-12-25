// send.cpp: send new, send copy, send <id>, a message to another conversation,
// a new one, a copy of this thread or one that stands, whose model answers it
// there as it answers its user; nothing comes back, the sender reads it

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "lib/library.h"
#include "lib/models.h"

static const char * const NEW  = "new";
static const char * const COPY = "copy";
static const char * const ON   = "on";

static step_t compile_send(const words_t & args) {
    if (args.size() < 2) {
        throw incomplete();
    }
    const std::string word  = args[0];
    const bool        opens = !pick(word, { NEW, COPY }, "conversation").empty();
    const bool        named = opens && args[1] == ON;
    if (named && args.size() < 4) {
        throw incomplete();
    }
    const std::string model = named ? args[2] : "";
    if (named && model.empty()) {
        fail("an empty model names nothing -> send " + word + " <message>");
    }
    const std::string text = join(words_t(args.begin() + (named ? 3 : 1), args.end()), " ");
    if (const std::string why = conversation_wordless(text); !why.empty()) {
        fail(why);
    }
    return [word, model, text](context & ctx) {
        words_t names = { NEW, COPY };
        library_each([&](const conversation & c) { names.push_back(c.id); });
        const std::string to = choose(word, names, "conversation");
        if (ctx.conversation.empty() && (ctx.role != ENGINE_ADMIN || to == COPY)) {
            fail("no conversation here");
        }
        if (to == ctx.conversation) {
            fail("a conversation sends nothing to itself");
        }
        const std::string lacks = model.empty() ? "" : models_lacks(reader(ctx.draft), model);
        if (!lacks.empty()) {
            fail("\"" + model + "\" names no " + lacks + " -> show models");
        }
        ctx.sends.push_back({ to == NEW || to == COPY ? "" : to, ctx.conversation, to == COPY, model, text });
        return std::string();
    };
}

static words_t next_send(const completing & c) {
    if (c.args.empty()) {
        return { NEW, COPY, hint("id") };
    }
    const bool opens = c.args[0] == NEW || c.args[0] == COPY;
    if (opens && c.args.size() == 1) {
        return { ON, hint("message") };
    }
    if (opens && c.args.size() == 2 && c.args[1] == ON) {
        const auto models = c.known.find("models");
        return models == c.known.end() ? words_t{} : models->second;
    }
    return { hint("message") };
}

static command make_send() {
    command c = { { "send" }, false, compile_send, next_send };
    c.usage   = "new [on <model>] <message> | copy [on <model>] <message> | <id> <message>";
    c.help    = "send a message to another conversation, where a model answers it";
    c.more    = R"(send new: open a new conversation, with the default model, or with the one named after on
send copy: open a copy of this conversation, with the messages of its current branch and its model, or the one named after on
send <id>: write to an existing conversation, even while its model is answering

The other conversation receives the message as one from its user, and its model answers there. Nothing comes back by itself: read the answer with show messages <id> last, which says still writing until it is over. To end an answer that goes on for too long: stop <id>

Worth it for independent tasks that are long to do and short to report. Say what to reach and how to measure it, not how to do it: each model finds its own way.
For a message of several lines, write \n inside quotes.)";
    c.example = R"(! give the same open task to three models, each in its own conversation, then keep the best
send new on local/qwen "Copy /srv/app to /tmp/try-1, make its JSON parser as fast as you can. Log each timing in /tmp/bench-1.log"
send new on local/gemma "Copy /srv/app to /tmp/try-2, make its JSON parser as fast as you can. Log each timing in /tmp/bench-2.log"
send new on local/phi "Copy /srv/app to /tmp/try-3, make its JSON parser as fast as you can. Log each timing in /tmp/bench-3.log"
! later, in another call, read each answer: still writing means wait and read again
show messages 4f2a last)";
    return c;
}

ENGINE_COMMAND(make_send);
