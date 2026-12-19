#pragma once
// registry.h: the commands of the CLI, each registered by its file, and how a
// line of words resolves to one, the way Cisco IOS reads it

#include "engine/engine.h"
#include "engine/text.h"
#include "engine/values.h"

#include <functional>
#include <set>
#include <utility>

// a configuration a batch keeps once it holds: where it is copied from, the
// name it is kept under, the startup-config or a save, and what it holds
struct engine_copied {
    std::string from;
    std::string to;
    layer       values;
};

// what a step runs on: the draft, who sends the batch, the secrets the user
// typed, the stored keys of the secrets still to ask for, the yes questions
// still to ask, the configurations the batch writes and those it erases once
// it holds, the startup-config or a save each, and the conversations it
// erases then
struct context {
    layer &                                          draft;
    engine_role                                      role;
    const engine_typed &                             typed;
    words_t &                                        asks;
    std::vector<engine_ask>                          questions    = {};
    std::vector<engine_copied>                       copies       = {};
    words_t                                          erases       = {};
    words_t                                          forget       = {};
    // the groups of items the sources of a module serve, by module, as they
    // answered so far, and the modules a step read that have not answered
    // yet: the batch stops to ask them and runs again; no wants, as at the
    // start, and no source is asked
    std::map<std::string, std::vector<engine_group>> sourced      = {};
    std::set<std::string> *                          wants        = nullptr;
    // the id of the conversation the batch runs in, empty outside one: compact
    // asks to compact its history once the batch holds, show conversations
    // marks it
    std::string                                      conversation = {};
    bool                                             compact      = false;
};

// whether the user lets a step do what question says: always on the console;
// for an MCP client once the user answered yes under key, the question asked
// as the batch ends until then
bool engine_confirmed(context & ctx, const std::string & key, const std::string & question);

// the groups the sources of a module serve, none for a module without sources
// or one not asked yet, which the batch then waits for
const std::vector<engine_group> * engine_sourced(context & ctx, const std::string & module);

// a configuration kept once the batch holds, the startup-config or a save, as
// copy and write ask it of the user; false while it waits for their yes
bool engine_copy(context & ctx, const std::string & from, const std::string & to, const layer & values);

// the configurations a word may name: the running-config, the startup-config,
// and every save
words_t engine_configs();

// one of them as a layer: the running-config as the batch leaves it, the
// startup-config or a save as its file reads now
layer engine_config(const context & ctx, const std::string & name);

using step_t = std::function<std::string(context &)>;

// what a command completes from, as the page completes from its context: the
// words after its path, the configuration they are typed against, and the
// items the sources of the modules know
struct completing {
    const words_t &       args;
    const engine_reader & config;
    const engine_known &  known;
};

struct command {
    words_t path;
    // its first argument names a module, so after its path the name of a
    // module competes with the words of longer commands
    bool    module;
    // the step the arguments spell, checked before any line runs
    step_t (*compile)(const words_t & args);
    // candidates for the next argument; a candidate in <> names what to type
    words_t (*complete)(const completing & c);
    // it writes or erases a configuration kept, so it runs on a line of its own
    bool alone = false;
};

// a file in commands/ registers its command by existing
bool engine_command(command (*make)());

#define ENGINE_COMMAND(make) static const bool engine_command_##make = engine_command(make)

// the command the words spell and the words after its path; incomplete when
// they stop short of one
std::pair<const command *, words_t> resolve(const words_t & words);

// where the words of a line lead among the commands
struct walk_t {
    // the deepest command whose whole path the words spell
    const command *              found = nullptr;
    // words consumed by that command's path
    size_t                       depth = 0;
    // commands still matching after the last consumed word
    std::vector<const command *> pool;
    // words consumed by the walk, matched command or not
    size_t                       consumed = 0;
    // the word that matched several path words, with those words
    std::string                  ambiguous;
    words_t                      names;
};

// IOS lookup: each word may be any unambiguous prefix of a path word, an exact
// word always wins, and the walk stops at the first word no path continues
// with; right after a command whose first argument names a module, the names
// of the modules compete with the path words, a prefix of both being ambiguous
walk_t walk(const words_t & words);
