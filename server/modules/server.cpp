// server.cpp: the server module: where the server listens, its hostname,
// which its tools carry, the key a client sends, the working directory of the
// tools, how much the log says and how much of it show logging keeps

#include "engine/engine.h"
#include "engine/parse.h"
#include "lib/listener.h"
#include "lib/log-server.h"
#include "lib/tools.h"

#include <filesystem>
#include <system_error>

#if defined(_WIN32)
#    define WIN32_LEAN_AND_MEAN
#    define NOMINMAX
#    include <windows.h>
#else
#    include <unistd.h>
#endif

// the host name of the machine, lowercased, cut at its first dot, every
// character outside [a-z0-9] made _, which every model API takes in a tool name
static std::string host_name() {
    char buf[256] = { 0 };
#if defined(_WIN32)
    DWORD size = sizeof(buf);
    GetComputerNameA(buf, &size);
#else
    gethostname(buf, sizeof(buf) - 1);
#endif
    std::string name;
    for (const char * p = buf; *p && *p != '.'; p++) {
        const char c = (char) tolower((unsigned char) *p);
        name += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '_';
    }
    return name;
}

// the directory the server starts in
static std::string start_directory() {
    return std::filesystem::current_path().u8string();
}

static std::string validate(const engine_reader & config) {
    const std::string name = config.get("server hostname").value_or("");
    if (!plain_word(name, "_")) {
        return "server hostname \"" + name + "\" takes a-z, 0-9 and _ only, as a tool name does";
    }
    for (const tool & t : tools_list(config)) {
        if (tools_served(name, t).size() > TOOL_NAME_MAX) {
            return "server hostname \"" + name + "\" makes " + tools_served(name, t) + " longer than " +
                   std::to_string(TOOL_NAME_MAX);
        }
    }
    const auto proxy = config.get("server log-proxy");
    if (proxy && !listener_ip(*proxy)) {
        return "server log-proxy takes one IPv4 or IPv6 address";
    }
    const auto host = config.get("server listen-address");
    const auto port = config.get("server listen-port");
    if (!host || !port) {
        return "server listen-address or server listen-port is not set";
    }
    if (!listener_loopback(*host) && !config.get("server key")) {
        return "listening on " + *host + " needs a key -> set server key";
    }
    const std::string cwd = config.get("server working-directory").value_or("");
    std::error_code   ec;
    if (!std::filesystem::is_directory(std::filesystem::u8path(cwd), ec)) {
        return "server working-directory " + cwd + " is not a directory";
    }
    return "";
}

static void apply(const engine_reader & config) {
    const std::string level = config.get("server log-level").value_or("");
    for (int l = LOG_ERROR; l <= LOG_DEBUG; l++) {
        if (level == LOG_LEVELS[l]) {
            log_level_set((log_level) l);
        }
    }
    log_buffer_set((size_t) std::stoull(*config.get("server log-buffer")));
}

// the listener moves to the address before the batch applies, or the batch
// stays out
static std::string prepare(const engine_reader & config) {
    return listener_prepare(*config.get("server listen-address"), std::stoi(*config.get("server listen-port")));
}

static engine_module make_server() {
    engine_key address("listen-address", ENGINE_STRING);
    address.reset = "127.0.0.1";

    engine_key port("listen-port", ENGINE_NUMBER);
    port.min     = 1;
    port.max     = 65535;
    port.integer = true;
    port.reset   = "8089";

    engine_key hostname("hostname", ENGINE_STRING);
    hostname.reset = host_name();

    // the directory a relative path of a shell command line reads on the host,
    // a volume it mounts, a key it names, is the administrator's
    engine_key cwd("working-directory", ENGINE_STRING);
    cwd.reset = start_directory();
    cwd.admin = true;

    engine_key key("key", ENGINE_SECRET);

    engine_key proxy("log-proxy", ENGINE_STRING);
    proxy.admin = true;

    engine_key level("log-level", ENGINE_ENUM);
    level.values = { std::begin(LOG_LEVELS), std::end(LOG_LEVELS) };
    level.reset  = LOG_LEVELS[LOG_DEBUG];

    // the bytes of the last lines of the log show logging keeps, 0 none
    engine_key buffer("log-buffer", ENGINE_NUMBER);
    buffer.min     = 0;
    buffer.integer = true;
    buffer.reset   = "65536";

    address.help   = "the address it listens on: 127.0.0.1 for this machine only, 0.0.0.0 for the whole network";
    address.takes  = "address";
    port.help      = "the port it listens on";
    hostname.help  = "its name, which the model sees in the description of its tools";
    hostname.takes = "word";
    key.help       = "the key clients must send, required to listen on the network";
    cwd.help       = "the folder its tools start in";
    cwd.takes      = "path";
    level.help     = "how detailed the log is";
    buffer.help    = "how much of the log show logging keeps";
    buffer.takes   = "bytes";
    proxy.help =
        "the address of the reverse proxy in front of it, so the log shows the real address of clients (X-Real-IP)";
    proxy.takes       = "ip";
    hostname.measured = true;
    cwd.measured      = true;

    engine_module m;
    m.name     = "server";
    m.help     = "the settings of this server";
    m.keys     = { address, port, hostname, key, cwd, level, buffer, proxy };
    m.more     = "To stop the server, type exit or quit on its console.";
    m.example  = R"(set server hostname lab
! open it to the network: set a key first, KiSS asks the user for it
set server key
set server listen-address 0.0.0.0)";
    m.validate = validate;
    m.prepare  = prepare;
    m.apply    = apply;
    return m;
}

ENGINE_MODULE(make_server);
