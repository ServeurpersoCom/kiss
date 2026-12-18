// host.cpp: the archive and the library of the engine as the page hosts them:
// nothing reaches a file, the page stores what a batch leaves here

#include "host.h"

#include "engine/archive.h"
#include "engine/engine.h"
#include "engine/text.h"
#include "lib/library.h"
#include "lib/log.h"

#include <algorithm>

static std::map<std::string, host_kept> g_kept;
static std::vector<conversation>        g_conversations;
static host_taken                       g_taken;

void host_give(const std::map<std::string, host_kept> & kept, const std::vector<conversation> & conversations) {
    g_kept          = kept;
    g_conversations = conversations;
}

host_taken host_take() {
    host_taken taken;
    std::swap(taken, g_taken);
    return taken;
}

// the engine logs to a console the page has none of
void log_info(const char *, const char *, ...) {}

void log_error(const char *, const char *, ...) {}

// the page keeps its configurations under no path
void archive_open(const std::string &) {}

const std::string & archive_path() {
    static const std::string none;
    return none;
}

// the name of a save as the page takes it: letters, digits, and _ . : / -
// past the first, a key of its storage and no file
bool archive_names(const std::string & name) {
    if (name.empty() || !isalnum((unsigned char) name[0])) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char c) {
        return isalnum((unsigned char) c) || c == '_' || c == '.' || c == ':' || c == '/' || c == '-';
    });
}

std::vector<archive_save> archive_saves() {
    std::vector<archive_save> out;
    for (const auto & kv : g_kept) {
        if (kv.first != STARTUP_CONFIG) {
            out.push_back({ kv.first, kv.second.date });
        }
    }
    std::sort(out.begin(), out.end(), [](const archive_save & a, const archive_save & b) {
        return a.date != b.date ? a.date < b.date : a.name < b.name;
    });
    return out;
}

std::string archive_read(const std::string & config, bool & found) {
    const auto it = g_kept.find(config);
    found         = it != g_kept.end();
    return found ? it->second.text : "";
}

// a configuration written keeps the date the page gives it once stored
void archive_write(const std::string & config, const layer & l) {
    const std::string text  = join(layer_lines(l, true), "\n") + "\n";
    g_kept[config].text     = text;
    g_taken.written[config] = text;
    g_taken.erased.erase(std::remove(g_taken.erased.begin(), g_taken.erased.end(), config), g_taken.erased.end());
}

void archive_erase(const std::string & config) {
    g_kept.erase(config);
    g_taken.written.erase(config);
    g_taken.erased.push_back(config);
}

void library_each(const std::function<void(const conversation &)> & read) {
    for (const conversation & c : g_conversations) {
        read(c);
    }
}

void library_remove(const words_t & ids) {
    for (const std::string & id : ids) {
        g_conversations.erase(std::remove_if(g_conversations.begin(), g_conversations.end(),
                                             [&](const conversation & c) { return c.id == id; }),
                              g_conversations.end());
        g_taken.forgotten.push_back(id);
    }
}

// the sources of the modules are those of the page: it answers them between
// two attempts of a batch, so none is ever asked from here
static std::vector<engine_group> hosted(const engine_reader &) {
    return {};
}

static const bool g_hosted = engine_source("models", hosted) && engine_source("tools", hosted);
