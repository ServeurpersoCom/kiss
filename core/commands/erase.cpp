// erase.cpp: erase a configuration, erase conversations, erase <id>

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

#include <algorithm>

// IOS erase: a whole thing gone at once, once whoever sends it says yes, as
// IOS takes its [confirm]: the running-config back to the factory configuration, the
// startup-config gone so the server starts on it, a save gone, or
// conversations, every one but the pinned ones, or one by its id, a prefix
// being enough, pinned or not
static step_t compile_erase(const words_t & args) {
    if (args.empty()) {
        throw incomplete();
    }
    if (args.size() > 1) {
        fail(beyond({ "erase", args[0] }, words_t(args.begin() + 1, args.end())));
    }
    const std::string word = args[0];
    return [word](context & ctx) {
        // what each conversation is named by and shows as
        std::vector<conversation> all;
        const words_t             configs = engine_configs();
        words_t                   names   = { CONVERSATIONS };
        names.insert(names.end(), configs.begin(), configs.end());
        library_each([&](const conversation & c) {
            all.push_back({ c.id, c.title, c.updated, c.pinned, {}, {} });
            names.push_back(c.id);
        });
        const std::string name = choose(word, names, "configuration or conversation");
        if (std::find(configs.begin(), configs.end(), name) != configs.end()) {
            if (!engine_confirmed(ctx, "erase " + name, "erase " + name, true, "erased")) {
                return std::string();
            }
            if (name == RUNNING_CONFIG) {
                ctx.draft.clear();
            } else {
                ctx.erases.push_back(name);
            }
            return std::string();
        }
        std::vector<conversation> gone;
        for (const conversation & c : all) {
            if (name == CONVERSATIONS ? !c.pinned : c.id == name) {
                gone.push_back(c);
            }
        }
        if (gone.empty()) {
            fail("no conversation to erase");
        }
        // asked by its title, else as this conversation
        const std::string titled   = gone.size() == 1 ? conversation_titled(gone[0].title) : "";
        const std::string question = gone.size() == 1 ? "erase" + (titled.empty() ? " this conversation" : titled) :
                                                        "erase " + std::to_string(gone.size()) + " conversations";
        // the yes names what it erases: one that answers an earlier question
        // erases no conversation that came since, the question asked anew
        words_t           ids;
        for (const conversation & c : gone) {
            ids.push_back(c.id);
        }
        if (!engine_confirmed(ctx, "erase " + join(ids, " "), question, true, "erased")) {
            return std::string();
        }
        words_t out;
        for (const conversation & c : gone) {
            ctx.forget.push_back(c.id);
            out.push_back(GONE_PREFIX + conversation_shown(c.id) + conversation_titled(c.title));
        }
        return join(out, "\n");
    };
}

static words_t next_erase(const completing & c) {
    if (!c.args.empty()) {
        return {};
    }
    words_t names = { CONVERSATIONS };
    for (const std::string & n : engine_configs()) {
        names.push_back(n);
    }
    names.push_back(hint("id"));
    return names;
}

static command make_erase() {
    command c = { { "erase" }, false, compile_erase, next_erase, true };
    c.usage   = "<id> | conversations | <config>";
    c.help    = "erase a conversation, all but the pinned ones, or a configuration";
    c.more    = "erase running-config goes back to the defaults, erase startup-config starts on them.";
    return c;
}

ENGINE_COMMAND(make_erase);
