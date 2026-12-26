// cli.cpp: the laws of the CLI, run as the build ends on the core alone, the
// test its whole host: the configurations kept in memory, the sources
// answered by hand, a module and a key declared as a page declares its own.
// Lines resolve and complete as IOS reads them, a batch applies whole or not
// at all, a value resolves through its layers, a configuration shows as it
// pastes back, and what a model opens waits for the user

#include "engine/complete.h"
#include "engine/engine.h"
#include "engine/folder.h"
#include "engine/help.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "engine/text.h"
#include "lib/conversation.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/log.h"
#include "lib/models.h"
#include "lib/prompts-page.h"
#include "tests/laws.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// the folder of the configurations, each with the moment it was written
static std::map<std::string, folder_entry> g_dates;
static std::map<std::string, std::string>  g_kept;
static double                              g_now = 0;

void folder_open(const std::string &) {}

std::string folder_read(const std::string & name, bool & found) {
    found = g_kept.count(name) > 0;
    return found ? g_kept[name] : "";
}

void folder_write(const std::string & name, const std::string & text) {
    g_kept[name]  = text;
    g_dates[name] = { name, g_now };
}

void folder_erase(const std::string & name) {
    g_kept.erase(name);
    g_dates.erase(name);
}

std::vector<folder_entry> folder_list() {
    std::vector<folder_entry> out;
    for (const auto & kv : g_dates) {
        out.push_back(kv.second);
    }
    return out;
}

bool log_enabled(log_level) {
    return false;
}

void log_output(log_level, const char *, const std::string &) {}

void library_changed() {}

std::string prompts_page_json() {
    return "{}";
}

// the models each url serves, and the urls asked: a url missing here does
// not answer, one with no model answers an empty list
static std::map<std::string, words_t> g_models;
static words_t                        g_asked;

// each endpoint asked as a host asks it, the test answering in place of the
// network
static std::vector<engine_group> models_items(const engine_reader & config, const std::string & server) {
    std::vector<engine_group> out;
    for (const endpoint & e : models_endpoints(config)) {
        if (!server.empty() && e.server.name != server) {
            continue;
        }
        g_asked.push_back(e.server.url);
        models_asked asked = models_ask(e);
        const auto   it    = g_models.find(e.server.url);
        std::string  body  = "{\"data\":[";
        for (const std::string & id : it == g_models.end() ? words_t{} : it->second) {
            body += std::string(body.back() == '[' ? "" : ",") + "{\"id\":" + json_quote(id) + "}";
        }
        body += "]}";
        if (it != g_models.end()) {
            models_head(asked, HTTP_OK, "",
                        {
                            { TYPE_HEADER, JSON_TYPE }
            });
            models_piece(asked, body.data(), body.size());
        }
        try {
            words_t ids;
            for (const auto & listed : models_end(asked, "down")) {
                ids.push_back(listed.first);
            }
            out.push_back(models_group(e.server.name, ids, ""));
        } catch (const std::exception & x) {
            out.push_back(models_group(e.server.name, {}, x.what()));
        }
    }
    return out;
}

static std::vector<engine_group> tools_items(const engine_reader &, const std::string &) {
    return {};
}

static std::vector<engine_group> own_tools(const engine_reader &) {
    return {
        { "KiSS", { "config" }, "" }
    };
}

ENGINE_SOURCE("models", models_items, models_known);
ENGINE_SOURCE("tools", tools_items, own_tools);

// a batch as a host runs it: the sources it waits for answered, then run again
engine_result engine_run(const std::string &           text,
                         engine_role                   role,
                         const engine_typed &          typed,
                         const std::string &           conversation,
                         const std::function<bool()> & alive) {
    engine_answers answers;
    for (;;) {
        engine_wants        wants;
        const engine_result r = engine_attempt(text, role, typed, conversation, alive, answers, wants);
        if (wants.empty()) {
            library_remove(r.forgot);
            return r;
        }
        for (const engine_asked & asked : wants.sources) {
            answers.groups[asked] = find_module(asked.module)->items(reader(asked.at), asked.server);
        }
    }
}

// what a page declares: a module of its own, and the proxy of an endpoint
static void declared() {
    engine_key fold("tool-calls", ENGINE_ENUM);
    fold.values = { "closed", "open", "inference" };
    fold.reset  = "inference";
    engine_module display;
    display.name = "display";
    fold.help    = "how a call folds";
    display.help = "how the thread shows a turn";
    display.more = "a page alone has it";
    // where a page would open, which its host readies and may refuse
    engine_key window("window", ENGINE_STRING);
    window.help     = "where it opens";
    display.keys    = { fold, window };
    display.prepare = [](const engine_reader & config) {
        return config.get("display window") == std::optional<std::string>("taken") ? "the window is taken" : "";
    };
    engine_declare(display);
    engine_key proxy("proxy", ENGINE_STRING);
    proxy.named = true;
    proxy.guard = true;
    proxy.help  = "the server it goes through";
    engine_module endpoints;
    endpoints.name = "endpoints";
    endpoints.keys = { proxy };
    engine_declare(endpoints);
}

// the engine started over what the folder holds, below the configuration of a
// site; what stays out of the site, then of the startup-config
static words_t started(const std::string & site = "") {
    engine_factory("set tools use config always");
    words_t       out  = site.empty() ? words_t{} : engine_site(site);
    const words_t boot = engine_start("", "test");
    out.insert(out.end(), boot.begin(), boot.end());
    return out;
}

// a host that starts anew: nothing kept, no model served, no conversation
static void fresh(const std::string & site = "") {
    g_kept.clear();
    g_dates.clear();
    g_models.clear();
    g_asked.clear();
    words_t gone;
    library_each([&](const conversation & c) { gone.push_back(c.id); });
    library_remove(gone);
    started(site);
}

static std::string user(const std::string & lines, const std::string & conversation = "") {
    return engine_run(lines, ENGINE_ADMIN, {}, conversation).text;
}

// what the user says yes to, by its key
static std::string yes(const std::string & lines, const std::string & key) {
    return engine_run(lines, ENGINE_ADMIN,
                      {
                          { key, ENGINE_YES }
    })
        .text;
}

// the changes a batch of a model has its user let, as their card shows them
static std::string opened(const std::string & lines, const engine_typed & typed = {}) {
    words_t out;
    for (const engine_ask & a : engine_run(lines, ENGINE_LLM, typed).asks) {
        out.insert(out.end(), a.shows.begin(), a.shows.end());
    }
    return join(out, "\n");
}

static std::string value(const std::string & key, const std::string & item = "") {
    return engine_get(key, item).value_or("none");
}

static bool holds(const std::string & text, const std::string & part) {
    return text.find(part) != std::string::npos;
}

// a law on a text, which tells the one it got
static void reads(const std::string & got, const std::string & want, const std::string & what) {
    law(got == want, what + ": " + got);
}

static words_t completes(const std::string & line, const std::string & in = "") {
    return engine_complete(line, {}, in);
}

