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
// one writer at a time, and why the last write of a conversation failed
static std::mutex                         g_writing;
static std::map<std::string, std::string> g_failed;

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
            log_error("Library", "%s skipped: %s", e.path().u8string().c_str(), err.what());
        }
    }
    const size_t n = found.size();
    library_load(std::move(found));
    log_info("Library", "%zu %s in %s", n, n == 1 ? "conversation" : "conversations", dir.c_str());
}

// every file owed, written or removed, under the lock of the writer
static void keep(const words_t & secrets) {
    for (const library_file & f : library_owed(secrets)) {
        const fs::path  path = g_dir / fs::u8path(f.id + EXTENSION);
        std::string     why;
        std::error_code ec;
        if (f.text) {
            why = file_replace(path, *f.text);
        } else {
            fs::remove(path, ec);
            why = ec ? "cannot erase: " + ec.message() : "";
        }
        if (why.empty()) {
            g_failed.erase(f.id);
            continue;
        }
        log_error("Library", "%s: %s", path.u8string().c_str(), why.c_str());
        g_failed[f.id] = why;
    }
}

void store_keep(const words_t & secrets) {
    std::lock_guard<std::mutex> lock(g_writing);
    keep(secrets);
}

std::string store_kept(const std::string & id, const words_t & secrets) {
    std::lock_guard<std::mutex> lock(g_writing);
    keep(secrets);
    const auto failed = g_failed.find(id);
    return failed == g_failed.end() ? "" : failed->second;
}
