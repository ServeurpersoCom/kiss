// host.cpp: the folder of the configurations of the engine as the page hosts
// it: nothing reaches a file, the page stores what a batch leaves here

#include "host.h"

#include "engine/engine.h"
#include "engine/folder.h"
#include "engine/text.h"
#include "lib/log.h"
#include "lib/models.h"
#include "lib/tools.h"

#include <algorithm>
#include <cstring>

static std::map<std::string, host_kept> g_kept;
static host_taken                       g_taken;

void host_give(const std::map<std::string, host_kept> & kept) {
    g_kept = kept;
}

host_taken host_take() {
    host_taken taken;
    std::swap(taken, g_taken);
    return taken;
}

// The page prints locally. A detached turn never sends its log to a server.
__attribute__((import_module("page"), import_name("log"))) void page_log(int          level,
                                                                         const char * module,
                                                                         size_t       length,
                                                                         const char * text,
                                                                         size_t       size);

bool log_enabled(log_level) {
    return true;
}

void log_output(log_level level, const char * module, const std::string & line) {
    page_log(level, module, std::strlen(module), line.data(), line.size());
}

// the folder of the configurations is what the page keeps, under no path
void folder_open(const std::string &) {}

std::string folder_read(const std::string & name, bool & found) {
    const auto it = g_kept.find(name);
    found         = it != g_kept.end();
    return found ? it->second.text : "";
}

// what a batch writes keeps the date the page gives it once stored
void folder_write(const std::string & name, const std::string & text) {
    g_kept[name].text     = text;
    g_taken.written[name] = text;
    g_taken.erased.erase(std::remove(g_taken.erased.begin(), g_taken.erased.end(), name), g_taken.erased.end());
}

void folder_erase(const std::string & name) {
    g_kept.erase(name);
    g_taken.written.erase(name);
    g_taken.erased.push_back(name);
}

std::vector<folder_entry> folder_list() {
    std::vector<folder_entry> out;
    for (const auto & kv : g_kept) {
        out.push_back({ kv.first, kv.second.date });
    }
    return out;
}

std::vector<engine_group> host_sourced(const engine_reader &, const std::string &) {
    return {};
}

// the modules the page has in common with the server ask their items of it
static const bool g_hosted =
    engine_source("models", host_sourced, models_known) && engine_source("tools", host_sourced, tools_known);
