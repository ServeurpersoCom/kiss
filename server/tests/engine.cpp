// engine.cpp: the laws of the engine as the server hosts it, run as the build
// ends: its configurations are files of one folder, which the next start
// reads back; where commands and the tools on files run is the
// administrator's, no line of an MCP client moving it, now or for the next
// start; completion offers what the sources served last; a batch whose
// sender left while its sources answered applies nothing

#include "engine/engine.h"

#include "engine/complete.h"
#include "engine/help.h"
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

// docs/CLI.md, written again by each build from what the CLI tells of itself:
// its titles, and between two of them its lines as they are
static void reference(const std::string & told) {
    std::string out =
        "<!-- written by the build from help all, never by hand -->\n\n# The CLI of KiSS\n\n"
        "What the server answers to `help all`. [CLI-PAGE.md](CLI-PAGE.md) tells what the page adds.\n";
    std::string lines;
    const auto  close = [&] {
        out += trim(lines).empty() ? "" : "\n```\n" + trim(lines) + "\n```\n";
        lines.clear();
    };
    for (const std::string & l : split(told, '\n')) {
        if (starts_with(l, "# ") || starts_with(l, "## ")) {
            close();
            out += "\n#" + l + "\n";
        } else {
            lines += l + "\n";
        }
    }
    close();
    std::ofstream(CLI, std::ios::binary) << out;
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

    law(help_missing().empty(), "everything tells what it is: " + join(help_missing(), ", "));
    reference(admin("help all"));

    // each line of its examples still reads, but those that ask the network
    {
        std::string old;
        bool        example = false;
        for (const std::string & l : split(admin("help all"), '\n')) {
            example = l == "Example:" || (example && !l.empty());
            if (!example || l == "Example:" || l[0] == '!' || l == "scan") {
                continue;
            }
            const std::string said = admin(l);
            old += said.find("% unknown key") == 0 || said.find("% unknown word") == 0 ||
                           said.find("% unknown command") == 0 || said.find("% nothing goes") == 0 ?
                       l + "\n" :
                       "";
        }
        law(old.empty(), "every example of the help reads: " + old);
        erased("lab");
        erased("startup-config");
        engine_start(configs.u8string(), "test");
    }

    // what the running configuration sets goes, then what the factory
    // configuration holds
    admin("no shells command zsh");
    admin("no shells command zsh");
    admin("no shells powershell");
    admin("write");
    law(read(conf) == "no shells command powershell\nno shells command zsh\n",
        "the startup-config is a file of the folder, a line per change: " + read(conf));
    engine_start(configs.u8string(), "test");
    law(!shell("zsh") && !shell("powershell") && shell("bash"), "the next start reads it back");

    erased("running-config");
    const engine_typed erase_yes = {
        { "erase running-config", "true" }
    };

    law(shell("zsh") && shell("powershell"),
        "an erase of the running configuration brings back every shell of the factory configuration");

    // the keys of the administrator: where a shell runs, the directory of the
    // server
    const std::string refused = "% shells command bash is the administrator's -> the startup-config or the console";
    const auto        mcp     = [](const std::string & lines, const engine_typed & typed = {}) {
        return engine_run(lines, ENGINE_LLM, typed).text;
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

    // the key of the server: the user types it for an MCP client, the
    // administrator alone takes it back
    const engine_typed typed_key = {
        { "server key", "typed" }
    };
    law(mcp("set server key", typed_key).find("+ ! server key is set") != std::string::npos &&
            mcp("no server key") ==
                "% server key is removed by the administrator -> the startup-config or the console" &&
            engine_get("server key") && admin("no server key") == "- ! server key is set",
        "an MCP client has the user type the key of the server and never takes it back");

    // completion asks the sources in the background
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
    const json_doc left = json_read("{\"lines\":\"set system-prompt gone\"}");
    law(!tools_config(yyjson_doc_get_root(left.get()), {}, "", [] { return false; }).ok &&
            admin("show system-prompt").find("gone") == std::string::npos,
        "a batch whose sender left while its sources answered applies nothing");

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
    law(admin("copy la startup-config") == "! copied lab to startup-config" && read(conf) == read(lab),
        "a save copies to the startup-config, a prefix naming its source");
    law(admin("copy running-config ../out") == "% \"../out\" is not a save name" &&
            admin("copy running-config sub/out") == "% \"sub/out\" is not a save name" &&
            !fs::exists(root / "out.conf") && !fs::exists(configs / "sub"),
        "a save names a file of the folder and no other");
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
