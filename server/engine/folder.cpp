// folder.cpp: the folder of the configurations as the server keeps it: a
// directory, a file <name>.conf each

#include "engine/folder.h"

#include "engine/text.h"
#include "lib/file.h"
#include "lib/utf8.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

// what ends the name of the file of a configuration
static const char * const EXTENSION = ".conf";

static fs::path g_folder;

void folder_open(const std::string & path) {
    g_folder = fs::u8path(path);
}

static fs::path file_of(const std::string & name) {
    return g_folder / fs::u8path(name + EXTENSION);
}

std::string folder_read(const std::string & name, bool & found) {
    found    = false;
    FILE * f = utf8_fopen(file_of(name).u8string().c_str(), "rb");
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

// through a file beside it renamed over it, so a failure never leaves half a
// file
void folder_write(const std::string & name, const std::string & text) {
    const fs::path    file = file_of(name);
    const std::string why  = file_replace(file, text);
    if (!why.empty()) {
        fail(file.u8string() + ": " + why);
    }
}

void folder_erase(const std::string & name) {
    const fs::path  file = file_of(name);
    std::error_code ec;
    fs::remove(file, ec);
    if (ec) {
        fail("cannot erase " + file.u8string() + ": " + ec.message());
    }
}

std::vector<folder_entry> folder_list() {
    std::vector<folder_entry> out;
    std::error_code           ec;
    for (const fs::directory_entry & e : fs::directory_iterator(g_folder, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension().u8string() != EXTENSION) {
            continue;
        }
        // the clock of the files read as the one of the machine
        const auto written = e.last_write_time(ec);
        const auto at      = std::chrono::system_clock::now() + (written - fs::file_time_type::clock::now());
        out.push_back(
            { e.path().stem().u8string(),
              (double) std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count() });
    }
    return out;
}
