// archive.cpp: the configurations the server keeps as files

#include "engine/archive.h"

#include "engine/text.h"
#include "lib/file.h"
#include "lib/utf8.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

// what ends the name of the file of a configuration
static const char * const EXTENSION = ".conf";
// the folder of the saves, beside server.conf: a folder of their own, as the
// one of server.conf may hold other files that end the same, client.conf or
// those of /etc
static const char * const SAVES     = "saves";

static std::string g_path;

void archive_open(const std::string & path) {
    g_path = path;
}

const std::string & archive_path() {
    return g_path;
}

static fs::path startup_file() {
    return fs::u8path(g_path);
}

bool archive_names(const std::string & name) {
    if (name.empty() || !isalnum((unsigned char) name[0])) {
        return false;
    }
    return std::all_of(name.begin(), name.end(),
                       [](char c) { return isalnum((unsigned char) c) || c == '-' || c == '_' || c == '.'; });
}

static fs::path saves_folder() {
    return startup_file().parent_path() / SAVES;
}

// the file of a configuration: server.conf, or the one of a save
static fs::path file_of(const std::string & config) {
    if (config == STARTUP_CONFIG) {
        return startup_file();
    }
    if (!archive_names(config)) {
        fail("\"" + config + "\" is not a save name");
    }
    return saves_folder() / fs::u8path(config + EXTENSION);
}

std::vector<archive_save> archive_saves() {
    std::vector<archive_save> out;
    std::error_code           ec;
    for (const fs::directory_entry & e : fs::directory_iterator(saves_folder(), ec)) {
        const std::string name = e.path().stem().u8string();
        if (!e.is_regular_file(ec) || e.path().extension().u8string() != EXTENSION || !archive_names(name)) {
            continue;
        }
        // the clock of the files read as the one of the machine
        const auto written = e.last_write_time(ec);
        const auto at      = std::chrono::system_clock::now() + (written - fs::file_time_type::clock::now());
        out.push_back(
            { name, (double) std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count() });
    }
    std::sort(out.begin(), out.end(), [](const archive_save & a, const archive_save & b) {
        return a.date != b.date ? a.date < b.date : a.name < b.name;
    });
    return out;
}

std::string archive_read(const std::string & config, bool & found) {
    found    = false;
    FILE * f = utf8_fopen(file_of(config).u8string().c_str(), "rb");
    if (!f) {
        return "";
    }
    found = true;
    std::string text;
    char        buf[4096];
    size_t      n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        text.append(buf, n);
    }
    fclose(f);
    return text;
}

void archive_write(const std::string & config, const layer & l) {
    const fs::path    file = file_of(config);
    const std::string why  = file_replace(file, join(layer_lines(l, true), "\n") + "\n");
    if (!why.empty()) {
        fail(file.u8string() + ": " + why);
    }
}

void archive_erase(const std::string & config) {
    const fs::path  file = file_of(config);
    std::error_code ec;
    fs::remove(file, ec);
    if (ec) {
        fail("cannot erase " + file.u8string() + ": " + ec.message());
    }
}
