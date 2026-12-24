// main.cpp: the KiSS server: one binary per machine that serves the page, its
// site configuration and the MCP of the machine
//
// The server starts on its startup configuration over the defaults it embeds,
// reads its conversations, serves its site configuration to the page, then
// listens; a terminal it runs in the foreground of opens the console, anything
// else runs it as a daemon. Its files are configs, the folder of its
// configurations, client.conf and conversations of the directory it starts
// in, or the path an option gives.

#include "engine/engine.h"
#include "lib/agent.h"
#include "lib/console.h"
#include "lib/http.h"
#include "lib/library.h"
#include "lib/listener.h"
#include "lib/log.h"
#include "lib/prompts.h"
#include "lib/quit.h"
#include "lib/store.h"
#include "lib/utf8.h"
#include "server/server.conf.hpp"
#include "version.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

// where a server kept its startup-config before it kept a folder
static const char * const FORMER_STARTUP = "server.conf";

// how long the writer of the files waits for the library to owe one, before
// it looks whether the process ends
static const int STORE_TICK_MS = 100;

// how often the schedule is looked at, a message being due to the minute
static const std::chrono::seconds SCHEDULE_TICK{ 1 };

static void print_usage(const char * prog) {
    fprintf(stderr, "KiSS %s\n\n", KISS_VERSION);
    fprintf(stderr,
            "Usage: %s [options]\n"
            "\n"
            "Files:\n"
            "  --configs <dir>        Folder of the configurations the server keeps, a\n"
            "                         <name>.conf each, startup-config.conf the one it starts on\n"
            "                         (default: ./configs)\n"
            "  --client-conf <file>   Site configuration the page reads at /client.conf\n"
            "                         (default: ./client.conf, else the one it embeds)\n"
            "  --conversations <dir>  Directory holding the conversations, an <id>.json each\n"
            "                         (default: ./conversations)\n"
            "\n"
            "Everything else is configuration: show running-config all lists it on the\n"
            "console, set changes it live, write saves it to the startup configuration.\n",
            prog);
}

static void on_signal(int) {
    listener_stop();
}

int main(int argc, char ** argv) {
    utf8_init(&argc, &argv);

    std::string configs       = "configs";
    std::string site          = "client.conf";
    std::string conversations = "conversations";

    for (int i = 1; i < argc; i++) {
        const std::string arg       = argv[i];
        const bool        has_value = i + 1 < argc;

        if (arg == "--configs" && has_value) {
            configs = argv[++i];
        } else if (arg == "--client-conf" && has_value) {
            site = argv[++i];
        } else if (arg == "--conversations" && has_value) {
            conversations = argv[++i];
        } else {
            print_usage(argv[0]);
            return 1;
        }
    }

    log_info("Server", "%s, %s", ENGINE_SYSTEM, engine_component("", KISS_VERSION).c_str());

    const std::string missing = prompts_check();
    if (!missing.empty()) {
        log_error("Server", "%s", missing.c_str());
        return 1;
    }

    const std::string refused =
        engine_factory(std::string(reinterpret_cast<const char *>(server_server_conf), server_server_conf_len));
    if (!refused.empty()) {
        log_error("Server", "The factory configuration refuses:\n%s", refused.c_str());
        return 1;
    }
    // the startup-config of a server before it kept a folder of configurations
    if (!std::filesystem::exists(std::filesystem::u8path(configs)) && std::filesystem::exists(FORMER_STARTUP)) {
        log_error("Server", "%s is now %s/startup-config.conf: move it there", FORMER_STARTUP, configs.c_str());
        return 1;
    }
    http_open(site);
    for (const std::string & s : engine_start(configs, KISS_VERSION)) {
        log_error("Engine", "%s skips %s", STARTUP_CONFIG, s.c_str());
    }
    engine_erasing(agent_erase);
    store_open(conversations);
    // the files follow the library as a page does, written as it owes them
    quit_thread([] {
        while (!quit_ending()) {
            if (library_owing(STORE_TICK_MS)) {
                store_keep();
            }
        }
    });

    agent_missed();
    quit_thread([] {
        while (!quit_ending()) {
            agent_due();
            std::this_thread::sleep_for(SCHEDULE_TICK);
        }
    });

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
#if !defined(_WIN32)
    // a script that closes its stdin early fails the write, not the server
    signal(SIGPIPE, SIG_IGN);
#endif

    console_start();
    const bool listened = listener_run();
    quit_all();
    store_keep();
    log_info("Server", "Stopped");
    return listened ? 0 : 1;
}
