#pragma once
// engine.h: the CLI of KiSS, which every host runs, the page compiled to
// WebAssembly
//
// A key is two fixed words, a module then a key; a key of a collection takes
// the item name next, and the value comes last. Each word may be any prefix
// that names one word only, the way Cisco IOS reads a line. One startup-config
// serves every machine: what differs is found on each, a shell its program
// lacks staying out.
//
// A batch compiles every line before the first one runs, runs them on a draft
// of the running configuration, checks the rules of every module on the
// draft, then replaces the running configuration and applies the modules
// whose keys changed. A failure at any step applies nothing.

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

enum engine_kind {
    ENGINE_STRING,
    ENGINE_NUMBER,
    ENGINE_ENUM,
    ENGINE_SECRET,
    // where a request goes: http or https with a host, kept without the
    // slashes it ends on
    ENGINE_URL,
};

// who sends a batch. The administrator, at the console, in the startup-config
// or as the user of a page that hosts itself, is asked to confirm an erase or
// a prune, nothing else.
// Anyone else comes through the config tool, a model, an MCP client or a line
// typed in a conversation of a server, and is guarded, as a model may write
// its lines, so it never writes a secret
enum engine_role {
    ENGINE_ADMIN,
    ENGINE_LLM,
};

struct engine_key {
    engine_key(std::string n, engine_kind k) : name(std::move(n)), kind(k) {}

    // empty for the one key of a module that is a key itself, model
    std::string                                     name;
    engine_kind                                     kind;
    // one value per item of a collection, the item named right before the value
    bool                                            named = false;
    // the choices of an enum
    std::vector<std::string>                        values;
    // the bounds of a number, both included, and whether it is whole
    std::optional<double>                           min;
    std::optional<double>                           max;
    bool                                            integer = false;
    // the reset value of the register, as the machine powers on: written in
    // the declaration, or measured as the module registers, the host name, the
    // start directory
    std::optional<std::string>                      reset;
    // a power an MCP client opens only once the user lets it, every time: an
    // enum moved toward its more open values, which go from the most closed to
    // the most open, another key given a value
    bool                                            guard = false;
    // a key of the administrator alone, the startup-config or the console: no batch
    // of an MCP client changes its value, whatever line would
    bool                                            admin = false;
    // a key an MCP client gives a value and never takes back, the
    // administrator alone removing it
    bool                                            held  = false;
    // the module whose items its value names, set model one of models
    std::string                                     of;
    // the key of the configuration its value stands over, conversation model
    // over the default one
    std::string                                     over;
    // what help tells of it, in a few words, and how it names the value and the
    // item it takes, text and name unless said
    std::string                                     help;
    std::string                                     takes;
    std::string                                     item;
    // its reset value is measured on the machine
    bool                                            measured = false;
    // its item is a moment, which a line writes as engine/moment reads it
    bool                                            moment   = false;
    // what its value holds beyond its kind, as whoever declares the key
    // checks it: why it refuses one, empty when it takes it
    std::function<std::string(const std::string &)> check;
};

// what a module reads: the value of a key through every layer, none when no
// layer holds one, a secret set read <removed>, and the items of a
// collection; reveal gives a secret as it is, to the keychain and to the
// engine as it saves, copies or compares
struct engine_reader {
    virtual ~engine_reader()                                                                                = default;
    virtual std::optional<std::string> get(const std::string & key, const std::string & item = "") const    = 0;
    virtual std::optional<std::string> reveal(const std::string & key, const std::string & item = "") const = 0;
    virtual std::vector<std::string>   names(const std::string & module) const                              = 0;
};

// the longest KiSS lets a key counted in seconds wait, a day; a timer of a
// browser holds it once in milliseconds
constexpr double ENGINE_SECONDS_MAX = 86400;

// a source of the items of a module: who serves them, the names it serves,
// and why it serves none when it fails
struct engine_group {
    std::string              group;
    std::vector<std::string> names;
    std::string              error;
};

// why a group remembers nothing: its server is being asked for the first time
constexpr const char * ENGINE_UNASKED = "not listed yet";

// the items every module with sources knows beyond those set, by module
using engine_known = std::map<std::string, std::vector<std::string>>;

