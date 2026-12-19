#pragma once
// folder.h: the folder the configurations are kept in, as whoever hosts the
// engine gives it: files on a server, the storage of a browser for a page;
// four gestures on a name, and the engine knows nothing else of where a
// configuration lives

#include <string>
#include <vector>

// what the folder holds under a name, and when it was written, in
// milliseconds since the epoch
struct folder_entry {
    std::string name;
    double      date;
};

// where the folder is, for a host that keeps it somewhere
void folder_open(const std::string & path);

// what the folder holds under a name, found false when it holds nothing
std::string folder_read(const std::string & name, bool & found);

// a text kept whole under a name, never half of it; fails saying why
void folder_write(const std::string & name, const std::string & text);

// what a name holds gone; fails saying why
void folder_erase(const std::string & name);

// everything the folder holds
std::vector<folder_entry> folder_list();
