#pragma once
// conversation.h: the conversations as a file, the one a server writes and
// the one a page exports and keeps in its browser: a marker naming what it
// holds, then the conversations, each a tree of entries

#include "engine/text.h"
#include "yyjson.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

// what erase names to take every conversation but the pinned ones
constexpr const char * CONVERSATIONS = "conversations";
// the length an id shows, unique among a few thousand conversations
constexpr size_t       ID_SHOWN      = 8;

// an image a tool hands back, base64 data, shown to the user only
struct conversation_image {
    std::string mime;
    std::string data;
};

// one tool call of a round, with its outcome once it ran, its result the
// output it gave so far while it runs; sent, in memory only, once it reaches
// its tool
struct conversation_call {
    std::string                     id;
    std::string                     name;
    std::string                     args;
    std::string                     result;
    std::optional<bool>             ok;
    std::vector<conversation_image> images;
    bool                            sent = false;
};

// what the protocol a round streamed in needs back: its name, and its items as
// the JSON array it wrote
struct conversation_opaque {
    std::string protocol;
    std::string items;
};

// one request of an assistant turn: what the model streamed back, then the
// calls it made; a summary holds kept, its text the summary of the steps
// before it but the kept last ones, which the model reads after it in their
// place; folding, in memory only while the summary streams
struct conversation_round {
    std::string                        reasoning;
    std::string                        text;
    std::vector<conversation_call>     calls;
    std::optional<conversation_opaque> opaque;
    std::optional<int>                 kept;
    bool                               folding = false;
};

// what a turn spent: its tokens, and in milliseconds of the system,
// generating them and in all; and the tokens its last request held once
// answered, when the endpoint told them
struct conversation_stats {
    double                tokens     = 0;
    double                generation = 0;
    double                system     = 0;
    std::optional<double> context;
};

// user: what the user typed, or a message scheduled; assistant: one whole
// turn, round by round, what stopped it when it failed, and what it spent;
// cli: a slash command and its output, never sent to the model
enum conversation_role {
    ROLE_USER,
    ROLE_ASSISTANT,
    ROLE_CLI,
};

// a message where it sits in the tree: its id, the entry it follows, none for
// a first one, and when it entered, in milliseconds; the fields of its role
struct conversation_entry {
    std::string                       id;
    std::optional<std::string>        parent;
    double                            time = 0;
    conversation_role                 role = ROLE_USER;
    // user, scheduled the moment it was set for when it came due, empty when
    // the user just wrote it
    std::string                       text;
    std::string                       scheduled;
    // user, the number of the automation that wrote it, 0 for the user
    size_t                            automation = 0;
    // user, the conversation whose model sent it, empty for the user, and how
    // many models sent each other in a row up to it
    std::string                       from;
    size_t                            hops = 0;
    // assistant, compaction when it writes the summary of the history alone
    std::vector<conversation_round>   rounds;
    std::optional<std::string>        error;
    std::optional<conversation_stats> stats;
    bool                              compaction = false;
    // cli
    std::string                       input;
    std::string                       output;
    bool                              ok = false;
};

// a tree of entries; the path up from the leaf is the thread
struct conversation {
    std::string                        id;
    std::string                        title;
    // the moment its last answer entered, in milliseconds
    double                             updated = 0;
    bool                               pinned  = false;
    std::vector<conversation_entry>    entries;
    // the entry the thread ends on, none while the conversation is empty
    std::optional<std::string>         leaf;
    // the model it answers with, endpoint/model, empty for the default one
    std::string                        model     = {};
    // the messages it scheduled, by the moment each enters at
    std::map<std::string, std::string> scheduled = {};
};

// the keys that set what a conversation keeps of its own
constexpr const char * CONVERSATION_MODEL = "conversation model";
constexpr const char * CONVERSATION_TITLE = "conversation title";
constexpr const char * CONVERSATION_AT    = "conversation at";

// the key of the messages models may send each other in a row
constexpr const char * MAX_HOPS = "max-hops";

// a file of conversations read whole, or refused with where it goes wrong:
// every conversation once, each a tree, then the lines it gained since, one a
// crash cut left out
std::vector<conversation> conversation_parse(const std::string & text);

// one conversation as JSON, every secret sealed
std::string conversation_json(const conversation & c, const words_t & secrets);

