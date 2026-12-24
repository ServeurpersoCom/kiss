// erase.cpp: erase a configuration, erase conversations, erase <id> [<id> ...]

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

#include <algorithm>

// IOS erase: a whole thing gone at once, once whoever sends it says yes, as
// IOS takes its [confirm]: the running-config back to the factory configuration, the
// startup-config gone so the server starts on it, a save gone, or
// conversations, every one but the pinned ones, or those named by
// their ids, a prefix being enough, pinned or not
static step_t compile_erase(const words_t & args) {
    if (args.empty()) {
        throw incomplete();
    }
    const words_t words = args;
    return [words](context & ctx) {
        // what each conversation is named by and shows as
        std::vector<conversation> all;
        const words_t             configs = engine_configs();
        words_t                   ids;
        library_each([&](const conversation & c) {
            all.push_back({ c.id, c.title, c.updated, c.pinned, {}, {} });
            ids.push_back(c.id);
        });
        // one word names anything, several name conversations alone
        words_t named;
        if (words.size() == 1) {
            words_t names = { CONVERSATIONS };
            names.insert(names.end(), configs.begin(), configs.end());
            names.insert(names.end(), ids.begin(), ids.end());
            named.push_back(choose(words[0], names, "configuration or conversation"));
        } else {
            for (const std::string & word : words) {
                named.push_back(choose(word, ids, "conversation"));
            }
        }
        const std::string & name = named[0];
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
            if (name == CONVERSATIONS ? !c.pinned : std::find(named.begin(), named.end(), c.id) != named.end()) {
                gone.push_back(c);
            }
        }
        if (gone.empty()) {
            fail("no conversation to erase");
        }
        // the yes names what it erases: one that answers an earlier question
        // erases no conversation that came since, the question asked anew
        words_t keys, shown;
        for (const conversation & c : gone) {
            keys.push_back(c.id);
            shown.push_back(conversation_shown(c.id) + conversation_titled(c.title));
        }
        // asked by its title, else as this conversation; several named, each
        // by its id and its title, all of them by their number
        const std::string titled   = gone.size() == 1 ? conversation_titled(gone[0].title) : "";
        const std::string question = gone.size() == 1 ? "erase" + (titled.empty() ? " this conversation" : titled) :
                                                        "erase " + std::to_string(gone.size()) + " conversations" +
                                                            (words.size() > 1 ? ": " + join(shown, ", ") : "");
        if (!engine_confirmed(ctx, "erase " + join(keys, " "), question, true, "erased")) {
            return std::string();
        }
        ctx.forget.insert(ctx.forget.end(), keys.begin(), keys.end());
        return GONE_PREFIX + join(shown, (std::string("\n") + GONE_PREFIX).c_str());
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
    c.usage   = "<id> [<id> ...] | conversations | <config>";
    c.help    = "delete conversations, a save or settings";
    c.more    = R"(erase <id>: delete a conversation. The first characters of its id are enough
erase <id> <id>: delete several conversations
erase conversations: delete all the conversations, except the pinned ones
erase running-config: go back to the default settings now
erase startup-config: go back to the default settings at the next start
erase <save>: delete a save

KiSS asks for confirmation first. What is deleted cannot be recovered.)";
    c.example = R"(! find the id of a conversation, then delete it
show conversations
erase 4f2a
! delete the save named lab
erase lab)";
    return c;
}

ENGINE_COMMAND(make_erase);
