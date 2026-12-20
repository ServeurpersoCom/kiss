#pragma once
// store.h: the files of the conversations of the server, each the file
// <id>.json of one directory, holding that conversation alone, as the page
// writes one: read once as the server starts, then written and removed as the
// library owes them

#include "engine/text.h"

#include <string>

// the conversations of a directory, handed to the library, a file that does
// not read logged and left out; none while the directory does not exist
void store_open(const std::string & dir);

// every file the library owes, written or removed now, each write whole,
// through a file beside it renamed over it; one that fails is logged
void store_keep(const words_t & secrets);

// why the file of a conversation does not hold it as it stands, every file
// owed written first; empty when it does
std::string store_kept(const std::string & id, const words_t & secrets);
