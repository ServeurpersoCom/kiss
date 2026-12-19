#pragma once
// run.h: what the commands reach of the running engine

#include "engine/values.h"

#include <map>
#include <set>
#include <string>
#include <vector>

// the startup-config as a layer of its own, run block by block by the administrator
// over nothing; skipped, when given, takes each block that stays out and why
layer startup_layer(words_t * skipped = nullptr);

// a save as a layer of its own, read the same way; fails when no save has
// that name
layer saved_layer(const std::string & name);

// the version of the binary
const std::string & engine_version();

// what the sources of the modules answered so far, by module, and the running
// configuration they were asked of
struct engine_answers {
    layer                                            at;
    std::map<std::string, std::vector<engine_group>> groups;
};

// one attempt of a batch on the running configuration, as engine_run takes
// it: a step that reads the items of a module the answers do not hold names it
// in wants, the batch then applying nothing, to run again once its sources
// answered; whoever hosts the engine asks them, the engine never does
engine_result engine_attempt(const std::string &           text,
                             engine_role                   role,
                             const engine_typed &          typed,
                             const std::string &           conversation,
                             const std::function<bool()> & alive,
                             engine_answers &              answers,
                             std::set<std::string> &       wants);

// the running configuration as it is now
layer engine_running();

// the words that may complete a line being typed, as engine_suggest gives
// them, from the items the sources of the modules are known to serve
std::vector<std::string> engine_complete(const std::string & text, const engine_known & known);
