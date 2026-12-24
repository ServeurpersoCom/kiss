// help.cpp: what the CLI tells of itself

#include "engine/help.h"

#include "engine/near.h"
#include "engine/parse.h"
#include "engine/registry.h"
#include "engine/schema.h"

#include <algorithm>
#include <cstdio>
#include <set>

static const char * const INTRO =
    "KiSS is configured with command lines, like a Cisco IOS router.\n"
    "\n"
    "A setting applies as soon as it is set. write saves it for the next start.\n"
    "End a line with ? to see what can follow: set endpoints ?\n"
    "A word can be shortened as long as only one matches: sh run\n"
    "Put a text between quotes: set system-prompt \"Be brief\"\n"
    "Never write a key or a password in a line. Leave it out and KiSS asks the user for it: set endpoints key "
    "hugging-face\n"
    "When a line needs the approval of the user, KiSS asks for it. If they refuse, do not try again.\n"
    "To keep only some lines of an output: show running-config | include endpoints\n"
    "\n"
    "In this help, <word> is to be replaced, [word] is optional, a | b is a choice, and [120] at the end of a line is "
    "the default value.";

static const char * const FILTER = "filter";

static const char * const FILTERS =
    "| include <pattern>: keep the lines that match\n"
    "| exclude <pattern>: remove the lines that match\n"
    "| begin <pattern>: start at the first line that matches\n"
    "| count <pattern>: count the lines that match\n"
    "\n"
    "Add a filter at the end of any line. The pattern is a regular expression, and case matters.\n"
    "\n"
    "Example:\n"
    "show running-config | include endpoints\n"
    "show running-config | exclude ^set (tools|style)";

static const char * const MORE = "For more: help <word>, or help all for everything.";

// a line of a list: what to type, then what it is
using row_t = std::pair<std::string, std::string>;

static std::string listed(const std::vector<row_t> & rows) {
    words_t out;
    for (const row_t & r : rows) {
        out.push_back(r.first + (r.second.empty() ? "" : ": " + r.second));
    }
    return join(out, "\n");
}

// a bound as a line writes it
static std::string bound(double n) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.15g", n);
    return buf;
}

// what a key takes after its name, as its kind tells it unless it says so
static std::string takes(const engine_key & k) {
    if (!k.takes.empty()) {
        return "<" + k.takes + ">";
    }
    switch (k.kind) {
        case ENGINE_ENUM:
            return join(k.values, "|");
        case ENGINE_URL:
            return "<url>";
        case ENGINE_NUMBER:
            return k.min && k.max ? "<" + bound(*k.min) + ".." + bound(*k.max) + ">" : "<number>";
        case ENGINE_SECRET:
            return "";
        default:
            return "<text>";
    }
}

static row_t key_row(const engine_module & m, const engine_key & k) {
    std::string typed = flat(m) ? m.name : k.name;
    typed += k.named ? " <" + (k.item.empty() ? "name" : k.item) + ">" : "";
    const std::string value = takes(k);
    typed += value.empty() ? "" : " " + value;
    std::string told = k.help;
    told += k.kind == ENGINE_SECRET ? ". KiSS asks the user for it" : "";
    told += k.admin ? ". Only in the startup-config or on the console" : "";
    told += k.guard ? ". A model needs the approval of the user to set it" : "";
    // a reset value the machine gives, its name, its directory, is not told
    told += k.reset && !k.reset->empty() && !k.measured ? " [" + *k.reset + "]" : "";
    return { typed, trim(told) };
}

// what the lines before leave to say, then the lines that use it
static std::string more(const std::string & text, const std::string & example) {
    return (text.empty() ? "" : "\n\n" + text) + (example.empty() ? "" : "\n\nExample:\n" + example);
}

// a title of help all, a smaller one under it
static std::string title(const std::string & text) {
    return "# " + text;
}

static std::string subtitle(const std::string & text) {
    return "## " + text;
}

static std::string module_help(const engine_module & m, const std::string & key) {
    std::vector<row_t> rows;
    for (const engine_key & k : m.keys) {
        if (key.empty() || k.name == key) {
            row_t row = key_row(m, k);
            row.first = (key.empty() ? "" : m.name + " ") + row.first;
            rows.push_back(row);
        }
    }
    // a module that is one key says it once
    const std::string head = flat(m) ? "" : m.name + ": " + m.help + "\n\n";
    return key.empty() ? head + listed(rows) + more(m.more, m.example) : listed(rows);
}

static row_t command_row(const command & c) {
    const std::string path = join(c.path, " ");
    return { path + (c.usage.empty() ? "" : " " + c.usage), c.help };
}