// a module owns the keys spelled after its name: "server" owns
// "server listen-port"
struct engine_module {
    std::string                                                                          name;
    // what help tells of it, in a few words, then what its keys leave to say,
    // and lines that use it
    std::string                                                                          help;
    std::string                                                                          more;
    std::string                                                                          example;
    std::vector<engine_key>                                                              keys;
    // the rule across keys, checked on every change: why the configuration
    // breaks it, empty when it holds
    std::function<std::string(const engine_reader &)>                                    validate;
    // readies the host for the running configuration a batch is about to
    // apply, the last step that may refuse it: why it cannot, empty when it
    // can, and then the host already works on it
    std::function<std::string(const engine_reader &)>                                    prepare;
    // mirrors the running configuration into the host after a change
    std::function<void(const engine_reader &)>                                           apply;
    // what an item does, as notes show <module> writes after its lines
    std::function<std::vector<std::string>(const engine_reader &, const std::string &)>  notes;
    // the items its sources serve now, by source, as a file of sources/
    // registers them, read from the configuration given, those of one server or
    // of all when none is named: they ask over the network, so the engine asks
    // them outside its lock, a batch that reads them stopping to run again with
    // their answer
    std::function<std::vector<engine_group>(const engine_reader &, const std::string &)> items;
    // the same items as the host remembers them, asking nobody: what show and
    // completion read
    std::function<std::vector<engine_group>(const engine_reader &)>                      known;
    // whoever hosts the engine checks the module against the network before a
    // batch that changes its keys applies, a page the routes of a proxy: the
    // batch waits for what the host found of the configuration it writes
    bool                                                                                 verified = false;
    // its values stand in the conversation a batch runs in, not in the
    // configuration: no save keeps them, and its rule reads those a batch
    // changes over the configuration
    bool                                                                                 here     = false;
};

// a file in modules/ registers its module by existing
bool engine_register(engine_module (*make)());

#define ENGINE_MODULE(make) static const bool engine_registered_##make = engine_register(make)

// what a host declares of its own once it runs, a page its display and its
// style: a module the engine did not have, or more keys for one it has, a key
// the engine has itself staying as it is; engine_undeclare takes back all a
// host declared, so it declares again from the start
void engine_declare(const engine_module & m);
void engine_undeclare();

// a file in sources/ registers the sources of a module by existing, apart
// from the module: they ask over the network, which a module never does, so
// the file of a module reads the same wherever the engine runs
bool engine_source(const char * module,
                   std::vector<engine_group> (*items)(const engine_reader &, const std::string &),
                   std::vector<engine_group> (*known)(const engine_reader &));

#define ENGINE_SOURCE(module, items, known) \
    static const bool engine_sourced_##items = engine_source(module, items, known)

// what the user is to answer, of one kind: a secret to type, by its stored
// key, and the url of its item, where it goes, when its module has one; a
// change to let, a url an item takes, by its stored key, that url, and the
// secrets of the item that go with it, or the line that opens a guarded
// register, its question, under its stored key; or what a command does, its
// question, under the key that names it
enum engine_ask_kind { ENGINE_ASK_SECRET, ENGINE_ASK_CHANGE, ENGINE_ASK_COMMAND };

// their names, as a host reads them
constexpr const char * ENGINE_ASK_KINDS[] = { "secret", "change", "command" };

struct engine_ask {
    std::string              key;
    std::string              to;
    engine_ask_kind          kind = ENGINE_ASK_SECRET;
    std::vector<std::string> along;
    std::string              question;
    // of a command: why the batch stops when nobody is there to say yes, and
    // when the user says no
    std::string              absent  = {};
    std::string              refused = {};
    // of a change: what its card shows, the line that goes when the key was
    // set, the one that comes, then each secret that goes with it
    std::vector<std::string> shows   = {};
};

// whether a batch asks the servers its own draft names, the administrator
// having chosen every url in it, or those the running configuration names
inline bool engine_asks_draft(engine_role role) {
    return role == ENGINE_ADMIN;
}

// a message a batch sends: the conversation it goes to, none for one that opens
// for it, the one the batch runs in, which the message says it comes from, none
// for a batch out of any, whether the one that opens holds a copy of its
// thread, and on which model, none for that of the source, and what it says;
// or, with stop, the conversation whose turn stops, nothing sent to it
struct engine_message {
    std::string to;
    std::string source;
    bool        copy = false;
    std::string model;
    std::string text;
    bool        stop = false;
};

