#pragma once
// registry.h: the commands of the CLI, each registered by its file, and how a
// line of words resolves to one, the way Cisco IOS reads it

#include "engine/engine.h"
#include "engine/text.h"
#include "engine/values.h"

#include <functional>
#include <optional>
#include <set>
#include <tuple>
#include <utility>

// the sources of a module asked: the module, the one server asked, all when
// empty, and the configuration they are asked of, as an item a line names is
// one they serve for that configuration and no other
struct engine_asked {
    std::string module;
    std::string server;
    layer       at;

    bool operator<(const engine_asked & o) const {
        return std::tie(module, server, at) < std::tie(o.module, o.server, o.at);
    }
};

// what a command the host runs itself said of its words: held or refused,
// with its text
struct engine_said {
    bool        ok = false;
    std::string text;
};

// what whoever hosts the engine answered a batch so far: the items the
// sources of a module serve, by what was asked, and what the commands the
// host runs itself said, by their words
struct engine_answers {
    std::map<engine_asked, std::vector<engine_group>>    groups;
    std::map<words_t, engine_said>                       hosted;
    // what the host found of a module it verifies, by module: the
    // configuration it was asked of and why it refuses it, empty when it
    // takes it
    std::map<std::string, std::pair<layer, std::string>> verified;
};

// what a batch waits for of its host: the modules whose sources have not
// answered, the commands the host runs itself, each by its words, and the
// modules it verifies
struct engine_wants {
    std::set<engine_asked>       sources;
    std::vector<words_t>         commands;
    // the modules the host verifies, with the configuration the batch writes
    std::map<std::string, layer> verifies;

    bool empty() const { return sources.empty() && commands.empty() && verifies.empty(); }
};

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
    layer &                     draft;
    engine_role                 role;
    const engine_typed &        typed;
    words_t &                   asks;
    std::vector<engine_ask>     questions    = {};
    std::vector<engine_copied>  copies       = {};
    words_t                     erases       = {};
    words_t                     forget       = {};
    // the messages it sends then
    std::vector<engine_message> sends        = {};
    // the last entry of the thread its conversation keeps, every other branch
    // leaving then; empty while none leaves
    std::string                 thread       = {};
    // what the host answered so far, and what a step read that it has not
    // answered yet: the batch stops for the host to answer and runs again; no
    // wants, as at the start, and nothing is asked of the host
    const engine_answers *      answers      = nullptr;
    // the configuration the batch replaces, the one that runs
    const layer *               before       = nullptr;
    engine_wants *              wants        = nullptr;
    // the id of the conversation the batch runs in, empty outside one: compact
    // asks to compact its history once the batch holds, show conversations
    // marks it
    std::string                 conversation = {};
    bool                        compact      = false;
    // what that conversation keeps of its own, its model, its title and its
    // schedule, as it takes them once the batch holds
    layer                       here         = {};
    // now, in milliseconds since the epoch, none on a host that runs no
    // schedule
    double                      now          = 0;
};

// the layer a line moves the keys of a module in: the draft, or what the
// conversation keeps, failing outside one
layer & engine_layer(context & ctx, const std::string & module);

// whether the user lets a step do what question says, answered yes under
// key, the question asked as the batch ends until then: an MCP client always
// asks; the administrator asks too when whoever sends the step must, an erase
// or a prune, as IOS takes its [confirm], and else goes at once; did tells what the
// command did, in the past, for the user who says no: the user erased nothing
bool engine_confirmed(context &           ctx,
                      const std::string & key,
                      const std::string & question,
                      bool                whoever,
                      const char *        did);

// the groups the sources of a module serve, those of one server or of all when
// none is named, none for a module without sources or one not asked yet, which the batch then waits for: asked of the draft as
// it stands for the administrator, who chose every url in it, and of the
// configuration that runs for an MCP client, whose changes reach nothing
// before they apply
const std::vector<engine_group> * engine_sourced(context &           ctx,
                                                 const std::string & module,
                                                 const std::string & server = "");

// what the host said of a command it runs itself, by its words: printed, or
// failed on when the host refused it; nothing while the host has not answered,
// which the batch then waits for
std::string engine_hosted(context & ctx, const words_t & words);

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

// what a command completes from: the words after its path, the configuration they are typed against, the items
// the sources of the modules know, and what the host offers after each command
// of its own, by its path
struct completing {
    const words_t &       args;
    const engine_reader & config;
    const engine_known &  known;
    const engine_known &  hosted;
    // the id of the conversation the line is typed in, empty outside one
    const std::string &   conversation;
};

struct command {
    words_t                                      path;
    // its first argument names a module, so after its path the name of a
    // module competes with the words of longer commands
    bool                                         module;
    // the step the arguments spell, checked before any line runs
    std::function<step_t(const words_t & args)>  compile;
    // candidates for the next argument; a candidate in <> names what to type
    std::function<words_t(const completing & c)> complete;
    // it writes or erases a configuration kept, so it runs on a line of its own
    bool                                         alone   = false;
    // what help tells of it: what follows its path, what it does in a few words,
    // then what that leaves to say, and lines that use it
    std::string                                  usage   = {};
    std::string                                  help    = {};
    std::string                                  more    = {};
    std::string                                  example = {};
};

// a file in commands/ registers its command by existing
bool engine_command(command (*make)());

#define ENGINE_COMMAND(make) static const bool engine_command_##make = engine_command(make)

// a command its host runs itself, a page its title, its files, its link to a
// server: its path, whether it runs alone, and who alone may send it, named as
// the host names the administrator, empty when anyone may, and what help
// tells of it; the batch waits for
// what the host says of its words, then prints it or fails on it, and its
// first argument completes from what the host offers after its path;
// engine_host_commands_clear takes back every one, so a host declares again
// from the start
void engine_host_command(const words_t &     path,
                         bool                alone,
                         const std::string & reserved,
                         const std::string & usage,
                         const std::string & help,
                         const std::string & more,
                         const std::string & example);
void engine_host_commands_clear();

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