// a command, the longer ones that open on its words, and what they add
static std::string command_help(const words_t & path, const std::vector<const command *> & pool) {
    std::vector<row_t> rows;
    std::string        told;
    for (const command * c : pool) {
        rows.push_back(command_row(*c));
        told = c->path == path ? more(c->more, c->example) : told;
    }
    return listed(rows) + told;
}

// the commands of one word, those of more under the word they share
static std::vector<row_t> commands_rows() {
    std::vector<row_t> rows;
    for (const command * c : walk({}).pool) {
        if (c->path.size() == 1) {
            rows.push_back(command_row(*c));
        }
    }
    return rows;
}

static std::vector<row_t> modules_rows() {
    std::vector<row_t> rows;
    for (const std::string & name : module_names()) {
        rows.push_back({ name, find_module(name)->help });
    }
    return rows;
}

static std::string everything() {
    const std::vector<const command *> commands = walk({}).pool;
    std::vector<row_t>                 rows;
    words_t                            told;
    for (const command * c : commands) {
        rows.push_back(command_row(*c));
        const std::string rest = more(c->more, c->example);
        if (!rest.empty()) {
            told.push_back(subtitle(join(c->path, " ")) + rest);
        }
    }
    words_t out = { INTRO, title("Commands"), listed(rows) };
    out.insert(out.end(), told.begin(), told.end());
    out.push_back(subtitle(FILTER) + "\n\n" + FILTERS);
    out.push_back(title("Settings"));
    for (const std::string & name : module_names()) {
        const engine_module & m = *find_module(name);
        out.push_back(subtitle(flat(m) ? m.name + "\n\n" : "") + module_help(m, ""));
    }
    return join(out, "\n\n");
}

words_t help_words() {
    std::set<std::string> names = { ALL, FILTER };
    for (const command * c : walk({}).pool) {
        names.insert(c->path[0]);
    }
    for (const std::string & name : module_names()) {
        names.insert(name);
    }
    return words_t(names.begin(), names.end());
}

std::string help_of(const words_t & words) {
    if (words.empty()) {
        return std::string(INTRO) + "\n\n# Commands\n\n" + listed(commands_rows()) + "\n\n# Settings\n\n" +
               listed(modules_rows()) + "\n\n" + MORE;
    }
    const std::string first = choose(words[0], help_words(), "help");
    if (first == ALL && words.size() == 1) {
        return everything();
    }
    if (first == FILTER) {
        return FILTERS;
    }
    if (const engine_module * m = find_module(first)) {
        if (words.size() == 1 || flat(*m)) {
            return module_help(*m, "");
        }
        // an item after a collection names no key: the module tells all
        const std::string key = schema_key_after(first, words[1], true);
        return module_help(*m, key);
    }
    words_t path   = words;
    path[0]        = first;
    const walk_t w = walk(path);
    if (!w.ambiguous.empty()) {
        fail("ambiguous word \"" + w.ambiguous + "\": " + join(w.names, " "));
    }
    // the words after a command that takes a key are those of a key
    if (w.found && w.found->module && w.consumed == w.depth && w.depth < path.size()) {
        return help_of({ words_t(path.begin() + (long) w.depth, path.end()) });
    }
    if (w.pool.empty()) {
        fail("no help of " + join(words, " "));
    }
    const std::string told = command_help(w.found ? w.found->path : words_t{}, w.pool);
    return w.found && w.found->module ? told + "\n\n# Settings\n\n" + listed(modules_rows()) : told;
}

bool help_filter(const std::string & spec) {
    // a ? alone is no pattern
    const std::string asked = trim(spec);
    return asked == "?" || trim(asked.substr(std::min(asked.size(), asked.find_first_of(" \t")))) == "?";
}

std::optional<words_t> help_asked(const std::string & head) {
    const std::string line = trim(head);
    if (line != "?" && (line.size() < 2 || line.substr(line.size() - 2) != " ?")) {
        return std::nullopt;
    }
    words_t words = tokenize(line);
    words.pop_back();
    const walk_t w = walk(words);
    // a value a line already opened holds the ? as text
    if (w.found && w.found->path == words_t{ SET } && w.depth < words.size()) {
        try {
            if (!schema_read(words_t(words.begin() + (long) w.depth, words.end())).rest.empty()) {
                return std::nullopt;
            }
        } catch (const incomplete &) {
            return words;
        }
    }
    return words;
}

words_t help_missing() {
    words_t out;
    for (const command * c : walk({}).pool) {
        if (c->help.empty() || (c->more.empty() && c->example.empty())) {
            out.push_back(join(c->path, " "));
        }
    }
    for (const engine_module & m : schema_modules()) {
        if (m.help.empty() || (m.more.empty() && m.example.empty())) {
            out.push_back(m.name);
        }
        for (const engine_key & k : m.keys) {
            if (k.help.empty() && !k.check) {
                out.push_back(key_of(m.name, k.name));
            }
        }
    }
    return out;
}
