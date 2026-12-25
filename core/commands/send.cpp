// send.cpp: send new, send copy, send <id>, a message to another conversation,
// a new one, a copy of this thread or one that stands, whose model answers it
// there; sent from a conversation, it names the one it comes from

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
    c.more    = R"(send new: open a new conversation, with the same model, or with the one named after on
send copy: open a copy of this conversation, with the messages of its current branch
send <id>: write to an existing conversation, even while its model is answering

A message sent from a conversation tells the model that receives it how to reply: with send, to this conversation. The reply arrives here as a new message and wakes this model up. So after sending, end the answer: do not wait, do not check in a loop.

To read the other conversation at any time: show messages <id> last
For a message of several lines, write \n inside quotes.)";
    c.example = R"(! ask another model to do something and to reply here
send new on hugging-face/Qwen/Qwen4-35B-A3B "Read /srv/app/main.c and send me the bugs you find"
! find the id of a conversation, then write to it
show conversations
send 4f2a "Look at the tests too")";
    return c;
}

ENGINE_COMMAND(make_send);
