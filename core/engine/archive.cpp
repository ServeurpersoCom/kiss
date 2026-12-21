// archive.cpp: the configurations kept under a name

#include "engine/archive.h"

#include "engine/folder.h"
#include "engine/text.h"

#include <algorithm>

bool archive_names(const std::string & name) {
    if (name.empty() || !isalnum((unsigned char) name[0])) {
        return false;
    }
    return std::all_of(name.begin(), name.end(),
                       [](char c) { return isalnum((unsigned char) c) || c == '-' || c == '_' || c == '.'; });
}

// the name of a configuration kept, or why it is none
static const std::string & named(const std::string & config) {
    if (!archive_names(config)) {
        fail("\"" + config + "\" is not a save name");
    }
    return config;
}

std::vector<archive_save> archive_saves() {
    std::vector<archive_save> out;
    for (const folder_entry & e : folder_list()) {
        if (archive_names(e.name)) {
            out.push_back({ e.name, e.date });
        }
    }
    std::sort(out.begin(), out.end(), [](const archive_save & a, const archive_save & b) {
        return a.date != b.date ? a.date < b.date : a.name < b.name;
    });
    return out;
}

std::string archive_read(const std::string & config, bool & found) {
    return folder_read(named(config), found);
}

void archive_write(const std::string & config, const layer & l) {
    folder_write(named(config), join(layer_lines(l, true), "\n") + "\n");
}

void archive_erase(const std::string & config) {
    folder_erase(named(config));
}
