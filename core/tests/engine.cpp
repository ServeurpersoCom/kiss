// engine.cpp: the laws of the engine, run as the build ends: no takes back
// what the running configuration sets, the factory value applying again, then
// what the factory configuration holds, as a no line of its own that write
// saves and the boot reads back; an item taken back goes, a set gives it back,
// an erase of the running configuration brings the factory configuration back
// whole, and a no line that takes back nothing stays out at boot; an MCP
// client opens a guarded register only once the user lets it, whatever line
// opens it, while the administrator opens it at once; a key of the
// administrator, where commands and the tools on files run, moves by no line
// of an MCP client, the administrator moving it at once; the mask of a secret
// is no value; the lines a host keeps hold no value of a secret they write; a
// key written with dots names the one written with blanks, and show
// running-config all lists every key; the modules stand by name, whatever
// order their files register in; a batch whose sender left while its sources
// answered applies nothing

#include "engine/engine.h"

#include "engine/complete.h"
#include "engine/schema.h"
#include "engine/text.h"
#include "lib/json.h"
#include "lib/quit.h"
#include "lib/tools.h"
#include "tests/factory.h"
#include "tests/laws.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;

// what a batch of the administrator answers
static std::string admin(const std::string & lines) {
    return engine_run(lines, ENGINE_ADMIN).text;
}

// what an erase the administrator confirmed answers
static std::string erased(const std::string & what) {
    return engine_run("erase " + what, ENGINE_ADMIN,
                      engine_typed{
                          { "erase " + what, ENGINE_YES }
    })
        .text;
}

// whether the running configuration holds an item of shells
static bool shell(const std::string & name) {
    bool found = false;
    engine_with([&](const engine_reader & config) {
        for (const std::string & n : config.names("shells")) {
            found = found || n == name;
        }
    });
    return found;
}

