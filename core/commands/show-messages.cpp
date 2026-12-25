// show-messages.cpp: show messages <id>, the messages of the thread of a
// conversation, numbered from the first; show messages <id> <n>, or last, the
// text of one as it was written, whoever asks, another conversation included

#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "lib/library.h"

#include <sstream>

static const char * const MESSAGES = "messages";
static const char * const LAST     = "last";
static const char * const WRITING  = "still writing";

// what a message says: the text of the user, or what a reply wrote for the
// user round by round, its thinking, its calls and its summaries aside
static std::string said(const conversation_entry & e) {
    if (e.role == ROLE_USER) {
        return e.text;
    }
    words_t out;
    for (const conversation_round & r : e.rounds) {
        if (!r.kept && !r.text.empty()) {
            out.push_back(r.text);
        }
    }
    return join(out, "\n\n");
}

// the first words of a message, on one line
static std::string opening(const std::string & text) {
    std::istringstream in(text);
    words_t            words;
    for (std::string w; in >> w;) {
        words.push_back(w);
    }
    return conversation_titled(conversation_cut(join(words, " "), TITLE_LENGTH));
}

static step_t compile_show_messages(const words_t & args) {
    if (args.empty()) {
        throw incomplete();
    }
    if (args.size() > 2) {
        fail(beyond({ "show", MESSAGES, args[0], args[1] }, words_t(args.begin() + 2, args.end())));
    }
    const std::string word  = args[0];
    std::string       which = args.size() > 1 ? args[1] : "";
    if (which.find_first_not_of("0123456789") != std::string::npos) {
        which = choose(which, { LAST }, "message");
    }
    return [word, which](context &) {
        words_t ids;
        library_each([&](const conversation & c) { ids.push_back(c.id); });
        const std::string id   = choose(word, ids, "conversation");
        const std::string live = library_live(id);
        std::string       out;
        library_read(id, [&](const conversation & c) {
            std::vector<const conversation_entry *> thread;
            for (const conversation_entry * e : conversation_path(c, live.empty() ? c.leaf.value_or("") : live)) {
                // a reply that wrote nothing for the user is no message, unless
                // it is being written
                if (e->role != ROLE_CLI && !e->compaction && (e->id == live || !said(*e).empty())) {
                    thread.push_back(e);
                }
            }
            if (thread.empty()) {
                out = comment("no message yet");
                return;
            }
            if (which.empty()) {
                words_t lines;
                for (const conversation_entry * e : thread) {
                    lines.push_back(comment(std::to_string(lines.size() + 1) +
                                            (e->role == ROLE_USER ? " user " : " model ") + local_time(e->time) +
                                            opening(said(*e)) + (e->id == live ? std::string(" ") + WRITING : "")));
                }
                out = join(lines, "\n");
                return;
            }
            // a number too long for a size is past the last one all the same
            const size_t at = which == LAST ? thread.size() : (size_t) strtoull(which.c_str(), nullptr, 10);
            if (at < 1 || at > thread.size()) {
                fail("no message " + which + ", the last is " + std::to_string(thread.size()));
            }
            const conversation_entry & e = *thread[at - 1];
            words_t                    lines;
            if (const std::string text = said(e); !text.empty()) {
                lines.push_back(text);
            }
            if (e.id == live) {
                lines.push_back(comment(WRITING));
            } else if (e.error) {
                lines.push_back(comment("it failed: " + *e.error));
            }
            out = join(lines, "\n");
        });
        return out;
    };
}

static words_t next_show_messages(const completing & c) {
    return c.args.empty() ? words_t{ hint("id") } : c.args.size() == 1 ? words_t{ LAST, hint("number") } : words_t{};
}

static command make_show_messages() {
    command c = {
        { "show", MESSAGES },
        false, compile_show_messages, next_show_messages
    };
    c.usage = "<id> [last|<number>]";
    c.help  = "list the messages of a conversation, or read one";
    c.more =
        "Without a number, each message is listed with its number and its first words. With a number, or last, the "
        "full text of that message is shown. A finished reply with no text is not listed, one being written is: last "
        "is the last message listed.";
    c.example = R"(! find the id, list the messages, then read the last one
show conversations
show messages 4f2a
show messages 4f2a last)";
    return c;
}

ENGINE_COMMAND(make_show_messages);
