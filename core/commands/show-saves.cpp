// show-saves.cpp: show saves, every save, oldest first, each by its name and
// its date; show saves <name>, one save as its file reads now, over what the
// site of the host sets

#include "engine/archive.h"
#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"

static const char * const SAVES = "saves";

static step_t compile_show_saves(const words_t & args) {
    if (args.size() > 1) {
        fail(beyond({ "show", SAVES, args[0] }, words_t(args.begin() + 1, args.end())));
    }
    const words_t words = args;
    return [words](context &) {
        const std::vector<archive_save> saves = archive_saves();
        if (!words.empty()) {
            words_t names;
            for (const archive_save & s : saves) {
                names.push_back(s.name);
            }
            const words_t lines = layer_lines(over_factory(saved_layer(choose(words[0], names, "save"))), false);
            return lines.empty() ? comment("every key is at its default") : join(lines, "\n");
        }
        words_t out;
        for (const archive_save & s : saves) {
            out.push_back(comment(s.name + " " + local_time(s.date)));
        }
        return out.empty() ? comment("nothing saved yet") : join(out, "\n");
    };
}

static words_t next_show_saves(const completing & c) {
    words_t names;
    if (c.args.empty()) {
        for (const archive_save & s : archive_saves()) {
            names.push_back(s.name);
        }
    }
    return names;
}

static command make_show_saves() {
    command c = {
        { "show", SAVES },
        false, compile_show_saves, next_show_saves
    };
    c.usage   = "[name]";
    c.help    = "list the saves, or show the settings in one";
    c.more    = "A save is made with copy.";
    c.example = R"(copy running-config lab
show saves
show saves lab)";
    return c;
}

ENGINE_COMMAND(make_show_saves);
