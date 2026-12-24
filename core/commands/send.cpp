// send.cpp: send new, send copy, send <id>, a message to another conversation,
// a new one, a copy of this thread or one that stands, whose model answers it
// there; written by a model, it names the conversation it comes from, and so
// many follow each other without the user at most

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "lib/library.h"
#include "lib/models.h"

static const char * const NEW  = "new";
static const char * const COPY = "copy";
static const char * const ON   = "on";

// how many messages a model of this conversation wrote in a row with others
// once it writes one more, or why it does not
static size_t hopped(const context & ctx) {
    const std::string live = library_live(ctx.conversation);
    size_t            hops = 1;
    library_read(ctx.conversation, [&](const conversation & c) {
        hops += conversation_hops(c, live.empty() ? c.leaf.value_or("") : live);
    });
    const std::string most = reader(ctx.draft).get(MAX_HOPS, "").value_or("");
    if (hops > std::stoull(most)) {
        fail(std::string(MAX_HOPS) + " is " + most + ": the user writes before models send more");
    }
    return hops;
}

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
    const std::string text  = join(words_t(args.begin() + (named ? 3 : 1), args.end()), " ");
    if (trim(text).empty()) {
        fail("a message holds a word at least");
    }
    return [word, model, text](context & ctx) {
        words_t names = { NEW, COPY };
        library_each([&](const conversation & c) { names.push_back(c.id); });
        const std::string to      = choose(word, names, "conversation");
        const bool        written = ctx.role == ENGINE_MCP;
        if (ctx.conversation.empty() && (written || to == COPY)) {
            fail("no conversation here");
        }
        if (to == ctx.conversation) {
            fail("a conversation sends nothing to itself");
        }
        if (!model.empty()) {
            layer given               = ctx.draft;
            given[CONVERSATION_MODEL] = model;
            const std::string why     = models_named(reader(given), CONVERSATION_MODEL);
            if (!why.empty()) {
                fail("\"" + model + "\" names no endpoint -> show models");
            }
        }
        ctx.sends.push_back({ to == NEW || to == COPY ? "" : to, ctx.conversation, to == COPY, model, text,
                              written ? ctx.conversation : "", written ? hopped(ctx) : 0 });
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
    c.help    = "write to another conversation, whose model answers there";
    c.more    = R"(send new: one that opens for it, on the model of this one unless on names another
send copy: the same, holding a copy of this thread
send <id>: one that stands; while it answers, it reads the message at its next step

A message a model sends tells where it comes from and how to answer. The answer
enters here as a message and has this model go on: end the reply, never wait for
it. show messages <id> last reads what the other wrote without sending it.
In quotes, \n starts a new line.)";
    c.example = R"(! find a model, have it read something and answer here
show models
send new on hugging-face/Qwen/Qwen4-35B-A3B "Read /srv/app/main.c and send me the bugs you find"
! say more to it, by its id
show conversations
send 4f2a "Look at the tests too")";
    return c;
}

ENGINE_COMMAND(make_send);
