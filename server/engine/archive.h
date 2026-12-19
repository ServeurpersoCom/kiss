#pragma once
// archive.h: the configurations kept under a name, the startup-config one of
// them, each a text of the folder its host gives the engine

#include "engine/values.h"

#include <string>
#include <vector>

// a configuration kept: its name and when it was written, in milliseconds
// since the epoch
struct archive_save {
    std::string name;
    double      date;
};

// whether a word may name a configuration kept: letters, digits, and - _ .
// past the first, so it names one thing of the folder and nothing outside it
bool archive_names(const std::string & name);

// the configurations kept, oldest first
std::vector<archive_save> archive_saves();

// the text of a configuration kept, found false when none has that name
std::string archive_read(const std::string & config, bool & found);

// a configuration kept whole under its name
void archive_write(const std::string & config, const layer & l);

// a configuration kept gone
void archive_erase(const std::string & config);
