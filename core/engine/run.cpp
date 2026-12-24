// run.cpp: the batch: every line compiled, then run on a draft, then applied

#include "engine/run.h"

#include "engine/archive.h"
#include "engine/complete.h"
#include "engine/filter.h"
#include "engine/folder.h"
#include "engine/help.h"
#include "engine/parse.h"
#include "engine/registry.h"
#include "engine/schema.h"
#include "lib/library.h"
#include "lib/log.h"

#include <algorithm>
#include <mutex>
#include <set>
#include <stdexcept>

const char * engine_platform() {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

std::string engine_component(const std::string & name, const std::string & version) {
    return "server " + (name.empty() ? "" : name + " ") + version + " on " + engine_platform();
}

// the running configuration over the factory configuration, the version, and
// the lock that lets one batch run at a time
static layer       g_running;
static std::string g_version;
static std::mutex  g_mutex;

const std::string & engine_version() {
    return g_version;
}

struct step {
    step_t                  run;
    std::optional<filter_t> filter;
};

// a line as the schema alone reads it: the command and its arguments checked,
// one that runs alone refused among others, its filter compiled; a lone line
// that stops short lists what may follow it in the configuration given, one that
// ends on ? its help
static step compile(const std::string & text, bool alone, const layer & target) {
    const auto [head, spec] = split_filter(text);
    std::optional<filter_t> filter;
    if (spec && help_filter(*spec)) {
        const std::string told = help_of({ "filter" });
        return { [told](context &) { return told; }, filter };
    }
    if (spec) {
        filter = compile_filter(*spec);
    }
    if (const auto asked = help_asked(head)) {
        const std::string told = help_of(*asked);
        return { [told](context &) { return told; }, filter };
    }
    const words_t words = tokenize(head);
    try {
        const auto [cmd, args] = resolve(words);
        if (cmd->alone && !alone) {
            fail(join(cmd->path, " ") + " runs alone: send it as the only line");
        }
        return { cmd->compile(args), filter };
    } catch (const incomplete &) {
        const std::string next = join(complete(words, "", reader(target), {}, {}, ""), " ");
        if (!alone) {
            fail("\"" + head + "\" misses words, it may go on with: " + next);
        }
        return { [next](context &) { return comment(next); }, filter };
    }
}

// the key an item names where it sends its secrets by
static const char * const URL_KEY = "url";

// the url of the item of a stored key, in the draft, when its module has one
static std::string url_of(const layer & draft, const std::string & s) {
    const auto        parts  = unstore(s);
    const std::string module = module_of(parts.first);
    if (parts.second.empty() || !find_key(module + " " + URL_KEY)) {
        return "";
    }
    return reader(draft).get(module + " " + URL_KEY, parts.second).value_or("");
}

// the urls a layer gives the items of its modules, by stored key
static std::set<std::pair<std::string, std::string>> urls(const layer & l) {
    std::set<std::pair<std::string, std::string>> out;
    for (const auto & kv : l) {
        const auto        parts  = unstore(kv.first);
        const std::string module = module_of(parts.first);
        if (!parts.second.empty() && parts.first == module + " " + URL_KEY && kv.second) {
            out.insert({ kv.first, *kv.second });
        }
    }
    return out;
}

// the urls an MCP client gives that the user is to let: those of the draft
// that neither the running configuration before the batch nor the
// startup-config holds, the user not yet letting them in this call
static std::vector<engine_ask> unlet(const layer & before, const layer & draft, const engine_typed & typed) {
    auto       known   = urls(before);
    const auto startup = urls(startup_layer());
    known.insert(startup.begin(), startup.end());
    std::vector<engine_ask> out;
    for (const auto & u : urls(draft)) {
        const auto let = typed.find(u.first);
        if (known.count(u) || (let != typed.end() && let->second == ENGINE_YES)) {
            continue;
        }
        const auto        parts  = unstore(u.first);
        const std::string module = module_of(parts.first);
        engine_ask        ask{ u.first, u.second, ENGINE_ASK_CHANGE, {}, "" };
        for (const engine_key & k : find_module(module)->keys) {
            const std::string s    = stored(module + " " + k.name, parts.second);
            const auto        held = draft.find(s);
            if (k.kind == ENGINE_SECRET && held != draft.end() && held->second) {
                ask.along.push_back(s);
            }
        }
        out.push_back(ask);
    }
    return out;
}

// whether a change opens a guarded register: an enum moved toward its more
// open values, another key given a value
static bool opens(const engine_key &                 def,
                  const std::optional<std::string> & from,
                  const std::optional<std::string> & to) {
    if (def.kind != ENGINE_ENUM) {
        return to && to != from;
    }
    const auto at = [&](const std::optional<std::string> & v) {
        return std::find(def.values.begin(), def.values.end(), v.value_or("")) - def.values.begin();
    };
    return at(to) > at(from);
}

// the first key of the administrator a batch of an MCP client changes, read
// through the layers before and after it, whatever line changed it, none when
// it changes none
static std::optional<std::string> administered(const layer & before, const layer & draft) {
    const reader from(before), to(draft);
    for (const std::string & s : changed(before, draft)) {
        const auto [key, item] = unstore(s);
        const engine_key * def = find_key(key);
        if (def && def->admin && from.reveal(key, item) != to.reveal(key, item)) {
            return s;
        }
    }
    return std::nullopt;
}

// the guarded registers an MCP client opens, read through the layers before
// and after the batch, whatever line moved them: a yes of the user each, the
// user not yet letting it in this call
static std::vector<engine_ask> unguarded(const layer & before, const layer & draft, const engine_typed & typed) {
    std::vector<engine_ask> out;
    const reader            from(before), to(draft);
    for (const std::string & s : changed(before, draft)) {
        const auto [key, item] = unstore(s);
        const engine_key * def = find_key(key);
        const auto         let = typed.find(s);
        if (!def || !def->guard || (let != typed.end() && let->second == ENGINE_YES)) {
            continue;
        }
        const auto value = to.reveal(key, item);
        if (opens(*def, from.reveal(key, item), value)) {
            out.push_back({ s, "", ENGINE_ASK_CHANGE, {}, show_line(s, *value) });
        }
    }
    return out;
}

static std::vector<engine_ask> asked(const layer & draft, const words_t & keys) {
    std::vector<engine_ask> out;
    for (const std::string & s : keys) {
        out.push_back({ s, url_of(draft, s), ENGINE_ASK_SECRET, {}, "" });
    }
    return out;
}

bool engine_confirmed(context &           ctx,
                      const std::string & key,
                      const std::string & question,
                      bool                whoever,
                      const char *        did) {
    const auto yes = ctx.typed.find(key);
    if ((ctx.role != ENGINE_MCP && !whoever) || (yes != ctx.typed.end() && yes->second == ENGINE_YES)) {
        return true;
    }
    ctx.questions.push_back({ key,
                              "",
                              ENGINE_ASK_COMMAND,
                              {},
                              question,
                              "nobody is here to confirm the " + key.substr(0, key.find(' ')),
                              std::string("the user ") + did + " nothing",
                              {} });
    return false;
}

const std::vector<engine_group> * engine_sourced(context &           ctx,
                                                 const std::string & module,
                                                 const std::string & server) {
    const engine_module * m = find_module(module);
    if (!ctx.wants || !m || !m->items) {
        return nullptr;
    }
    const engine_asked asked = { module, server, engine_asks_draft(ctx.role) ? ctx.draft : *ctx.before };
    const auto         it    = ctx.answers->groups.find(asked);
    if (it != ctx.answers->groups.end()) {
        return &it->second;
    }
    ctx.wants->sources.insert(asked);
    return nullptr;
}

std::string engine_hosted(context & ctx, const words_t & words) {
    if (!ctx.wants) {
        fail(join(words, " ") + " is no line of a configuration");
    }
    const auto it = ctx.answers->hosted.find(words);
    if (it == ctx.answers->hosted.end()) {
        ctx.wants->commands.push_back(words);
        return "";
    }
    const engine_said & said = it->second;
    if (!said.ok) {
        fail(said.text);
    }
    return said.text;
}

bool engine_copy(context & ctx, const std::string & from, const std::string & to, const layer & values) {
    bool replaced = false;
    for (const archive_save & s : archive_saves()) {
        replaced = replaced || s.name == to;
    }
    const std::string question = "copy " + from + " to " + to + (replaced ? ", replacing it" : "");
    if (!engine_confirmed(ctx, "copy " + from + " " + to, question, false, "copied")) {
        return false;
    }
    ctx.copies.push_back({ from, to, values });
    return true;
}

words_t engine_configs() {
    words_t out = { RUNNING_CONFIG, STARTUP_CONFIG };
    for (const archive_save & s : archive_saves()) {
        if (s.name != STARTUP_CONFIG) {
            out.push_back(s.name);
        }
    }
    return out;
}

layer engine_config(const context & ctx, const std::string & name) {
    if (name == RUNNING_CONFIG) {
        return ctx.draft;
    }
    return name == STARTUP_CONFIG ? startup_layer() : saved_layer(name);
}

// what a batch says whose sender left while its sources answered
static const char * const SENDER_LEFT = "stopped";

// what a batch that fails says last
static const char * const NOTHING_APPLIED = "nothing applied";

static engine_result failed(std::optional<size_t> line, bool alone, const std::string & message) {
    const std::string where = !line || alone ? "" : "line " + std::to_string(*line + 1) + ": ";
    std::string       text  = ERROR_PREFIX + where;
    for (char c : message) {
        text += c;
        if (c == '\n') {
            text += ERROR_PREFIX;
        }
    }
    engine_result r{ false, text, {} };
    r.line = !line || alone ? 0 : *line + 1;
    r.why  = split(message, '\n');
    if (!alone) {
        r.text += std::string("\n") + ERROR_PREFIX + NOTHING_APPLIED;
        r.why.push_back(NOTHING_APPLIED);
    }
    return r;
}

layer & engine_layer(context & ctx, const std::string & module) {
    if (!find_module(module)->here) {
        return ctx.draft;
    }
    if (ctx.conversation.empty()) {
        fail("no conversation here");
    }
    return ctx.here;
}

// every line compiles before the first one runs, then runs on a copy of the
// target, which it replaces only when all of them succeed and the rules of
// every module hold; the batch answers with what it changed, and on the
// running configuration the modules whose keys changed apply. A secret left to
// ask for, a url of an MCP client the user has not let, a guarded register it
// opens, or a yes a command of an MCP client waits for, stops it once every
// line ran, before the rules: what the user answers decides them. A batch of
// an MCP client moves no secret and changes no key of the administrator, in
// the configuration that runs nor in the one the next start runs. A copy
// writes its configuration, the startup-config or a save, an erase removes
// one, and the conversations erased go, once the rules hold and before it
// replaces the target; so does what the conversation it runs in keeps change
static engine_result batch(layer &                target,
                           const std::string &    text,
                           engine_role            role,
                           bool                   running,
                           const engine_typed &   typed,
                           const std::string &    conversation,
                           const engine_answers * answers,
                           engine_wants *         wants,
                           double                 now = 0) {
    words_t lines = split_lines(text);
    if (lines.empty()) {
        lines.push_back("");
    }
    const bool        alone = lines.size() == 1;
    std::vector<step> steps;
    for (size_t i = 0; i < lines.size(); i++) {
        try {
            steps.push_back(compile(lines[i], alone, target));
        } catch (const std::runtime_error & e) {
            return failed(i, alone, e.what());
        }
    }
    layer   draft = target;
    words_t asks;
    context ctx{ draft, role, typed, asks };
    ctx.answers       = answers;
    ctx.before        = &target;
    ctx.wants         = wants;
    ctx.conversation  = conversation;
    ctx.here          = library_kept(conversation);
    ctx.now           = now;
    const layer stood = ctx.here;
    words_t     out;
    // a step that read what the host has not answered yet says nothing that
    // holds: the batch stops there, whatever it printed or refused
    const auto  waits = [&] {
        return wants && !wants->empty();
    };
    for (size_t i = 0; i < steps.size(); i++) {
        try {
            std::string printed = steps[i].run(ctx);
            if (steps[i].filter) {
                const words_t kept = (*steps[i].filter)(printed.empty() ? words_t{} : split(printed, '\n'));
                printed            = kept.empty() ? comment("no line matches") : join(kept, "\n");
            }
            if (!printed.empty()) {
                out.push_back(printed);
            }
        } catch (const std::runtime_error & e) {
            return waits() ? engine_result{ true, "", {} } : failed(i, alone, e.what());
        }
    }
    if (waits()) {
        return { true, "", {} };
    }
    if (role == ENGINE_MCP) {
        // the configuration that runs, then the one the next start runs: a
        // copy writes its own, an erase brings the factory configuration
        auto held = administered(target, draft);
        for (const engine_copied & c : ctx.copies) {
            if (!held && c.to == STARTUP_CONFIG) {
                held = administered(startup_layer(), c.values);
            }
        }
        for (const std::string & name : ctx.erases) {
            if (!held && name == STARTUP_CONFIG) {
                held = administered(startup_layer(), layer());
            }
        }
        if (held) {
            return failed(std::nullopt, alone, *held + " is the administrator's -> the startup-config or the console");
        }
    }
    std::vector<engine_ask> wanted = role == ENGINE_MCP ? unlet(target, draft, typed) : std::vector<engine_ask>{};
    if (role == ENGINE_MCP) {
        const auto opened = unguarded(target, draft, typed);
        wanted.insert(wanted.end(), opened.begin(), opened.end());
    }
    const auto typing = asked(draft, asks);
    wanted.insert(wanted.end(), typing.begin(), typing.end());
    wanted.insert(wanted.end(), ctx.questions.begin(), ctx.questions.end());
    // the card of a change: what goes, what comes, what goes with it
    for (engine_ask & a : wanted) {
        if (a.kind != ENGINE_ASK_CHANGE) {
            continue;
        }
        const auto before = target.find(a.key);
        if (before != target.end() && before->second) {
            a.shows.push_back(GONE_PREFIX + set_line(a.key, *before->second));
        }
        a.shows.push_back(COME_PREFIX + (a.question.empty() ? set_line(a.key, a.to) : a.question));
        for (const std::string & s : a.along) {
            a.shows.push_back(comment(s + " goes with it"));
        }
    }
    if (!wanted.empty()) {
        return { true, "", wanted };
    }
    // what the batch gives the conversation, read over the draft by the rules
    layer given = draft;
    for (const std::string & s : changed(stood, ctx.here)) {
        const auto it = ctx.here.find(s);
        if (it != ctx.here.end()) {
            given[s] = it->second;
        }
    }
    words_t broken;
    for (const engine_module & m : schema_modules()) {
        const std::string reason = m.validate ? m.validate(reader(given)) : "";
        if (!reason.empty()) {
            broken.push_back(m.name + ": " + reason);
        }
    }
    if (!broken.empty()) {
        return failed(std::nullopt, alone, join(broken, "\n"));
    }
    // a module its host verifies, once the batch changes its keys, waits for
    // what the host found of this very draft
    const std::set<std::string> moved = changed(target, draft);
    for (const engine_module & m : schema_modules()) {
        if (!wants || !m.verified ||
            std::none_of(moved.begin(), moved.end(), [&](const std::string & k) { return owns(m.name, k); })) {
            continue;
        }
        const auto found = answers->verified.find(m.name);
        if (found == answers->verified.end() || !(found->second.first == draft)) {
            wants->verifies[m.name] = draft;
        } else if (!found->second.second.empty()) {
            return failed(std::nullopt, alone, m.name + ": " + found->second.second);
        }
    }
    if (waits()) {
        return { true, "", {} };
    }
    bool saved = false;
    try {
        for (const engine_copied & c : ctx.copies) {
            archive_write(c.to, c.values);
            saved = saved || c.from == RUNNING_CONFIG;
            out.push_back(comment("copied " + c.from + " to " + c.to));
        }
        for (const std::string & name : ctx.erases) {
            archive_erase(name);
            out.push_back(comment("erased " + name));
        }
        if (!ctx.thread.empty()) {
            const std::string why = library_change(ctx.conversation, [&](::conversation & c) {
                conversation_keep(c, ctx.thread);
                return std::string();
            });
            if (!why.empty()) {
                return failed(std::nullopt, alone, why);
            }
        }
        if (ctx.here != stood) {
            const std::string why = library_change(
                ctx.conversation,
                [&](::conversation & c) {
                    library_keeps(c, ctx.here);
                    return std::string();
                },
                LIBRARY_UPDATE);
            if (!why.empty()) {
                return failed(std::nullopt, alone, why);
            }
            const words_t taken = diff(stood, ctx.here);
            out.insert(out.end(), taken.begin(), taken.end());
        }
    } catch (const std::runtime_error & e) {
        return failed(std::nullopt, alone, e.what());
    }
    const words_t change  = diff(target, draft);
    const auto    touched = [&](const engine_module & m) {
        return running &&
               std::any_of(moved.begin(), moved.end(), [&](const std::string & k) { return owns(m.name, k); });
    };
    // a module whose keys changed readies the host last, nothing applied
    // when it cannot; a batch that saves or erases runs alone and changes no
    // key a module readies, so nothing it wrote waits on this
    for (const engine_module & m : schema_modules()) {
        const std::string why = touched(m) && m.prepare ? m.prepare(reader(draft)) : "";
        if (!why.empty()) {
            return failed(std::nullopt, alone, m.name + ": " + why);
        }
    }
    target = draft;
    for (const engine_module & m : schema_modules()) {
        if (touched(m) && m.apply) {
            log_debug("Engine", "Applying %s", m.name.c_str());
            m.apply(reader(target));
        }
    }
    if (running && !moved.empty()) {
        log_info("Engine", "Configured by %s", role == ENGINE_ADMIN ? "the administrator" : "an MCP client");
    }
    out.insert(out.end(), change.begin(), change.end());
    // a key that moves under one the conversation keeps changes nothing here
    for (const auto & kv : ctx.here) {
        if (kv.second && moved.count(find_key(unstore(kv.first).first)->over)) {
            out.push_back(
                comment("this conversation keeps " + kv.first + " " + quote(*kv.second) + " -> " + no_line(kv.first)));
        }
    }
    engine_result r{ true, join(out, "\n"), {}, ctx.compact, saved, ctx.forget };
    r.sends     = ctx.sends;
    r.unchanged = out.empty() && !ctx.compact && ctx.sends.empty();
    if (r.unchanged) {
        r.text = comment("no change");
    }
    return r;
}

// the block a line that compiles belongs to, as IOS groups the lines of an
// interface: the item a set line names, else the key it names, else the line
// alone
static std::string block_of(const std::string & line) {
    const auto [cmd, args] = resolve(tokenize(split_filter(line).first));
    if (cmd->path != words_t{ SET }) {
        return line;
    }
    const key_words kw = schema_read(args);
    return kw.item.empty() ? kw.key : kw.module + " " + kw.item;
}

// why a batch refused, its lines joined, what it did not apply left out
static std::string refusal(const std::string & text) {
    const std::string prefix = ERROR_PREFIX;
    words_t           out;
    for (const std::string & l : split(text, '\n')) {
        const std::string s = starts_with(l, prefix) ? l.substr(prefix.size()) : l;
        if (s != NOTHING_APPLIED) {
            out.push_back(s);
        }
    }
    return join(out, "; ");
}

// a line that stays out and sets a guarded register of several values, the
// use of a tool, leaves it no more open than whoever wrote the line asked:
// the layer below may open it, so the register takes its most closed value
// until the line is fixed: the line that closes it, which stands for the one
// that stays out, where it stood among the lines of its item; none for any
// other line. A line whose quotes do not close is read without them, as all
// that matters of it is the register it names
static std::string closed(const std::string & line) {
    try {
        words_t words;
        try {
            words = tokenize(line);
        } catch (const std::runtime_error &) {
            std::string bare = line;
            bare.erase(std::remove(bare.begin(), bare.end(), '"'), bare.end());
            words = tokenize(bare);
        }
        if (words.size() < 2 || lower(words[0]) != SET) {
            return "";
        }
        const key_words kw = schema_read(words_t(words.begin() + 1, words.end()));
        if (!kw.def->guard || kw.def->kind != ENGINE_ENUM) {
            return "";
        }
        return "set " + kw.key + (kw.item.empty() ? "" : " " + kw.item) + " " + kw.def->values.front();
    } catch (const std::exception &) {
        return "";
    } catch (const incomplete &) {
        return "";
    }
}

// a configuration enters a layer as IOS runs one at boot: a line the parser
// refuses stays out, named by its number, never by its text, which may hold a
// secret, the line that closes the guarded register it sets standing for it;
// then the rest goes block by block, a block its batch refuses staying out,
// tried again once others entered, as one item may name another; returns each
// line and block that stays out and why
static words_t enter(layer & target, const std::string & text) {
    words_t                                      out;
    std::vector<std::pair<std::string, words_t>> blocks;
    const words_t                                raw = split(text, '\n');
    for (size_t i = 0; i < raw.size(); i++) {
        std::string line = trim(raw[i]);
        if (line.empty() || starts_with(line, COMMENT_PREFIX)) {
            continue;
        }
        try {
            compile(line, false, target);
        } catch (const std::runtime_error & e) {
            const std::string instead = closed(line);
            out.push_back("line " + std::to_string(i + 1) + ": " + e.what() +
                          (instead.empty() ? "" : "; \"" + instead + "\" stands for it until the line is fixed"));
            if (instead.empty()) {
                continue;
            }
            // closed at once too, should the block of its item stay out
            line = instead;
            compile(line, false, target);
        }
        const std::string b  = block_of(line);
        const auto        it = std::find_if(blocks.begin(), blocks.end(), [&](const auto & x) { return x.first == b; });
        if (it == blocks.end()) {
            blocks.push_back({ b, { line } });
        } else {
            it->second.push_back(line);
        }
    }
    std::map<std::string, std::string> why;
    for (bool moved = true; moved;) {
        moved = false;
        for (auto it = blocks.begin(); it != blocks.end();) {
            const engine_result r =
                batch(target, join(it->second, "\n"), ENGINE_ADMIN, false, {}, "", nullptr, nullptr);
            if (r.ok && r.asks.empty()) {
                it    = blocks.erase(it);
                moved = true;
            } else {
                // a line that asks, a secret without its value, enters nothing
                why[it->first] = r.asks.empty() ? refusal(r.text) : r.asks[0].key + " misses its value";
                ++it;
            }
        }
    }
    for (const auto & b : blocks) {
        out.push_back(b.first + ": " + why[b.first]);
    }
    return out;
}

layer saved_layer(const std::string & name) {
    bool              found = false;
    const std::string text  = archive_read(name, found);
    if (!found) {
        fail("unknown save \"" + name + "\"");
    }
    layer save;
    enter(save, text);
    return save;
}

layer startup_layer(words_t * skipped) {
    bool              found = false;
    const std::string text  = archive_read(STARTUP_CONFIG, found);
    layer             startup;
    const words_t     out = found ? enter(startup, text) : words_t{};
    if (skipped) {
        *skipped = out;
    }
    return startup;
}

std::string engine_factory(const std::string & text) {
    std::lock_guard<std::mutex> lock(g_mutex);
    layer                       factory;
    words_t                     problems;
    for (const std::string & line : split_lines(text)) {
        try {
            const words_t words = tokenize(line);
            if (words.empty() || lower(words[0]) != SET) {
                fail("the factory configuration holds set lines only");
            }
            const key_words kw = schema_read(words_t(words.begin() + 1, words.end()));
            if (kw.rest.empty()) {
                fail(kw.key + " misses its value");
            }
            factory[stored(kw.key, kw.item)] = schema_parse(kw.key, join(kw.rest, " "));
        } catch (const std::runtime_error & e) {
            problems.push_back(line + ": " + e.what());
        } catch (const incomplete &) {
            problems.push_back(line + ": misses words");
        }
    }
    for (const engine_module & m : schema_modules()) {
        for (const engine_key & k : m.keys) {
            try {
                if (k.reset) {
                    schema_parse(key_of(m.name, k.name), *k.reset);
                }
            } catch (const std::runtime_error & e) {
                problems.push_back(std::string("reset value of ") + e.what());
            }
        }
    }
    if (!problems.empty()) {
        return join(problems, "\n");
    }
    layers_below() = { factory };
    const layer none;
    for (const engine_module & m : schema_modules()) {
        const std::string reason = m.validate ? m.validate(reader(none)) : "";
        if (!reason.empty()) {
            problems.push_back(m.name + ": " + reason);
        }
    }
    if (!problems.empty()) {
        layers_below().clear();
    }
    return join(problems, "\n");
}

std::vector<std::string> engine_site(const std::string & text) {
    std::lock_guard<std::mutex> lock(g_mutex);
    // the layer of the site is there before its lines enter it, so a url of
    // the site itself may be relative to it
    layers_below().insert(layers_below().begin(), layer());
    layer         site;
    const words_t skipped  = enter(site, text);
    layers_below().front() = site;
    return skipped;
}

words_t engine_start(const std::string & folder, const std::string & version) {
    std::lock_guard<std::mutex> lock(g_mutex);
    folder_open(folder);
    g_version = version;
    words_t skipped;
    g_running = startup_layer(&skipped);
    for (const engine_module & m : schema_modules()) {
        if (m.apply) {
            m.apply(reader(g_running));
        }
    }
    return skipped;
}

engine_result engine_attempt(const std::string &           text,
                             engine_role                   role,
                             const engine_typed &          typed,
                             const std::string &           conversation,
                             const std::function<bool()> & alive,
                             engine_answers &              answers,
                             engine_wants &                wants,
                             double                        now) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (alive && !alive()) {
        return failed(std::nullopt, false, SENDER_LEFT);
    }
    return batch(g_running, text, role, true, typed, conversation, &answers, &wants, now);
}