// a part of a conversation as JSON, the same way
std::string conversation_scheduled_json(const conversation & c, const words_t & secrets);
std::string conversation_entry_json(const conversation_entry & e, const words_t & secrets);
std::string conversation_round_json(const conversation_round & r, const words_t & secrets);
std::string conversation_call_json(const conversation_call & c, const words_t & secrets);

// a file holding conversations as they settled, even while the model answers,
// every secret sealed
std::string conversation_file(const std::vector<const conversation *> & conversations, const words_t & secrets);

// the line a file gains as a turn goes: the rounds of its reply from one of
// them on, as they settled, every secret sealed; reading the file puts them in
// place of those it held from there
std::string conversation_gained(const conversation_entry & e, size_t from, const words_t & secrets);

// the outcome of a call stopped once sent: its tool may have acted
constexpr const char * STOPPED = "Stopped before it answered: the tool may have acted";

// what a call stopped once sent holds: the output it gave while it ran, then
// the line that says it stopped
std::string conversation_stopped(const std::string & output);

// what of a turn holds once it stops: the calls that ran, those sent as
// stopped, the rounds that streamed something, and a summary once it
// finished; a call never sent never ran
std::vector<conversation_round> conversation_settled(const std::vector<conversation_round> & rounds);

// a UUID, version 4 of RFC 9562, of 128 bits, six of which it sets
std::string conversation_uuid(uint64_t high, uint64_t low);

// the next id a seed gives, a UUID of the bits it derives, the seed moving on
// to the one after: one seed gives the same ids in the same order
std::string conversation_next(uint64_t & seed);

// a message entering the conversation after an entry, none for a first one,
// under the id it is given and now, the moment it enters, in milliseconds
// since the epoch; the leaf moves to it; returns its index
size_t conversation_append(conversation &                     c,
                           const std::optional<std::string> & parent,
                           conversation_entry                 e,
                           const std::string &                id,
                           double                             now);

// who wrote a message when the user did not: the automation of a number, or the
// model of the conversation from names, after so many in a row between models
struct conversation_writer {
    size_t      automation = 0;
    std::string from       = {};
    size_t      hops       = 0;
};

// a message of the user entering the conversation the same way, scheduled the
// moment it was set for when it came due, by who wrote it; the conversation takes its title from it while it has none; returns
// its index
size_t conversation_say(conversation &                     c,
                        const std::optional<std::string> & parent,
                        const std::string &                text,
                        const std::string &                id,
                        double                             now,
                        const std::string &                scheduled = {},
                        const conversation_writer &        by        = {});

// the entries from the first one to the one an id names, that one last, none
// when no entry has it: the history of a reply, read where the conversation
// holds it
std::vector<const conversation_entry *> conversation_path(const conversation & c, const std::string & id);

// how many messages models sent each other in a row up to an entry: those the
// last message counts, but one an automation or a schedule wrote, which the
// user did not write either
size_t conversation_hops(const conversation & c, const std::string & id);

// a message of a history as the model reads it: one of the user, or the
// rounds of one turn of the assistant, where the conversation holds them
struct conversation_message {
    conversation_role                       role = ROLE_USER;
    std::string                             text;
    std::vector<const conversation_round *> rounds;
};

// the last entry written under an entry, itself included: a branch comes back
// as it was last written in
std::string conversation_latest(const conversation & c, const std::string & id);

// an entry leaves the conversation, the entries following it following its
// parent in their order, the leaf moving to its parent when it is the leaf
void conversation_drop(conversation & c, const std::string & id);

// an entry leaves with all that follows it; the thread, when it ended there,
// goes to the version before it, else the one after, as it was last written
// in, else ends on what the entry followed; a title the conversation took of a
// message that leaves comes of the first message of the thread, else the next
void conversation_prune(conversation & c, const std::string & id);

// every entry leaves but the path to one, on which the thread ends
void conversation_keep(conversation & c, const std::string & id);

// an id as a line shows it, its first letters
std::string conversation_shown(const std::string & id);

// the characters a title holds at most, those it takes of a first message
constexpr size_t TITLE_LENGTH = 60;

// the first characters of a text, whole UTF-8 characters
std::string conversation_cut(const std::string & text, size_t characters);

// a title as show and erase write it after an id, quoted as a value, nothing
// for none
std::string conversation_titled(const std::string & title);
