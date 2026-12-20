// title.cpp: title <title>, the conversation the batch runs in taking it once
// the batch holds; a title is no configuration, no save keeps it

#include "engine/registry.h"
#include "engine/run.h"
#include "lib/conversation.h"

static step_t compile_title(const words_t & args) {
    if (args.empty()) {
        throw incomplete();
    }
    const std::string title = join(args, " ");
    if (trim(title).empty()) {
        fail("a title holds a word at least");
    }
    if (title.find('\n') != std::string::npos) {
        fail("a title holds one line");
    }
    if (conversation_cut(title, TITLE_LENGTH) != title) {
        fail("a title holds " + std::to_string(TITLE_LENGTH) + " characters at most");
    }
    return [title](context & ctx) {
        if (ctx.conversation.empty()) {
            fail("no conversation here");
        }
        ctx.title = title;
        return std::string();
    };
}

static words_t next_title(const completing & c) {
    return c.args.empty() ? words_t{ hint("title") } : words_t{};
}

static command make_title() {
    return { { "title" }, false, compile_title, next_title };
}

ENGINE_COMMAND(make_title);