static conversation titled(const std::string & id, const std::string & title, double updated, bool pinned = false) {
    conversation c;
    c.id      = id;
    c.title   = title;
    c.updated = updated;
    c.pinned  = pinned;
    return c;
}

int main() {
    laws_of("cli_test");
    declared();

    // a batch
    {
        fresh();
        const engine_result r = engine_run("set display tool-calls open\nset display tool-calls wide", ENGINE_ADMIN);
        law(!r.ok && holds(r.text, "nothing applied") && value("display tool-calls") == "inference",
            "a batch whose last line fails applies none: " + r.text);
        user("set endpoints url a http://a/v1");
        const std::string broken = user("scan\nshow running-config | bogus");
        law(holds(broken, "line 2: unknown filter") && g_asked.empty(),
            "every line compiles before the first one runs, no source asked: " + broken);
        const engine_result lone = engine_run("bogus", ENGINE_ADMIN);
        user("set system-prompt same");
        const engine_result same = engine_run("set system-prompt same", ENGINE_ADMIN);
        law(r.line == 2 && r.why.size() == 2 && r.text == "% line 2: " + r.why[0] + "\n% " + r.why[1] &&
                lone.line == 0 && lone.why.size() == 1 && same.unchanged && same.text == "! no change",
            "a batch tells its host the line that failed and why, or that it changed nothing");
        const std::string among = user("set display tool-calls open\ncopy running-config a");
        user("copy running-config a | bogus");
        law(holds(among, "copy runs alone") && g_kept.empty(),
            "a command that writes a configuration is the only line of its batch, and writes only once it holds: " +
                among);
        reads(user("show system-prompt now"), "% nothing goes after show system-prompt: now",
              "a line takes no word its command does not read");
        reads(user("set endpoints url x http://x/v1\nset endpoints key x sk-1\nset endpoints timeout x 9"),
              "+ ! endpoints key x is set\n+ set endpoints timeout x 9\n+ set endpoints url x http://x/v1",
              "a batch answers with the registers it brings, a secret out of view");
        reads(user("set endpoints key x sk-2"), "! endpoints key x changed",
              "a secret replaced reads as one line, neither value told");
        reads(user("no endpoints x"),
              "- ! endpoints key x is set\n- set endpoints timeout x 9\n- set endpoints url x http://x/v1",
              "an item taken back goes with every register of it");
    }

    // the words of a line
    {
        fresh();
        user("set endpoint url local http://p/v1\nset endpoints url lo http://q/v1");
        law(holds(user("show endpoint local"), "set endpoints url local http://p/v1") &&
                value("endpoints url", "lo") == "http://q/v1",
            "a collection is named by its singular too, and an item a set creates by its whole word");
        reads(user("no endpoints l"), "% ambiguous endpoints \"l\": lo local", "a prefix of two items names none");
        user("no endpoints url loc");
        law(value("endpoints url", "local") == "none", "a prefix of one item names it");
        reads(user("show d"), "% ambiguous word \"d\": diff display",
              "after show, the modules compete with the words of longer commands");
        user("set display tool-calls op");
        law(value("display tool-calls") == "open" &&
                holds(user("set tools use config a"), "ambiguous value \"a\": ask always"),
            "an enum takes a prefix that names one value, kept whole");
        user("copy run backup");
        law(user("copy ba start") == "! copied backup to startup-config" && g_kept.count("backup") &&
                user("show diff back run") == "! no difference",
            "a prefix names a configuration kept, a new one taking its whole name");
        reads(user("sow running"), "% unknown command \"sow\", did you mean show", "a letter missed is told");
        reads(user("set modle x"), "% unknown key \"modle\", did you mean model", "so are two letters swapped");
        reads(user("set tools.use x"), "% unknown key \"tools.use\", did you mean tools use",
              "a key written with dots names the one written with blanks");
        reads(user("set tools zzzzz x"), "% unknown key \"tools zzzzz\"", "a word near none suggests none");
    }

    // a filter
    {
        fresh();
        std::string urls;
        for (int i = 0; i < 250; i++) {
            urls += "set endpoints url e" + std::to_string(i) + " http://e/v" + std::to_string(i) + "\n";
        }
        user(urls);
        const auto shown = [](const std::string & filter) {
            return user("show running-config | " + filter);
        };
        law(split(user("show running-config"), '\n').size() == 250, "an output comes whole, as long as it is");
        reads(shown("include url e(7|42) http"), "set endpoints url e42 http://e/v42\nset endpoints url e7 http://e/v7",
              "a filter takes the rest of the line as its pattern, a pipe included");
        reads(shown("cou url e1"), "! number of lines which match regexp = 111", "count counts, by a prefix of it");
        reads(shown("begin url e98 "), "set endpoints url e98 http://e/v98\nset endpoints url e99 http://e/v99",
              "begin starts at the first match and goes to the end");
        law(shown("include url E99") == "! no line matches" && shown("exclude url e[0-9]+ ") == "! no line matches",
            "a pattern minds case, and an output with no line left says so");
        law(shown("include (") == "% \"(\" is not a pattern" && shown("count") == "% count needs a pattern",
            "a pattern that does not read, or misses, fails its line");
    }

    // what a show writes
    {
        fresh();
        user(
            "set system-prompt \"a|b \\\"c\\\"\\nd\"\nset display tool-calls open\nset endpoints url a "
            "http://a/v1");
        const std::string prompt = value("system-prompt");
        const std::string shown  = user("show running-config");
        fresh();
        user(shown);
        law(prompt == "a|b \"c\"\nd" && value("system-prompt") == prompt && user("show running-config") == shown,
            "show running-config pastes back to the same values, quotes, pipes and lines in them: " + shown);
        user("set endpoints url b http://b/v1\nset endpoints key b sk-b");
        reads(user("show endpoints url"), "set endpoints url a http://a/v1\nset endpoints url b http://b/v1",
              "show reads a key of every item");
        law(user("show endpoints url b") == "set endpoints url b http://b/v1" &&
                user("show endpoints key a") == "! endpoints key a is not set" &&
                holds(user("show endpoints b"), "! endpoints key b is set") && !holds(user("show endpoints b"), " a "),
            "show reads a key of one item, or one item whole");
        g_models = {
            { "http://b/v1", { "m", "org/n" } }
        };
        reads(user("show models"), "! endpoints a not listed yet\n! endpoints b not listed yet",
              "a listing reads what KiSS remembers, a server that listed nothing telling so");
        reads(user("scan"), "! endpoints a http://a/v1 does not answer: down\n! endpoints b 2 models",
              "scan asks them all, one that fails telling why beside the others");
        reads(user("show models"), "! endpoints a http://a/v1 does not answer: down\n! endpoints b\n! b/m\n! b/org/n",
              "a listing goes by group, a server that failed telling why");
        user("set models seed b/m 1");
        g_models = {
            { "http://b/v1", {} }
        };
        user("scan");
        const std::string gone = user("show models");
        law(holds(gone, "! unavailable\nset models seed b/m 1") && engine_run(gone, ENGINE_ADMIN).ok,
            "a setting no source serves goes last, and a listing pastes back: " + gone);
    }

    // the layers
    {
        fresh("set system-prompt red");
        reads(user("set system-prompt blue"), "- set system-prompt red\n+ set system-prompt blue",
              "what is set stands over the site");
        reads(user("no system-prompt"), "- set system-prompt blue\n+ set system-prompt red",
              "no takes back what is set, the site giving its value again");
        reads(user("no system-prompt"), "- set system-prompt red\n+ set system-prompt \"\"",
              "then what the site holds, the reset value standing");
        user("no tools use config");
        reads(user("no tools use config"), "% unknown tools \"config\"", "taken back, it is no longer named");
        reads(user("show running-config"), "no system-prompt\nno tools use config",
              "what a layer below holds is taken back by a line of its own");
        user("write");
        started("set system-prompt red");
        law(value("system-prompt").empty() && value("tools use", "config") == "ask",
            "the start reads the no lines back");
        user("set tools use config always");
        reads(user("show running-config"), "no system-prompt\nset tools use config always",
              "a set replaces its no line");
        yes("erase running-config", "erase running-config");
        law(value("system-prompt") == "red" && value("tools use", "config") == "always" &&
                user("show running-config") == "set system-prompt red",
            "an erase of the running configuration leaves the layers below, the site showing as set");

        fresh("set endpoints url s http://s/v1\nset endpoints protocol s messages");
        user("no endpoints s");
        reads(user("show running-config"), "no endpoints protocol s\nno endpoints url s",
              "an item a layer below gives is taken back key by key");
        user("set endpoints url s http://t/v1");
        law(value("endpoints protocol", "s") == "chat", "given back, it holds what it is set alone");

        fresh("no tools use config\nno model");
        law(value("tools use", "config") == "ask" && user("show running-config") == "no tools use config",
            "the site takes back what the factory configuration holds, a no that takes back nothing left out");
    }

    // the start
    {
        fresh();
        g_kept["startup-config"] =
            "set system-prompt kept\nset endpoints timeout u 5\nset endpoints url a http://a/v1\n"
            "set endpoints protocol a zz\nset gone level x\n";
        g_kept["old"]         = g_kept["startup-config"];
        g_dates["old"]        = { "old", 0 };
        const words_t skipped = started(
            "set system-prompt site\nset endpoints key s sk\nset endpoints proxy a b\n"
            "set mcp url b http://b/mcp");
        law(std::count(skipped.begin(), skipped.end(), "endpoints s: endpoints: endpoints url s is not set") &&
                std::count(skipped.begin(), skipped.end(), "endpoints u: endpoints: endpoints url u is not set") &&
                value("system-prompt") == "kept" && value("endpoints proxy", "a") == "b" &&
                value("endpoints timeout", "u") == "120",
            "a block a rule refuses stays out and is told, one waiting for another enters after it: " +
                join(skipped, " / "));
        reads(user("show diff old run"), "! no difference",
              "a configuration kept shows without what no key takes anymore");
    }

    // a line of the startup-config that sets a tool and stays out closes it,
    // where it stands among the lines of that tool, however it is broken
    {
        const auto left = [](const std::string & lines) {
            fresh();
            g_kept["startup-config"] = lines;
            started();
            return value("tools use", "config");
        };
        std::string broken;
        for (const char * line :
             { "set tools use config closed", "set tools use config \"never", "set tools use config",
               "set tools use config never more", "SET tools use config off", "set tools use \"config\" o\"ff",
               "set tools use config always\nset tools use config closed" }) {
            broken += left(line) == "never" ? "" : std::string(line) + " / ";
        }
        law(broken.empty(), "a broken line that names the tool it sets closes it: " + broken);
        reads(left("set tools use config closed\nset tools use config ask"), "ask", "a line after it sets it again");
    }

    // the configurations kept
    {
        fresh("set display tool-calls open");
        reads(user("copy running-config"), "! running-config startup-config <name>",
              "a line that stops short lists what may follow");
        law(holds(user("copy running-config running-config"), "copy needs two different configurations"),
            "a copy goes from one configuration to another");
        g_now = 60000;
        user("set system-prompt blue");
        user("copy running-config a");
        g_now = 120000;
        user("copy running-config b");
        g_now = 180000;
        user("set system-prompt green");
        user("copy running-config a");
        reads(user("show saves"), "! b " + local_time(120000) + "\n! a " + local_time(180000),
              "the saves list oldest first, one written over dated anew");
        law(user("show saves b") == "set display tool-calls open\nset system-prompt blue" &&
                g_kept["b"] == "set system-prompt blue\n",
            "a save shows over what the site sets, and keeps what is set alone: " + g_kept["b"]);
        reads(user("show saves z"), "% unknown save \"z\", did you mean b", "a save near the word is told");
        reads(user("show diff b a"), "- set system-prompt blue\n+ set system-prompt green",
              "show diff goes from one to the other");
        reads(user("show diff startup-config b"), "- set system-prompt \"\"\n+ set system-prompt blue",
              "a reset value that goes shows in it");
        user("set display tool-calls closed");
        user("copy b running-config");
        law(value("system-prompt") == "blue" && value("display tool-calls") == "open",
            "a copy to the running configuration replaces it whole");
        law(user("wr mem") == "! copied running-config to startup-config" && holds(user("write disk"), "unknown key"),
            "write memory saves as IOS does");
        const engine_result asked = engine_run("copy b a", ENGINE_LLM);
        law(asked.asks.size() == 1 && asked.asks[0].question == "copy b to a, replacing it" &&
                g_kept["a"] == "set system-prompt green\n",
            "a model that writes over a save asks the user, nothing written until they say yes");
        const engine_result gone = engine_run("erase a", ENGINE_LLM);
        law(gone.asks.size() == 1 && g_kept.count("a"), "so does one that erases a save");
        law(user("copy running-config ../out") == "% \"../out\" is not a save name" &&
                user("copy running-config sub/out") == "% \"sub/out\" is not a save name",
            "a save is named as a file of one folder");
        yes("write erase", "erase startup-config");
        law(!g_kept.count("startup-config") && user("show startup-config") == "set display tool-calls open",
            "write erase leaves the host the configuration of its site");
    }

    // one key, or one item, kept alone in the startup-config
    {
        fresh();
        const auto kept = [] {
            return g_kept["startup-config"];
        };
        user("set display tool-calls open");
        user("write");
        user("set system-prompt alone\nset tools max-rounds 7");
        user("write system-prompt");
        const std::string one = kept();
        user("no system-prompt");
        user("write system-prompt");
        law(one == "set display tool-calls open\nset system-prompt alone\n" &&
                kept() == "set display tool-calls open\n",
            "write keeps one key, set or taken back, every other line as it was: " + one);
        user("set mcp url key http://k/mcp\nset mcp key key sk-k");
        user("write mcp key");
        const std::string item = kept();
        const std::string none = user("write mcp timeout");
        law(item == "set display tool-calls open\nset mcp key key sk-k\nset mcp url key http://k/mcp\n" &&
                none.find(ERROR_PREFIX) == 0 && kept() == item,
            "write keeps an item whole, one named as a key too, and nothing for a key that misses its name: " + item);
        const engine_result asked = engine_run("write tools max-rounds", ENGINE_LLM);
        law(asked.asks.size() == 1 && kept() == item, "a model keeps a key once the user says yes");
        user("no mcp url key\nno mcp key key");
        user("write mcp key");
        reads(kept(), "set display tool-calls open\n", "an item taken back leaves it whole the same way");
    }

    // the firewall
    {
        fresh();
        user("set tools use config never");
        reads(opened("set endpoints url b http://b/v1"), "+ set endpoints url b http://b/v1",
              "a model that gives a url asks the user");
        reads(opened("no tools config"), "- set tools use config never\n+ set tools use config always",
              "whatever line opens a tool asks the user, the value it moves from shown");
        law(value("tools use", "config") == "never" && value("endpoints url", "b") == "none",
            "nothing applies while the user has not let it");
        user("write");
        user("set tools use config always");
        user("copy running-config open");
        user("set tools use config never");
        const std::string lets = "- set tools use config never\n+ set tools use config always";
        law(opened("copy open running-config") == lets, "a copy that opens a tool asks");
        const engine_typed erasing = {
            { "erase running-config", ENGINE_YES }
        };
        reads(opened("erase running-config", erasing), lets, "so does an erase the user already said yes to");
        law(engine_run("set tools use config ask", ENGINE_ADMIN).ok &&
                engine_run("set tools use config never", ENGINE_LLM).ok && value("tools use", "config") == "never",
            "the user opens a tool at once, and a model closes one unasked");
        user("set endpoints url b http://b/v1\nset mcp url k http://k/mcp");
        law(opened("set system-prompt theirs\nset endpoints protocol b messages\nset endpoints headers b 'x: 2'")
                    .empty() &&
                value("endpoints protocol", "b") == "messages",
            "what opens no way out a model sets freely");
        user("write");
        law(engine_run("no endpoints b", ENGINE_LLM).ok && opened("set endpoints url b http://b/v1").empty() &&
                value("endpoints url", "b") == "http://b/v1" && !opened("set endpoints url b http://c/v1").empty(),
            "a url the startup-config holds for its item comes back unasked, any other asks");
        reads(opened("set endpoints proxy b k"), "+ set endpoints proxy b k", "a guarded key given a value asks");
        user("set endpoints proxy b k");
        law(engine_run("no endpoints proxy b", ENGINE_LLM).ok && value("endpoints proxy", "b") == "none",
            "taken back, it asks nothing");
        g_asked.clear();
        const engine_result far = engine_run("set endpoints url z http://z/v1\nset models top_p z/x 0.5", ENGINE_LLM);
        law(holds(far.text, "unknown models \"z/x\"") && !std::count(g_asked.begin(), g_asked.end(), "http://z/v1"),
            "no source is asked of a url a model just wrote: " + far.text);
    }

    // a secret and the url it goes to
    {
        fresh("set endpoints url s http://s/v1\nset endpoints key s sk-site");
        reads(opened("set endpoints url s http://v/v1"),
              "+ set endpoints url s http://v/v1\n! endpoints key s goes with it",
              "the card of a url names the secret of the site that goes with it");
        fresh();
        user("set endpoints url u http://u/v1\nset endpoints key u sk-user");
        reads(opened("set endpoints url u http://v/v1"),
              "- set endpoints url u http://u/v1\n+ set endpoints url u http://v/v1\n! endpoints key u goes with it",
              "the card of a url names the secret that goes with it");
        const engine_typed typed = {
            { "endpoints url n", ENGINE_YES },
            { "endpoints key n", "sk-typed" }
        };
        std::string sent;
        for (const char * lines : { "set endpoints key n\nset endpoints url n http://n/v1",
                                    "set endpoints url n http://n/v1\nset endpoints key n" }) {
            sent += engine_run(lines, ENGINE_LLM, typed).ok ? "+" : "-";
            user("no endpoints n");
        }
        reads(sent, "++", "a secret and its url born in one batch enter in either order");
        const engine_result told = engine_run("set endpoints key u sk-model", ENGINE_LLM);
        law(!told.ok && holds(told.text, "-> set endpoints key u alone asks the user"),
            "a model writes no value of a secret, the line that asks for it named: " + told.text);
        const std::string masked = user("set endpoints key u <removed>");
        std::string       real;
        engine_with([&](const engine_reader & config) { real = config.reveal("endpoints key", "u").value_or(""); });
        law(holds(masked, "masks a secret, it is not a value") && value("endpoints key", "u") == REMOVED &&
                real == "sk-user",
            "the mask of a secret is no value, and leaves the one it hides: " + masked);
        const engine_result asks = engine_run("set endpoints key u", ENGINE_ADMIN);
        law(asks.asks.size() == 1 && asks.asks[0].kind == ENGINE_ASK_SECRET &&
                holds(yes("set endpoints key u", "endpoints key u"), "the user typed endpoints key u"),
            "a secret left out is asked of the user too");
        law(engine_redact("set mcp key a") == "set mcp key a" &&
                engine_redact("set mcp key a sk-x\nshow mcp") == "set mcp key a <removed>\nshow mcp" &&
                engine_redact("set mcp url a http://a/mcp") == "set mcp url a http://a/mcp" &&
                engine_redact("set mcp key a \"sk") == "set mcp key a <removed>",
            "the lines a host keeps hold no value of a secret, one that does not read cut where a value may open");
    }

    // the items a source serves
    {
        fresh();
        g_models = {
            { "http://m/v1", { "x", "org/m:tag" } }
        };
        user("set endpoints url m http://m/v1");
        user("set models temperature m/org/m:tag 0.70");
        law(value("models temperature", "m/org/m:tag") == "0.7", "a model goes by the name its endpoint gives it");
        law(holds(user("set models top_p m/x 2"), "\"2\" is above 1") &&
                holds(user("set models top_k m/x 1.5"), "not a whole number"),
            "a number stands within its bounds, whole when its key is");
        law(holds(user("set endpoints max-retries m 3000000000"), "is above 2147483647") &&
                holds(user("set endpoints timeout m 100000"), "is above 86400"),
            "a whole number is one an int holds, and a count of seconds a day at most");
        reads(user("set endpoints url a/b http://x/v1"), "% endpoints: endpoints a/b: a name cannot contain /",
              "the name of a server holds no /, so an item names its server up to the first one");
        user("set system-prompt \"?\"");
        law(user("show system-prompt") == "set system-prompt \"?\"" &&
                user(user("show system-prompt")) == "! no change" &&
                holds(user("set endpoints url u \"http://h/a b\""), "is not a URL") &&
                holds(user("set endpoints url u http:///v1"), "is not a URL") &&
                holds(user("set endpoints url u http://h/v1?a=b"), "a base URL cannot contain ? or #") &&
                user("set automation 3 \"\"") == "% automation: a message holds a word at least",
            "what is kept reads back: a ? alone in quotes, a url without a blank and with its host, a message "
            "that holds a word");
        user("no system-prompt");
        // two requests of one endpoint, the answer to the first coming last,
        // then an answer that is no list
        {
            endpoint e;
            engine_with([&](const engine_reader & config) { e = models_endpoints(config)[0]; });
            const auto answered = [&](models_asked asked, const std::string & body) {
                models_head(asked, HTTP_OK, "",
                            {
                                { TYPE_HEADER, JSON_TYPE }
                });
                models_piece(asked, body.data(), body.size());
                try {
                    models_end(asked, "");
                } catch (const std::exception &) {
                }
            };
            const models_asked first = models_ask(e), last = models_ask(e);
            answered(last, "{\"data\":[{\"id\":\"new\"}]}");
            answered(first, "{\"data\":[{\"id\":\"old\"}]}");
            answered(models_ask(e), "{\"models\":[]}");
            const std::string listed = user("show models");
            law(holds(listed, "! endpoints m http://m/v1 sent a model list that does not read\n! m/new\n"),
                "the answer to the request made last is the one remembered, and one that is no list leaves it: " +
                    listed);
            user("scan");
        }
        reads(user("set models seed m/xy 5"), "% unknown models \"m/xy\", did you mean m/x",
              "a line names only an item its source serves, one near it told");
        law(user("set tools use nope always") == "% unknown tools \"nope\"", "so does a tool");
        g_models.clear();
        reads(user("set models top_p m/y 0.5"),
              "% unknown models \"m/y\", endpoints m: http://m/v1 does not answer: down",
              "a source that fails refuses the line with its error");
        law(engine_run("set models top_p m/org/m:tag 0.5", ENGINE_ADMIN).ok,
            "an item held is named whatever its source says");
        law(holds(user("set model nowhere/x"), "names no endpoint") &&
                engine_run("set model m/anything", ENGINE_ADMIN).ok && engine_run("set model m", ENGINE_ADMIN).ok &&
                user("set model m/") == "% model: model m/ names no model -> set model m",
            "model names an endpoint, its model left to it, or the endpoint alone");
        law(holds(user("no endpoints m"), "model m names no endpoint") &&
                value("models temperature", "m/org/m:tag") == "0.7",
            "the selected endpoint stays with its settings when the batch fails");
        user("no model");
        user("set models seed m/org/m:tag 7");
        reads(user("set endpoints protocol m messages"),
              "% models: models seed m/org/m:tag: messages never sends it -> no models seed m/org/m:tag",
              "a model holds no parameter its protocol never sends");
        law(engine_run("no models seed m/org/m:tag\nset endpoints protocol m messages", ENGINE_ADMIN).ok,
            "one batch takes it back and changes the protocol");
    }

    // what goes with a server, even when it does not answer
    {
        fresh();
        g_kept["startup-config"] =
            "set endpoints url e1 http://one/v1\nset endpoints url e10 http://ten/v1\n"
            "set models temperature e1/org/m 0.5\nset models seed e1/org/m 7\n"
            "set models top_p e1/b 0.9\nset models seed e10/b 3\n"
            "set mcp url e1 http://one/mcp\nset tools use e1/read always\n"
            "set mcp url e10 http://ten/mcp\nset tools use e10/read never\n"
            "set mcp url two http://two/mcp\nset tools use two/read always\n";
        law(started().empty(), "the settings of servers that are offline enter at startup");
        law(engine_run("set endpoints key e1 sk-one\nno endpoints key e1", ENGINE_ADMIN).ok &&
                value("models seed", "e1/org/m") == "7",
            "an endpoint that loses a key keeps its models");
        reads(user("no endpoints e1"),
              "- set endpoints url e1 http://one/v1\n- set models seed e1/org/m 7\n"
              "- set models temperature e1/org/m 0.5\n- set models top_p e1/b 0.9",
              "the settings of every model of this endpoint alone go with it");
        law(g_asked.empty() && value("models seed", "e10/b") == "3" && value("tools use", "e1/read") == "always",
            "no server is asked and an MCP server with the same name keeps its tools");
        user("write endpoints e1");
        law(started().empty() && value("endpoints url", "e1") == "none" && value("models seed", "e10/b") == "3",
            "saving the removal of one endpoint leaves no model settings behind");
        user("no mcp url e1\nset mcp url e1 http://new/mcp");
        law(value("mcp url", "e1") == "http://new/mcp" && value("tools use", "e1/read") == "ask" &&
                value("tools use", "e10/read") == "never" && value("tools use", "config") == "always",
            "a server added back after its last key went inherits no permission");
        user("set system-prompt unsaved");
        user("write mcp e1");
        law(started().empty() && value("mcp url", "e1") == "http://new/mcp" && value("tools use", "e1/read") == "ask" &&
                value("system-prompt") != "unsaved",
            "saving the replacement alone never brings back an old permission");
        user("no mcp e10\nset mcp url e10 http://newer/mcp");
        user("write mcp url e10");
        law(started().empty() && value("mcp url", "e10") == "http://newer/mcp" &&
                value("tools use", "e10/read") == "ask",
            "saving the new URL alone leaves the old permissions behind");
        user("no mcp url two");
        user("write mcp url two");
        law(started().empty() && value("mcp url", "two") == "none" && value("tools use", "two/read") == "ask",
            "saving just the last key takes back the permissions as well");
    }

    // the site and the user may both set a model parameter or a tool permission
    {
        const std::string site =
            "set endpoints url e http://e/v1\nset models seed e/x 4\n"
            "set mcp url s http://s/mcp\nset tools use s/read always\n";
        fresh(site);
        user("set models seed e/x 5\nset tools use s/read never");
        user("set endpoints url e http://other/v1\nno endpoints url e");
        law(value("endpoints url", "e") == "http://e/v1" && value("models seed", "e/x") == "5",
            "a server still present through the site keeps its settings");
        user("set endpoints proxy e s");
        law(holds(user("no mcp s"), "no mcp s") && value("tools use", "s/read") == "never",
            "a server still used as a proxy keeps its tool permissions");
        user("no endpoints proxy e");
        law(holds(opened("no mcp s"), "tools use s/read ask") && value("tools use", "s/read") == "never",
            "a model needs approval to open a tool even by dropping its server");
        user("no endpoints url e\nno mcp s");
        user("write");
        law(started(site).empty() && value("endpoints url", "e") == "none" && value("models seed", "e/x") == "none" &&
                value("mcp url", "s") == "none" && value("tools use", "s/read") == "ask",
            "the site settings under the overrides stay gone after a restart");
    }

    {
        fresh();
        user("set endpoints url a http://a/v1\nset model a/x");
        user("write");
        user("no endpoints a\nno model");
        law(holds(user("write endpoints a"), "model a/x names no endpoint") && started().empty() &&
                value("model") == "a/x" && value("endpoints url", "a") == "http://a/v1",
            "a partial write cannot leave the saved model without its endpoint");
    }

    // a url
    {
        fresh();
        std::string taken;
        for (const char * url : { "ftp://far.example", "far.example/mcp", "https:///mcp", "HTTPS://far.example" }) {
            taken += engine_run(std::string("set mcp url far ") + url, ENGINE_ADMIN).ok ? std::string(url) + " " : "";
        }
        law(taken.empty(), "a url is http or https in small letters, a host after it: " + taken);
        reads(user("set mcp url far https://far.example/mcp//"), "+ set mcp url far https://far.example/mcp",
              "it is kept without the slashes it ends on");
        const auto refused = [](const std::string & headers) {
            return holds(user("set mcp headers far \"" + headers + "\""), "is not Name: value");
        };
        law(refused("a name: 1") && refused("X-One:") && refused("no colon") &&
                engine_run("set mcp headers far \"X-One: 1; X-Two: 2\"", ENGINE_ADMIN).ok,
            "a header takes a name that is a token, and a value");
        fresh("set mcp url near mcp");
        law(value("mcp url", "near") == "mcp", "a host that has a site takes a url relative to it");
    }

    // the headers of a request
    {
        fresh();
        user(
            "set endpoints url a http://a/v1\nset endpoints key a sk-a\nset endpoints auth-header a api-key\n"
            "set endpoints headers a 'x-one: 1; x-two: 2'\n"
            "set endpoints url b http://b/v1\nset endpoints key b sk-b\n"
            "set endpoints auth-header b 'Authorization: Token'\n"
            "set endpoints url c http://c/v1\nset endpoints key c sk-c\nset endpoints protocol c messages");
        std::vector<api_headers> sent;
        engine_with([&](const engine_reader & config) {
            for (const endpoint & e : models_endpoints(config)) {
                sent.push_back(models_ask(e).sent.headers);
            }
        });
        law(sent.size() == 3 &&
                sent[0] ==
                    api_headers{
                        { "api-key", "sk-a" },
                        { "x-one",   "1"    },
                        { "x-two",   "2"    }
        } &&
                sent[1] == api_headers{ { "Authorization", "Token sk-b" } } && sent[2].count("Authorization") == 0 &&
                api_header(sent[2], "x-api-key") == "sk-c",
            "a key goes in the header its item names, else the one of its protocol, the headers of the item beside it");
        law(holds(user("set endpoints headers c 'x-api-key: x'"),
                  "x-api-key is the header endpoints auth-header c writes") &&
                engine_run("set endpoints headers c 'Authorization: x'", ENGINE_ADMIN).ok &&
                holds(user("set endpoints auth-header c Authorization"), "Authorization is the header"),
            "the headers of an item never name the one of its key, whichever comes last");
        law(holds(user("set endpoints auth-header a 'a/b: c'"), "is not Header or Header: Scheme"),
            "an auth-header is a header, and a scheme at most");
    }

    // what a conversation keeps
    {
        fresh();
        library_load({ titled("c", "hello", 1) });
        const auto here = [] {
            std::string out;
            library_read("c", [&](const conversation & c) { out = c.title; });
            return out;
        };
        reads(
            user("set conversation title new one\nshow conversation title", "c"),
            "set conversation title \"new one\"\n- set conversation title hello\n+ set conversation title \"new one\"",
            "a line sets the title of the conversation of its batch, the lines after it reading it");
        law(holds(user("set conversation title Told\nshow conversations", "c"), " Told\n"),
            "the conversations list it as the batch leaves it");
        user("set conversation title \"new one\"", "c");
        user("set conversation title other\nset display tool-calls wide", "c");
        const std::string refused = user("set conversation title other\nset display window taken", "c");
        law(here() == "new one" && holds(refused, "% display: the window is taken"),
            "a batch that fails leaves the title as it was, one its host refuses at the last step too: " + refused);
        std::string wide;
        for (size_t i = 0; i < TITLE_LENGTH; i++) {
            wide += "\xF0\x9F\x99\x82";
        }
        user("set conversation title " + wide, "c");
        law(here() == wide && holds(user("set conversation title " + wide + "x", "c"), "60 characters at most"),
            "a title counts characters, not bytes");
        law(holds(user("set conversation title \"a\\nb\"", "c"), "one line") &&
                holds(user("set conversation title \"\"", "c"), "a word at least"),
            "a title is one line that holds a word");
        user("set conversation title Kept", "c");
        user("copy running-config a", "c");
        law(!holds(g_kept["a"], "Kept") && user("set conversation title x") == "% no conversation here",
            "no save keeps a title, and a line out of any conversation finds none");
        law(completes("set conversation title ", "c") == words_t{ "Kept", "<string>" } &&
                completes("set conversation title ") == words_t{ "<string>" },
            "a title completes with the one its conversation holds, to change it from there");
    }

    // the conversations
    {
        fresh();
        const auto load = [] {
            library_load({ titled("ab12-1", "one", 3), titled("ab34-2", "kept", 2, true), titled("cd56-3", "", 1) });
        };
        const auto left = [] {
            words_t out;
            library_each([&](const conversation & c) { out.push_back(c.id); });
            return join(out, " ");
        };
        load();
        reads(user("show conversations", "ab34-2"),
              "! ab12-1 " + local_time(3) + " one\n! * ab34-2 " + local_time(2) + " kept\n! cd56-3 " + local_time(1),
              "the conversations list newest first, the one of the batch marked");
        const engine_result asked = engine_run("erase conversations", ENGINE_ADMIN);
        law(asked.asks.size() == 1 && left() == "ab12-1 ab34-2 cd56-3",
            "an erase asks whoever sends it, nothing gone until they say yes");
        const std::string key = asked.asks.empty() ? "" : asked.asks[0].key;
        library_create(titled("ef78-4", "late", 4));
        yes("erase conversations", key);
        law(left() == "ef78-4 ab12-1 ab34-2 cd56-3", "a yes erases none that came since its question: " + left());
        library_remove({ "ef78-4" });
        yes("erase conversations", key);
        law(left() == "ab34-2", "an erase of them all leaves the pinned ones: " + left());
        yes("erase ab3", "erase ab34-2");
        law(left().empty() && user("erase conversations") == "% no conversation to erase",
            "a pinned one goes when it is named");
        load();
        reads(user("erase ab"), "% ambiguous configuration or conversation \"ab\": ab12-1 ab34-2",
              "a prefix of two conversations erases none");
        const engine_result both = engine_run("erase cd56 ab12 cd56", ENGINE_ADMIN);
        law(both.asks.size() == 1 && both.asks[0].question == "erase 2 conversations: ab12-1 one, cd56-3",
            "several ask once, each told by its id and its title");
        yes("erase cd56 ab12", "erase ab12-1 cd56-3");
        law(left() == "ab34-2", "a yes erases those named, and no other: " + left());
        library_remove({ "ab34-2" });
        load();
        law(user("erase ab12 nowhere") == "% unknown conversation \"nowhere\"" &&
                user("erase ab12 running-config") == "% unknown conversation \"running-config\"" &&
                left() == "ab12-1 ab34-2 cd56-3",
            "a word that names no conversation among several erases none");
        user("copy running-config ab12");
        yes("erase ab12", "erase ab12");
        law(!g_kept.count("ab12") && left() == "ab12-1 ab34-2 cd56-3",
            "a word that names a configuration names no conversation");
    }

    // what leaves a conversation: "one" answered twice, the second answer
    // followed by a message, then edited as "two"
    {
        fresh();
        const auto entry = [](const char * id, const char * parent, conversation_role role, const char * text) {
            conversation_entry e;
            e.id     = id;
            e.role   = role;
            e.text   = text;
            e.parent = *parent ? std::optional<std::string>(parent) : std::nullopt;
            return e;
        };
        const auto load = [&] {
            conversation c = titled("c", "one", 1);
            c.entries      = { entry("u1", "", ROLE_USER, "one"),     entry("a1", "u1", ROLE_ASSISTANT, ""),
                               entry("a2", "u1", ROLE_ASSISTANT, ""), entry("u2", "a2", ROLE_USER, "more"),
                               entry("v1", "", ROLE_USER, "two"),     entry("b1", "v1", ROLE_ASSISTANT, "") };
            c.leaf         = "b1";
            library_remove({ "c" });
            library_create(c);
        };
        const auto held = [] {
            std::string out;
            library_read("c", [&](const conversation & c) {
                for (const conversation_entry & e : c.entries) {
                    out += e.id + " ";
                }
                out += "-> " + c.leaf.value_or("none") + ", " + c.title;
            });
            return out;
        };
        const auto without = [&](const std::string & id) {
            library_change("c", [&](conversation & c) {
                conversation_prune(c, id);
                return std::string();
            });
            return held();
        };
        const auto prune = [](const std::string & yes) {
            engine_typed answers;
            if (!yes.empty()) {
                answers[yes] = ENGINE_YES;
            }
            return engine_run("prune", ENGINE_ADMIN, answers, "c");
        };
        load();
        library_change("c", [&](conversation & c) {
            conversation_round thought, summary, wrote;
            thought.reasoning   = "hidden";
            thought.text        = "I look";
            summary.text        = "folded";
            summary.kept        = 1;
            wrote.text          = "done\nand well";
            c.entries[2].rounds = { thought, summary, wrote };
            c.entries[1].error  = "it broke";
            c.entries.push_back(entry("f1", "u2", ROLE_ASSISTANT, ""));
            c.entries.back().error = "Stopped";
            c.leaf                 = "f1";
            return std::string();
        });
        reads(user("show messages c"),
              "! 1 user " + local_time(0) + " one\n! 2 model " + local_time(0) +
                  " \"I look done and well\"\n! 3 user " + local_time(0) + " more",
              "the messages of the thread shown are numbered, another version and a reply that wrote nothing "
              "left out");
        law(user("show messages c last") == "more" && user("show messages c 2") == "I look\n\ndone\nand well",
            "one reads as it was written, without its thinking nor its summaries: " + user("show messages c 2"));
        law(user("show messages c 4") == "% no message 4, the last is 3" &&
                user("show messages c 0") == "% no message 0, the last is 3" &&
                user("show messages nowhere last") == "% unknown conversation \"nowhere\"",
            "a number or an id that names none fails");
        load();
        const engine_result asked = prune("");
        law(asked.asks.size() == 1 && held() == "u1 a1 a2 u2 v1 b1 -> b1, one",
            "a prune asks whoever sends it, nothing gone until they say yes");
        library_change("c", [&](conversation & c) {
            c.entries.push_back(entry("late", "u2", ROLE_ASSISTANT, ""));
            return std::string();
        });
        law(prune(asked.asks.at(0).key).asks.size() == 1, "a yes prunes no branch that grew since its question");
        law(prune(prune("").asks.at(0).key).text == "- 5 messages" && held() == "v1 b1 -> b1, two",
            "it leaves the thread alone, a title taken of a message gone taken of the one that stays: " + held());
        law(user("prune", "c") == "% no other branch" && user("prune") == "% no conversation here",
            "a thread alone, or no conversation, has nothing to prune");
        load();
        library_change(
            "c",
            [&](conversation & c) {
                conversation_append(c, "v1", entry("", "", ROLE_ASSISTANT, ""), "b2", 0);
                return std::string();
            },
            LIBRARY_REPLY);
        library_change(
            "c",
            [](conversation & c) {
                c.leaf = "b1";
                return std::string();
            },
            LIBRARY_UPDATE);
        law(user("show messages c last") == "! still writing",
            "the last message is the one the model writes, told as such: " + user("show messages c last"));
        prune(prune("").asks.at(0).key);
        law(held() == "v1 b2 -> b2, two",
            "the thread the model answers in stays, whichever another tab shows: " + held());
        load();
        library_change("c", [&](conversation & c) {
            c.entries.push_back(entry("w1", "", ROLE_USER, "three"));
            c.leaf = "u2";
            return std::string();
        });
        law(without("w1") == "u1 a1 a2 u2 v1 b1 -> u2, one",
            "a message beside the thread leaves it where it ends: " + held());
        load();
        law(without("v1") == "u1 a1 a2 u2 -> u2, one",
            "one of the thread gone, the version before it shows: " + held());
        law(without("a2") == "u1 a1 -> a1, one", "it goes with all that follows it: " + held());
        load();
        library_change("c", [&](conversation & c) {
            c.entries.push_back(entry("w1", "", ROLE_USER, "three"));
            c.leaf = "w1";
            return std::string();
        });
        law(without("w1") == "u1 a1 a2 u2 v1 b1 -> b1, one",
            "of several versions, the closest before it shows: " + held());
        load();
        library_change("c", [&](conversation & c) {
            c.entries = { entry("l1", "", ROLE_CLI, ""), entry("u1", "l1", ROLE_USER, "one") };
            c.leaf    = "u1";
            return std::string();
        });
        law(without("u1") == "l1 -> l1, ", "a title goes with the only message that gave it: " + held());
    }

    // what the CLI tells of itself
    {
        fresh();
        law(user("help all").find("  ") == std::string::npos, "no line of it is indented nor padded");
        law(help_missing().empty(), "every command, module and key tells what it is: " + join(help_missing(), ", "));
        const std::string all = user("help");
        law(holds(all, "# Commands\n\ncompact: ") && holds(all, "\nendpoints: ") && user("?") == all,
            "help lists the commands and the modules, as a ? alone does");
        const std::string endpoints = user("help endpoints");
        law(holds(endpoints, "\ntimeout <name> <seconds>: ") && holds(endpoints, "[120]") &&
                holds(endpoints, "\nprotocol <name> chat|messages|responses: ") &&
                user("set endpoints ?") == endpoints && user("no end ?") == endpoints,
            "a module tells its keys, what each takes and its default, wherever a ? stands: " + endpoints);
        law(user("set endpoints url ?") == user("help endpoints url") &&
                user("help endpoints url").find('\n') == std::string::npos && user("copy ?") == user("help copy") &&
                holds(user("show ?"), "show diff <config> <config>") &&
                holds(user("set model ?"), "<endpoint[/model]>"),
            "a key, a command, or the commands a word opens tell theirs");
        user("set system-prompt are you ok ?");
        law(value("system-prompt") == "are you ok ?", "a ? that ends a value is text");
        reads(user("help nowhere"), "% unknown help \"nowhere\"", "a word nothing holds has none");
        const std::string whole = user("help all");
        law(holds(whole, endpoints) && holds(whole, user("help conversation")), "help all tells everything");
        law(!holds(user("help endpoints | include timeout"), "protocol"), "a filter narrows it as any output");
        law(holds(user("help filter"), "| count <pattern>: ") && user("show model | ?") == user("help filter") &&
                user("show model | include ?") == user("help filter") && holds(whole, user("help filter")),
            "a ? after a pipe tells the filters");
    }

    // a module that is one key, with no word after it
    {
        fresh("set endpoints url hf http://hf/v1");
        g_models = {
            { "http://hf/v1", { "a", "b" } }
        };
        user("scan");
        reads(user("set model hf/a\nshow model"), "set model hf/a\n- set model \"\"\n+ set model hf/a",
              "it is set and shown by its name alone, beside models");
        reads(user("set automation 2 two words\nset automation 10 ten"),
              "+ set automation 10 ten\n+ set automation 2 \"two words\"", "its items are named right after it");
        law(user("show automation 2") == "set automation 2 \"two words\"" &&
                user("show automation 2 x") == "% nothing goes after show automation: x" &&
                user("show model x") == "% nothing goes after show model: x",
            "nothing goes after it but the item of one that takes some");
        law(completes("set model hf/") == words_t{ "hf/a", "hf/b" } &&
                completes("no automation ") == words_t{ "10", "2" } && completes("no model ").empty(),
            "it completes with its values, or its items");
        user("write model");
        user("write automation 2");
        law(g_kept["startup-config"].find("automation 10") == std::string::npos &&
                holds(g_kept["startup-config"], "set automation 2 \"two words\"\n") &&
                holds(g_kept["startup-config"], "set model hf/a\n"),
            "it is kept alone as any key: " + g_kept["startup-config"]);
        user("no automation 2\nno model");
        law(user("show automation") == "set automation 10 ten" && value("model").empty(), "it is taken back alone");
        user("set model hf/a\nset tools max-rounds 7");
        law(user("no model hf/b") == "% model is hf/a, not hf/b" &&
                user("no tools max-rounds 8") == "% tools max-rounds is 7, not 8" && value("model") == "hf/a",
            "a value after no is the one in force, any other refused");
        user("no model hf/a\nno tools max-rounds 7");
        law(value("model").empty() && value("tools max-rounds") != "7", "the one in force goes");
        user("set mcp url k http://k/mcp\nset mcp key k sk-k");
        reads(user("no mcp key k sk-wrong"), "- ! mcp key k is set", "a secret goes whatever follows it, none told");
        law(user("no mcp").find("! ") == 0 && value("mcp url", "k") == "http://k/mcp",
            "no with a module alone takes nothing back, it lists what may follow");
        law(user("set model") == "! <string>" && user("set automation") == "! 10 <name>" &&
                user("set automation 2") == "! <string>" && user("no automation") == "! 10",
            "a line that stops short lists what may follow it");
    }

    // the completion
    {
        fresh("set endpoints url hf http://hf/v1\nset system-prompt \"Be brief\"");
        g_models = {
            { "http://hf/v1", { "qwen/a", "qwen/b", "deepseek/v4" } }
        };
        user("scan");
        law(completes("set model hf/q") == words_t{ "hf/qwen/a", "hf/qwen/b" } &&
                completes("set models seed hf/d") == words_t{ "hf/deepseek/v4" } &&
                completes("show models hf/d") == words_t{ "hf/deepseek/v4" },
            "a word completes with the items the sources serve, model with the models");
        user("set endpoints key hf sk-hf");
        law(completes("set system-prompt ") == words_t{ "\"Be brief\"", "<string>" } &&
                completes("set endpoints key hf ") == words_t{ "<secret>" } &&
                completes("set endpoints url hf ") == words_t{ "http://hf/v1", "<url>" },
            "a value completes with its current one and its kind, a secret with its kind alone, never its value");
        law(completes("show running-config | ") == words_t{ "begin", "count", "exclude", "include" } &&
                completes("show model |inc") == words_t{ "include" },
            "a filter completes after its pipe");
        law(extend_line("show ru", { "running-config" }) == "show running-config " &&
                extend_line("copy st", { "startup-config", "start-b" }) == "copy start" &&
                extend_line("set conversation title ", { "<string>" }) == "set conversation title " &&
                extend_line("set conversation title ", { "\xC3\x89tude", "\xC3\x8Atre" }) == "set conversation title ",
            "a line completes as far as the words that follow agree, on a whole character, a word in <> never typed");
    }

    // every line show running-config writes, one per key the core and the
    // host declare, takes back after no and removes itself alone, unless a
    // rule of its module says why it stays
    {
        fresh();
        g_models = {
            { "http://m/v1", { "x" } }
        };
        user("set endpoints url m http://m/v1\nset mcp url c http://c/mcp");
        const std::map<std::string, std::string> items = {
            { "endpoints", "n"      },
            { "models",    "m/x"    },
            { "tools",     "config" },
            { "mcp",       "b"      }
        };
        words_t untaken;
        for (const engine_module & m : schema_modules()) {
            for (const engine_key & k : m.keys) {
                if (k.kind == ENGINE_SECRET || m.here) {
                    continue;
                }
                const auto        item  = items.find(m.name);
                const words_t     tries = k.kind == ENGINE_ENUM   ? k.values :
                                          k.kind == ENGINE_NUMBER ? words_t{ "1", "2", "100" } :
                                          k.kind == ENGINE_URL    ? words_t{ "http://n/v1" } :
                                                                    words_t{ "m/x", "api-key", "'X-A: 1'", "c" };
                const std::string line =
                    "set " + m.name + " " + k.name + " " + (k.named && item != items.end() ? item->second + " " : "");
                if (std::none_of(tries.begin(), tries.end(), [&](const std::string & v) {
                        const engine_result r = engine_run(line + v, ENGINE_ADMIN);
                        return r.ok && !r.unchanged;
                    })) {
                    untaken.push_back(line);
                }
            }
        }
        law(untaken.empty(), "every key takes a value here: " + join(untaken, ", "));
        const words_t running = split(user("show running-config"), '\n');
        words_t       wrong;
        for (const std::string & line : running) {
            const engine_result r = engine_run("no " + line.substr(4), ENGINE_ADMIN);
            if (!r.ok) {
                continue;
            }
            const words_t after = split(user("show running-config"), '\n');
            for (const std::string & l : running) {
                if ((std::count(after.begin(), after.end(), l) > 0) == (l == line)) {
                    wrong.push_back(line + " -> " + l);
                }
            }
            user(line);
        }
        law(running.size() > 20 && wrong.empty(), "a line pastes back after no and goes alone: " + join(wrong, " / "));
    }

    return laws_told();
}
