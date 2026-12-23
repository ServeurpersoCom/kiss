// store.cpp: the files of the conversations of the server: read once, then
// written and removed as the library owes them, one writer at a time, so a
// file always ends on the last state taken

#include "lib/store.h"

#include "lib/file.h"
#include "lib/library.h"
#include "lib/log.h"

#include <filesystem>
#include <map>
#include <mutex>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;

static const char * const EXTENSION = ".json";

static fs::path                           g_dir;
// one writer at a time
static std::mutex                         g_writing;
// why the disk refused the file of a conversation last, by id, under g_writing
static std::map<std::string, std::string> g_refused;

// the conversation of a file, its id the name of the file
static conversation read(const fs::path & path) {
    std::string       text;
    const std::string why = file_load(path, SIZE_MAX, text);
    if (!why.empty()) {
        throw std::runtime_error(why);
    }
    std::vector<conversation> found = conversation_parse(text);
    if (found.size() != 1) {
        throw std::runtime_error("file.conversations: not one conversation");
    }
    if (found[0].id != path.stem().u8string()) {
        throw std::runtime_error("file.conversations[0].id: not the name of its file");
    }
    return std::move(found[0]);
}

void store_open(const std::string & dir) {
    g_dir = fs::u8path(dir);
    std::vector<conversation> found;
    std::error_code           ec;
    for (const fs::directory_entry & e : fs::directory_iterator(g_dir, ec)) {
        if (e.path().extension() != EXTENSION) {
            continue;
        }
        try {
            found.push_back(read(e.path()));
        } catch (const std::runtime_error & err) {
            log_error("Library", "Skipped %s why=%s", e.path().filename().u8string().c_str(), err.what());
        }
    }
    const size_t n = found.size();
    library_load(std::move(found));
    log_info("Library", "%zu %s in %s", n, n == 1 ? "conversation" : "conversations", dir.c_str());
}

void store_keep() {
    std::lock_guard<std::mutex> lock(g_writing);
    for (const library_file & f : library_owed(true)) {
        const log_scope scope({ {}, f.id });
        const fs::path  path = g_dir / fs::u8path(f.id + EXTENSION);
        std::string     why;
        std::error_code ec;
        if (f.text) {
            why = f.gains ? file_append(path, *f.text) : file_replace(path, *f.text);
        } else {
            fs::remove(path, ec);
            why = ec ? "cannot erase: " + ec.message() : "";
        }
        library_written(f.id, why);
        // told once, as an erase the disk refuses is tried again at every tick
        if (why.empty()) {
            log_debug("Library", "%s bytes=%zu",
                      !f.text ? "Removed" :
                      f.gains ? "Appended" :
                                "Stored",
                      f.text ? f.text->size() : 0);
            g_refused.erase(f.id);
        } else if (g_refused[f.id] != why) {
            g_refused[f.id] = why;
            log_error("Library", "Could not write %s why=%s", path.u8string().c_str(), why.c_str());
        }
    }
}