// what a batch answers: whether it holds and what it printed; a batch an MCP
// client sends with a set line of a secret and no value, or giving an item a
// url neither the running nor the startup configuration holds, applies
// nothing and names in asks what the user is to answer, the text left empty
struct engine_result {
    bool                        ok;
    std::string                 text;
    std::vector<engine_ask>     asks;
    // the batch asks the conversation it ran in to compact its history
    bool                        compact   = false;
    // the batch copied the running configuration: its host tells what the
    // checks of its modules find in it
    bool                        saved     = false;
    // the conversations the batch erases, which whoever hosts their turns
    // lets go, stopping the turn of each first
    std::vector<std::string>    forgot    = {};
    // of a batch that holds and changed nothing: its text says only that
    bool                        unchanged = false;
    // of a batch that fails: the line that failed, from 1, none for a batch
    // of one line or one that fails whole, and why, line by line, as the
    // text says it after what opens each of its lines
    size_t                      line      = 0;
    std::vector<std::string>    why       = {};
    // the messages the batch sends, which whoever hosts the turns has enter
    // their conversations, telling what came of each after its text
    std::vector<engine_message> sends     = {};
};

// the values the user typed, by stored key: proxies key deepwiki, a yes
// typed ENGINE_YES
using engine_typed                = std::map<std::string, std::string>;
constexpr const char * ENGINE_YES = "true";

// the platform this host runs on: linux, macos or windows
const char * engine_platform();

// whoever hosts the turns of the conversations, which engine_run hands the
// conversations a batch erases, so the turn of each stops before it goes;
// with no host they go at once
void engine_erasing(std::function<void(const std::vector<std::string> &)> erase);

// the same host, handed each message a batch sends, once the batch holds: the
// line that tells what came of it, and whether it entered; with no host none
// enters
using engine_told = std::pair<bool, std::string>;
void engine_sending(std::function<engine_told(const engine_message &)> send);

// a moment of the host, taken every second or so: a server is asked what it
// serves in the background once the configuration names it, and again every
// scan-pause seconds while it fails
void engine_tend();

// the words that may complete a line being typed, as Tab and ? of the console
// complete it: the commands, their keys and items, a filter after a pipe, each
// starting as the word the line ends on; a word in <> names what to type and
// shows only before a word is started
std::vector<std::string> engine_suggest(const std::string & text, const std::string & conversation = "");

// the system, as a router names its own
constexpr const char * ENGINE_SYSTEM = "KiSS Operating System";

// the line a server gives of itself, in show version, in its MCP serverInfo
// and in show version of the page: server forge 5633ee7 (2026-10-11) on linux,
// the name left out when empty
std::string engine_component(const std::string & name, const std::string & version);

// the factory configuration the binary embeds: set lines, what differs from
// the reset value of a key, below every other layer; returns what it refuses,
// a reset value its key does not take and a rule of a module it breaks
// included, empty when it takes them all
std::string engine_factory(const std::string & text);

// the configuration of its site, for a host that has one, a page: set and no
// lines over the factory configuration and below everything kept, entered
// block by block as the startup-config is, once, before the engine starts;
// returns each line and block that stays out and why
std::vector<std::string> engine_site(const std::string & text);

// the engine starts on the folder its configurations are kept in: the
// startup-config of it runs over the factory configuration block by block,
// as IOS boots, a block it refuses left out; copy running-config
// startup-config writes it back; returns each line and block that stays out
// and why, which the host logs
std::vector<std::string> engine_start(const std::string & folder, const std::string & version);

// one batch at a time, whoever sends it; typed fills the set lines of secrets
// written without their value; conversation names the one it runs in, the
// only place compact takes, empty outside one; alive, when given, tells
// whether whoever sent it is still there once its sources answered: a turn
// stopped or a client gone meanwhile, and the batch applies nothing
engine_result engine_run(const std::string &           text,
                         engine_role                   role,
                         const engine_typed &          typed        = {},
                         const std::string &           conversation = "",
                         const std::function<bool()> & alive        = {});

// the lines as written, the value of every secret they write removed, a line
// that writes none, which asks the user, kept as is; a line that does not
// read keeps what comes before its first quote, where a value may open: what
// a host keeps of the lines a model wrote
std::string engine_redact(const std::string & text);

// the running configuration, read under the lock of the engine
std::optional<std::string> engine_get(const std::string & key, const std::string & item = "");

// reads the running configuration under the lock of the engine, for a reader
// that needs several values of one same configuration
void engine_with(const std::function<void(const engine_reader &)> & read);