static std::string read(const fs::path & p) {
    std::ifstream     f(p);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

int main() {
    laws_of("engine_test");
    const fs::path root = fs::temp_directory_path() / ("engine_test." + std::to_string(std::random_device{}()));
    fs::create_directories(root);
    const fs::path configs = root / "configs";
    fs::create_directories(configs);
    const fs::path conf = configs / "startup-config.conf";
    std::ofstream(conf) << "set shells command zsh \"bash -s\"\n";
    laws_factory();
    engine_start(configs.u8string(), "test");

    law(admin("no shells command zsh") == "- set shells command zsh \"bash -s\"\n+ set shells command zsh \"zsh -s\"",
        "no takes back what the running configuration sets, the factory value applying again");
    law(admin("no shells command zsh") == "- set shells command zsh \"zsh -s\"",
        "no takes back what the factory configuration holds");
    law(!shell("zsh"), "an item whose every key is taken back goes");
    law(admin("no shells command zsh") == "% unknown shells \"zsh\"", "an item taken back is no longer named");
    law(admin("no shells powershell").find("- set shells command powershell") == 0,
        "no takes back an item the factory configuration holds, every key of it");
    law(!shell("powershell"), "an item taken back whole goes");
    law(admin("show running-config") == "no shells command powershell\nno shells command zsh",
        "show running-config writes what it takes back as no lines");

    law(admin("write").find("copied") != std::string::npos, "write saves the no lines");
    law(read(conf) == "no shells command powershell\nno shells command zsh\n",
        "the startup-config kept holds the no lines");
    // one key kept alone: what else the running-config changed stays unsaved,
    // and a key taken back leaves the startup-config the same way
    {
        const std::string before = read(conf);
        admin("set server hostname alone\nset tools max-rounds 7");
        const std::string wrote = admin("write server hostname");
        const std::string kept  = read(conf);
        admin("no server hostname");
        const std::string back = admin("write server hostname");
        law(wrote == "! copied server hostname to startup-config" &&
                kept.find("set server hostname alone\n") != std::string::npos &&
                kept.find("max-rounds") == std::string::npos && kept.find(before) != std::string::npos &&
                back == wrote && read(conf) == before,
            "write keeps one key in the startup-config, every other line of it as it was: " + wrote + " / " + kept);
        const engine_result asked = engine_run("write tools max-rounds", ENGINE_MCP);
        {
            // a batch tells its host what it would else read in its words
            engine_run("set server hostname alone", ENGINE_ADMIN);
            const engine_result same   = engine_run("set server hostname alone", ENGINE_ADMIN);
            const engine_result broken = engine_run("set server hostname other\nbogus", ENGINE_ADMIN);
            const engine_result lone   = engine_run("bogus", ENGINE_ADMIN);
            law(same.ok && same.unchanged && same.text == "! no change" && !broken.ok && broken.line == 2 &&
                    broken.why.size() == 2 && broken.why[1] == "nothing applied" &&
                    broken.text == "% line 2: " + broken.why[0] + "\n% nothing applied" && lone.line == 0 &&
                    lone.why.size() == 1 && lone.text == "% " + lone.why[0] && !lone.unchanged,
                "a batch tells that it changed nothing, and of one that fails its line and why: " + broken.text);
            engine_run("no server hostname", ENGINE_ADMIN);
        }
        law(asked.asks.size() == 1 && asked.asks[0].kind == ENGINE_ASK_COMMAND &&
                asked.asks[0].absent == "nobody is here to confirm the write" &&
                asked.asks[0].refused == "the user wrote nothing" && asked.asks[0].shows.empty(),
            "a command that asks its yes tells its kind, and why the batch stops with no yes");
        law(asked.asks.size() == 1 && asked.asks[0].question == "write tools max-rounds to startup-config" &&
                read(conf) == before &&
                admin("write server hostname extra") == "% nothing goes after write server hostname: extra",
            "an MCP client keeps a key once the user says yes: " +
                (asked.asks.empty() ? asked.text : asked.asks[0].question));
        admin("no tools max-rounds");
        // an item kept whole: every key of it in one write, nothing else
        admin("set mcp url whole http://127.0.0.1:9/mcp\nset mcp key whole secret\nset tools max-rounds 7");
        const std::string item = admin("write mcp whole");
        const std::string held = read(conf);
        admin("no mcp url whole\nno mcp key whole");
        const std::string gone = admin("write mcp whole");
        law(item == "! copied mcp whole to startup-config" &&
                held.find("set mcp url whole http://127.0.0.1:9/mcp\n") != std::string::npos &&
                held.find("set mcp key whole secret\n") != std::string::npos &&
                held.find("max-rounds") == std::string::npos && gone == item && read(conf) == before,
            "write keeps an item whole, its keys in one write, every other line as it was: " + item + " / " + held);
        // an item named as a key of its module is kept as any other, and a
        // key that misses its name keeps nothing
        admin("set mcp url key http://127.0.0.1:9/mcp\nset mcp key key secret");
        const std::string named = admin("write mcp key");
        const std::string homed = read(conf);
        admin("no mcp url key\nno mcp key key");
        const std::string unnamed  = admin("write mcp key");
        const std::string nameless = admin("write mcp timeout");
        law(named == "! copied mcp key to startup-config" &&
                homed.find("set mcp url key http://127.0.0.1:9/mcp\n") != std::string::npos &&
                homed.find("set mcp key key secret\n") != std::string::npos && unnamed == named &&
                nameless.rfind("% ", 0) == 0 && read(conf) == before,
            "write keeps an item named as a key of its module, and nothing for a key that misses its name: " + named +
                " / " + homed + " / " + nameless);
        admin("no tools max-rounds");
        const words_t first = engine_suggest("write ");
        const words_t after = engine_suggest("write server ");
        const auto    has   = [](const words_t & all, const char * word) {
            return std::find(all.begin(), all.end(), word) != all.end();
        };
        law(has(first, "memory") && has(first, "erase") && has(first, "server") && has(after, "hostname") &&
                !has(after, "memory"),
            "write completes with memory, erase, or the words of a key");
    }
    {
        // a line of the startup-config that stays out leaves its tool no more
        // open than the user asked: the factory opens bash, the line closed it
        const std::string saved = read(conf);
        std::ofstream(conf, std::ios::binary) << saved << "set tools use bash closed\n";
        engine_start(configs.u8string(), "test");
        const std::string held = engine_get("tools use", "bash").value_or("");
        std::ofstream(conf, std::ios::binary) << saved;
        law(held == "never", "a tool whose line of the startup-config stays out is used never: " + held);
        // the line closes its tool where it stands among the lines of that
        // tool: after one that opens it, it closes it; before, it is opened
        std::ofstream(conf, std::ios::binary) << saved << "set tools use bash always\nset tools use bash closed\n";
        engine_start(configs.u8string(), "test");
        const std::string after = engine_get("tools use", "bash").value_or("");
        std::ofstream(conf, std::ios::binary) << saved << "set tools use bash closed\nset tools use bash ask\n";
        engine_start(configs.u8string(), "test");
        const std::string before = engine_get("tools use", "bash").value_or("");
        // however the line is broken, once it names the tool it sets
        std::string       broken;
        for (const char * line : { "set tools use bash \"never", "set tools use bash", "set tools use bash never more",
                                   "SET tools use bash off", "set tools use \"bash\" o\"ff" }) {
            std::ofstream(conf, std::ios::binary) << saved << line << "\n";
            engine_start(configs.u8string(), "test");
            if (engine_get("tools use", "bash").value_or("") != "never") {
                broken += std::string(broken.empty() ? "" : " / ") + line;
            }
        }
        std::ofstream(conf, std::ios::binary) << saved;
        law(broken.empty(), "a line that names the tool it sets closes it however it is broken: " + broken);
        law(after == "never" && before == "ask",
            "a line that stays out closes its tool over the lines before it, a line after it setting the tool "
            "again: " +
                after + " / " + before);
    }
    engine_start(configs.u8string(), "test");
    law(!shell("zsh") && !shell("powershell") && shell("bash"), "the boot reads the no lines back");
    law(admin("show diff running-config startup-config") == "! no difference",
        "the running configuration booted is the startup-config");

    law(admin("set shells command zsh \"zsh -s\"") == "+ set shells command zsh \"zsh -s\"",
        "a set gives back an item taken back");
    law(admin("show running-config") == "no shells command powershell\nset shells command zsh \"zsh -s\"",
        "a set replaces the no line");

    law(engine_run("erase running-config", ENGINE_ADMIN).asks.size() == 1 && !shell("powershell"),
        "an erase asks whoever sends it, the administrator too, nothing erased until they say yes");
    law(erased("running-config").find("+ set shells command powershell") != std::string::npos,
        "an erase of the running configuration brings the factory configuration back");
    law(shell("zsh") && shell("powershell"), "every item of the factory configuration is back");
    law(admin("show running-config") == "! every key is at its default", "nothing is taken back after an erase");

    std::ofstream(conf) << "no shells command nowhere\nno shells command pwsh\n";
    engine_start(configs.u8string(), "test");
    law(!shell("pwsh") && shell("zsh"), "the boot takes back what the startup-config names");
    law(admin("show running-config") == "no shells command pwsh", "a no line that takes back nothing stays out");

    // the guard: what an MCP client asks before it applies, by stored key, on
    // the factory configuration
    erased("running-config");
    const engine_typed erase_yes = {
        { "erase running-config", "true" }
    };
    const auto asks = [](const engine_result & r) {
        words_t out;
        for (const engine_ask & a : r.asks) {
            out.push_back(a.key + (a.kind == ENGINE_ASK_SECRET ? ": " : " yes: ") + a.question);
        }
        return join(out, "\n");
    };
    const auto use = [](const std::string & tool) {
        return engine_get("tools use", tool).value_or("");
    };
    law(asks(engine_run("set tools use client_config always", ENGINE_MCP)) ==
            "tools use client_config yes: set tools use client_config always",
        "an MCP client that opens a tool asks the user");
    law(use("client_config") == "ask", "a tool the user has not let stays closed");
    law(engine_run("set tools use client_config always", ENGINE_MCP,
                   engine_typed{
                       { "tools use client_config", "true" }
    })
                .text == "+ set tools use client_config always",
        "a tool the user lets opens");
    law(engine_run("set tools use client_config never", ENGINE_MCP).text ==
            "- set tools use client_config always\n+ set tools use client_config never",
        "an MCP client closes a tool without asking");
    law(admin("set tools use client_config always") ==
            "- set tools use client_config never\n+ set tools use client_config always",
        "the administrator opens a tool at once");
    admin("write");
    admin("set tools use client_config never");
    law(asks(engine_run("copy startup-config running-config", ENGINE_MCP)) ==
            "tools use client_config yes: set tools use client_config always",
        "a copy that opens a tool asks the user");
    law(asks(engine_run("no tools use client_config", ENGINE_MCP)) ==
            "tools use client_config yes: set tools use client_config ask",
        "a no that opens a tool asks the user");
    law(use("client_config") == "never", "nothing applies while the user has not let it");
    admin("set tools use bash ask");
    law(asks(engine_run("erase running-config", ENGINE_MCP, erase_yes)) ==
            "tools use bash yes: set tools use bash always\ntools use client_config yes: set tools use client_config "
            "ask",
        "an erase the user says yes to asks the user for each tool it opens, the factory setting them to always");
    law(use("bash") == "ask", "the erase applies nothing while the user has not let the tool");

    // the keys of the administrator: where a shell runs, the directory of the
    // server
    const std::string refused = "% shells command bash is the administrator's -> the startup-config or the console";
    const auto        mcp     = [](const std::string & lines, const engine_typed & typed = {}) {
        return engine_run(lines, ENGINE_MCP, typed).text;
    };
    const auto bash = [] {
        return engine_get("shells command", "bash").value_or("");
    };
    law(mcp("set shells command bash \"sh -s\"") == refused, "an MCP client sets no shell");
    law(mcp("no shells command bash") == refused, "an MCP client takes back no shell");
    law(mcp("no shells bash") == refused, "an MCP client drops no shell");
    law(mcp("set shells command fresh \"sh -s\"") ==
            "% shells command fresh is the administrator's -> the startup-config or the console",
        "an MCP client adds no shell");
    law(mcp("set server working-directory /") ==
            "% server working-directory is the administrator's -> the startup-config or the console",
        "an MCP client moves not the directory of the server");
    law(mcp("set files shell bash") == "% files shell is the administrator's -> the startup-config or the console",
        "an MCP client moves not where the tools on files act");
    law(mcp("set shells timeout bash 9") == "- set shells timeout bash 290\n+ set shells timeout bash 9",
        "an MCP client sets what is not the administrator's");
    admin("no shells timeout bash");
    law(admin("no shells command bash") == "- set shells command bash \"bash -s\"",
        "the administrator takes back a shell at once");
    admin("write");
    law(admin("set shells command bash \"bash -s\"") == "+ set shells command bash \"bash -s\"",
        "the administrator sets a shell at once");
    law(mcp("copy startup-config running-config") == refused, "a copy of an MCP client moves no shell");
    admin("copy startup-config running-config");
    law(mcp("erase running-config", erase_yes) == refused, "an erase of an MCP client moves no shell");
    law(bash().empty(), "nothing applies of a batch the administrator's keys refuse");
    const engine_typed erase_start = {
        { "erase startup-config", "true" }
    };
    const engine_typed save_yes = {
        { "copy running-config startup-config", "true" }
    };
    law(mcp("erase startup-config", erase_start) == refused,
        "an erase of the startup-config by an MCP client moves no shell of the next start");
    law(mcp("write", save_yes).find("copied") != std::string::npos,
        "a save by an MCP client that keeps the administrator's keys writes");
    admin("set shells command bash \"bash -s\"");
    law(mcp("write", save_yes) == refused, "a save by an MCP client moves no shell of the next start");
    law(read(conf).find("no shells command bash") != std::string::npos,
        "the startup-config keeps the administrator's keys");

    // the mask of a secret is no value: a line pasted back from
    // show running-config keeps the secret it masks
    admin("set server key sesame");
    law(admin("set server key <removed>") ==
            "% server key: \"<removed>\" masks a secret, it is not a value -> the line without a value asks the "
            "user",
        "the mask of a secret is no value");
    law(engine_get("server key") == std::optional<std::string>("<removed>") &&
            engine_run("show running-config | include key", ENGINE_ADMIN).text.find("server key is set") !=
                std::string::npos,
        "the secret the mask hides stays set");

    // the lines a host keeps of those a model or a user wrote
    law(engine_redact("set mcp key a") == "set mcp key a" &&
            engine_redact("set mcp key a sk-x\nshow mcp") == "set mcp key a <removed>\nshow mcp" &&
            engine_redact("set mcp url a http://a/mcp") == "set mcp url a http://a/mcp" &&
            engine_redact("set mcp key a \"sk") == "set mcp key a <removed>",
        "the lines kept hold no value of a secret they write, the line that asks for one kept as written, one that "
        "does not read cut where a value may open");

    // the words a line may be written with
    law(admin("set chat.model x") == "% unknown key \"chat.model\", did you mean chat model",
        "a key written with dots names the key with blanks");
    law(admin("set tools use nowhere always") == "% unknown tools \"nowhere\"",
        "a set names no item its sources do not serve");
    law(admin("set tools use client_confi always") == "% unknown tools \"client_confi\", did you mean client_config",
        "a set near an item served names it");
    law(extend_line("show ru", { "running-config" }) == "show running-config " &&
            extend_line("copy st", { "startup-config", "start-b" }) == "copy start" &&
            extend_line("set conversation title ", { "<string>" }) == "set conversation title ",
        "a line completes as far as the words that follow agree, a word in <> never typed");
    law(extend_line("set conversation title ", { "\xC3\x89tude", "\xC3\x8Atre" }) == "set conversation title ",
        "the start two words share ends on a whole character");
    const auto offers = [](const std::string & line, const std::string & word) {
        const words_t all = engine_suggest(line);
        return std::find(all.begin(), all.end(), word) != all.end();
    };
    admin("no tools use client_config");
    bool served = false;
    for (int i = 0; i < 100 && !served; i++) {
        served = offers("set tools use ", "client_config");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    law(served && !offers("no tools use ", "client_config"),
        "no completes with the items set, set with the items served too");
    law(admin("show running-config all").find("! KiSS") != std::string::npos,
        "show running-config all lists the items of a module by source, as show <module> does");
    {
        const std::vector<engine_module> & modules = schema_modules();
        law(std::is_sorted(modules.begin(), modules.end(),
                           [](const engine_module & x, const engine_module & y) { return x.name < y.name; }),
            "the modules stand by name, whatever order their files register in");
    }
    const json_doc left = json_read("{\"lines\":\"set chat system-prompt gone\"}");
    law(!tools_config(yyjson_doc_get_root(left.get()), {}, "", [] { return false; }).ok &&
            admin("show chat system-prompt").find("gone") == std::string::npos,
        "a batch whose sender left while its sources answered applies nothing");

    // a url is http or https with a host, kept without the slashes it ends
    // on
    law(admin("set proxies url far ftp://far.example") == "% proxies url: \"ftp://far.example\" is not http or https",
        "a url of another scheme is refused");
    law(admin("set proxies url far far.example/mcp") == "% proxies url: \"far.example/mcp\" is not a URL" &&
            admin("set proxies url far https:///mcp") == "% proxies url: \"https:///mcp\" is not a URL" &&
            admin("set proxies url far HTTPS://far.example") ==
                "% proxies url: \"HTTPS://far.example\" is not http or https",
        "a url without a scheme or a host is refused");
    law(admin("set proxies url far https://far.example/mcp//") == "+ set proxies url far https://far.example/mcp",
        "a url is kept without the slashes it ends on");
    admin("no proxies far");

    // the headers of a server are Name: value pairs, a name a token of HTTP
    law(admin("set proxies url far https://far.example/mcp\nset proxies headers far \"a name: 1\"") ==
                "% proxies: proxies headers far: \"a name: 1\" is not Name: value\n% nothing applied" &&
            admin("set proxies url far https://far.example/mcp\nset proxies headers far \"X-One:\"") ==
                "% proxies: proxies headers far: \"X-One\" is not Name: value\n% nothing applied" &&
            admin("set proxies url far https://far.example/mcp\nset proxies headers far \"X-One: 1; X-Two: 2\"")
                    .find("+ set proxies headers far") == 0,
        "a header takes a name that is a token and a value");
    admin("no proxies far");

    // a secret written without its value is asked of whoever sends it, the
    // administrator too
    const engine_result typing = engine_run("set server key", ENGINE_ADMIN);
    law(typing.asks.size() == 1 && typing.asks[0].key == "server key" && typing.asks[0].kind == ENGINE_ASK_SECRET,
        "a secret left out is asked of the administrator too");
    law(engine_run("set server key", ENGINE_ADMIN,
                   engine_typed{
                       { "server key", "sesame-typed" }
    })
                .text.find("the user typed server key") != std::string::npos,
        "a secret the administrator typed enters");
    admin("set server key sesame");

    // the configurations kept: each under its name, a file of the folder, the
    // startup-config one of them
    const auto saves = [&] {
        words_t names;
        for (const std::string & l : split(admin("show saves"), '\n')) {
            names.push_back(l.substr(0, l.find(' ', 2)));
        }
        return join(names, " ");
    };
    law(saves() == "! startup-config", "show saves lists the startup-config, a configuration kept as another");
    admin("set shells timeout bash 9");
    law(admin("copy running-config lab") == "! copied running-config to lab", "a copy to a name makes a save");
    const fs::path lab = configs / "lab.conf";
    std::ofstream(root / "other.conf") << "set shells timeout bash 7\n";
    std::ofstream(configs / "notes.txt") << "nothing of a configuration\n";
    law(read(lab).find("set shells timeout bash 9\n") != std::string::npos,
        "a save is a file of the folder, by its name");
    law(saves() == "! startup-config ! lab" && admin("show saves").find("! lab 2") != std::string::npos,
        "show saves lists each by its name and its date, oldest first, a file of another kind or place being none");
    law(admin("show saves lab").find("set shells timeout bash 9") != std::string::npos,
        "show saves reads one save by its name");
    admin("no shells timeout bash");
    law(admin("show diff lab running-config") == "- set shells timeout bash 9\n+ set shells timeout bash 290",
        "show diff compares a save");
    law(admin("copy lab running-config") == "- set shells timeout bash 290\n+ set shells timeout bash 9",
        "a copy from a save replaces the running configuration");
    law(admin("copy la startup-config") == "! copied lab to startup-config" && read(conf) == read(lab),
        "a save copies to the startup-config, a prefix naming its source");
    law(admin("copy running-config ../out") == "% \"../out\" is not a save name" &&
            admin("copy running-config sub/out") == "% \"sub/out\" is not a save name" &&
            !fs::exists(root / "out.conf") && !fs::exists(configs / "sub"),
        "a save names a file of the folder and no other");
    law(asks(engine_run("copy running-config lab", ENGINE_MCP)) ==
            "copy running-config lab yes: copy running-config to lab, replacing it",
        "an MCP client that replaces a save asks the user");
    law(asks(engine_run("erase lab", ENGINE_MCP)) == "erase lab yes: erase lab",
        "an MCP client that erases a save asks the user");
    law(erased("lab") == "! erased lab" && !fs::exists(lab) && saves() == "! startup-config",
        "an erase of a save removes its file");
    law(erased("startup-config").find("! erased startup-config") == 0 && !fs::exists(conf) &&
            admin("show saves") == "! nothing saved yet",
        "the startup-config goes as a save does, nothing kept then");

    fs::remove_all(root);
    const int code = laws_told();
    quit_all();
    return code;
}
