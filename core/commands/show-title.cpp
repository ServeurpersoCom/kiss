// show-title.cpp: show title, the title of the conversation the batch runs
// in, as the line that sets it

#include "engine/parse.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

static step_t compile_show_title(const words_t & args) {
    if (!args.empty()) {
        fail(beyond({ "show", "title" }, args));
    }
    return [](context & ctx) {
        if (ctx.conversation.empty()) {
            fail("no conversation here");
        }
        std::string title = ctx.title.value_or("");
        if (!ctx.title) {
            library_each([&](const conversation & c) {
                if (c.id == ctx.conversation) {
                    title = c.title;
                }
            });
        }
        return title.empty() ? comment("no title yet") : "title " + quote(title);
    };
}

static command make_show_title() {
    return {
        { "show", "title" },
        false, compile_show_title, nullptr
    };
}

ENGINE_COMMAND(make_show_title);
