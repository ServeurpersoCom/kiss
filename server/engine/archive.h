#pragma once
// archive.h: the configurations the server keeps as files: the startup-config,
// server.conf, and the saves, each <name>.conf of the folder saves beside it

#include "engine/values.h"

#include <string>
#include <vector>

// the file the startup-config lives in
void                archive_open(const std::string & path);
const std::string & archive_path();

// a save: the name it is kept under and when it was written, in milliseconds
// since the epoch
struct archive_save {
    std::string name;
    double      date;
};

// whether a word may name a save: letters, digits, and - _ . past the first,
// so it names a file of the folder of the saves and no other
bool archive_names(const std::string & name);

// the saves their folder holds, oldest first
std::vector<archive_save> archive_saves();

// the text of a configuration, the startup-config or a save by its name,
// found false when its file does not exist
std::string archive_read(const std::string & config, bool & found);

// a configuration written whole, through a file beside it renamed over it, so
// a failure never leaves half a file
void archive_write(const std::string & config, const layer & l);

// a configuration gone: the startup-config, so the server starts on its
// factory configuration, or a save
void archive_erase(const std::string & config);