layer engine_running() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_running;
}

std::string engine_redact(const std::string & text) {
    std::lock_guard<std::mutex> lock(g_mutex);
    words_t                     out;
    for (const std::string & l : split(text, '\n')) {
        words_t words;
        try {
            words = tokenize(split_filter(l).first);
        } catch (const std::runtime_error &) {
            out.push_back(l.substr(0, l.find_first_of("\"'")) + REMOVED);
            continue;
        }
        try {
            const auto [cmd, args] = resolve(words);
            const key_words kw     = cmd->path == words_t{ SET } ? schema_read(args) : key_words{};
            const bool      secret = kw.def && kw.def->kind == ENGINE_SECRET && !kw.rest.empty();
            out.push_back(secret ? std::string(SET) + " " + stored(kw.key, kw.item) + " " + REMOVED : l);
        } catch (...) {
            // a line that reads as no command writes no secret a key takes
            out.push_back(l);
        }
    }
    return join(out, "\n");
}

std::optional<std::string> engine_get(const std::string & key, const std::string & item) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return reader(g_running).get(key, item);
}

void engine_with(const std::function<void(const engine_reader &)> & read) {
    std::lock_guard<std::mutex> lock(g_mutex);
    read(reader(g_running));
}

std::vector<std::string> engine_complete(const std::string &  text,
                                         const engine_known & hosted,
                                         const std::string &  conversation) {
    std::lock_guard<std::mutex> lock(g_mutex);
    try {
        const std::string partial = partial_word(text);
        const auto [line, spec]   = split_filter(text.substr(0, text.size() - partial.size()));
        if (spec) {
            words_t names;
            if (trim(*spec).empty()) {
                for (const std::string & n : filter_names()) {
                    if (starts_with(n, lower(partial))) {
                        names.push_back(n);
                    }
                }
            }
            return names;
        }
        layer       seen = g_running;
        const layer here = library_kept(conversation);
        seen.insert(here.begin(), here.end());
        engine_known known;
        for (const engine_module & m : schema_modules()) {
            for (const engine_group & g : m.known ? m.known(reader(seen)) : std::vector<engine_group>{}) {
                known[m.name].insert(known[m.name].end(), g.names.begin(), g.names.end());
            }
        }
        return complete(tokenize(line), partial, reader(seen), known, hosted, conversation);
    } catch (...) {
        // a line still being typed may not read yet: nothing follows it
        return {};
    }
}
