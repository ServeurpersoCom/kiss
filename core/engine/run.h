#pragma once
// run.h: what the commands reach of the running engine

#include "engine/registry.h"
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

// one attempt of a batch on the running configuration, as engine_run takes
// it: a step that reads what the answers do not hold, the items of a module
// or what a command of the host says, names it in wants, the batch then
// applying nothing, to run again once the host answered; whoever hosts the
// engine answers, the engine never asks; now, the moment a schedule counts
// from, comes of a host that runs one
engine_result engine_attempt(const std::string &           text,
                             engine_role                   role,
                             const engine_typed &          typed,
                             const std::string &           conversation,
                             const std::function<bool()> & alive,
                             engine_answers &              answers,
                             engine_wants &                wants,
                             double                        now = 0);

// the running configuration as it is now
layer engine_running();

// the words that may complete a line being typed, as engine_suggest gives
// them, from the items the sources of the modules are known to serve and
// what the host offers after each command of its own, by its path
std::vector<std::string> engine_complete(const std::string &  text,
                                         const engine_known & known,
                                         const engine_known & hosted,
                                         const std::string &  conversation = "");
