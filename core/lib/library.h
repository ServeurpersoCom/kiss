#pragma once
// library.h: the conversations of a host, held in memory, nothing of it
// reaching a file: each change applies at once and wakes the pages that
// follow, and leaves the file of its conversation owed to whoever keeps the
// files, which takes what is owed and writes it

#include "engine/text.h"
#include "engine/values.h"
#include "lib/conversation.h"
#include "lib/log.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

// what the library tells its host at each change, the followers and the files
// then having something to take; defined by the host, which wakes whoever
// waits for it and calls nothing of the library there, its lock being held
void library_changed();

// the secrets of the files and events: a change sends every page a fresh
// snapshot and makes the next write of each file whole
void library_seal(words_t secrets);

// the conversations the library holds as its host starts, as their files
// held them
void library_load(std::vector<conversation> found);

// reads each conversation, the newest first, under the lock of the library
void library_each(const std::function<void(const conversation &)> & read);

// reads one conversation, under the lock of the library; false when none has
// the id
bool library_read(const std::string & id, const std::function<void(const conversation &)> & read);

// the reply a turn writes now in a conversation, empty while none does
std::string library_live(const std::string & id);

// what a conversation keeps of its own, by the keys that set it, nothing for
// one that does not stand; and a conversation keeping what such a layer holds
layer library_kept(const std::string & id);
void  library_keeps(conversation & c, const layer & kept);

// a new conversation, its file owed, every follower woken
void library_create(const conversation & c);

// An update may append entries and change the leaf, title, model, schedule, time
// and pin.
// A reply also starts following the last entry. A finish settles that entry
// in place and cannot refuse. Other edits may change the tree itself.
enum library_edit { LIBRARY_CHANGE, LIBRARY_UPDATE, LIBRARY_REPLY, LIBRARY_FINISH };

// a conversation changed as change says, its file owed, every follower
// woken; the message of what keeps it from changing, change's own or that no
// such conversation stands, empty when it changed
std::string library_change(const std::string &                                id,
                           const std::function<std::string(conversation &)> & change,
                           library_edit                                       edit = LIBRARY_CHANGE);

// the file of a conversation owed as it stands, what a turn grew in it
// included, its followers holding it already
void library_keep(const std::string & id);

// an entry a turn writes, grown as grow says, in memory only, every follower
// woken: its strings only lengthen, its rounds and calls only come after
// those it has, and a call gains its outcome once; false when the
// conversation or the entry is gone
bool library_grow(const std::string &                               id,
                  const std::string &                               entry,
                  const std::function<void(conversation_entry &)> & grow);

// the turn that answers in a conversation now, its pulse as JSON, none when
// empty, every follower woken; held in memory only
void library_turn(const std::string & id, const std::string & pulse);

// what a turn asks the user in a conversation now, JSON, none when empty,
// every follower woken; held in memory only
void library_asking(const std::string & id, const std::string & question);

// a message of the user that waits for a turn: the id it enters under, what
// it says, and who wrote it when the user did not
struct turn_waiting {
    // Never serialized. The reply starts on behalf of the sender, not the last observer.
    std::string         id;
    std::string         text;
    log_origin          origin = {};
    conversation_writer by     = {};
};

// the messages waiting for a turn, held in memory only, every follower woken
void library_waiting(const std::string & id, const std::vector<turn_waiting> & messages);

// the file of a conversation written as it was taken, or why it was not,
// which every follower is told while it stands, woken when it changes; held
// in memory only; the file of a conversation gone erased, or why it was not,
// which keeps it owed
void library_written(const std::string & id, const std::string & unwritten);

// why the file of a conversation does not hold it as it was last taken, empty
// when it does
std::string library_unwritten(const std::string & id);

// the conversations gone, the removal of their files owed, every follower
// woken
void library_remove(const words_t & ids);

// what came of taking what another writer stored: the conversations whose
// turn goes on, and those that owe their file again
struct library_took {
    words_t going;
    words_t owed;
};

// what another writer of the same files stored: the conversations found
// stand as their files hold them, in place of those held, the ones gone
// leave, every follower woken and told each whole. What this writer holds
// that the other could not know stays: the entries that entered here since
// the file both knew, each while the entry it follows still stands, and the
// replies this writer answers for as they grew here, the one the turn named
// writes, none for a line that runs alone, and every one a turn grew here,
// which no other writer holds further. A turn named goes on, with its pulse, its
// question and the messages that wait for it, while its reply stands in what
// comes of it. A conversation owes its file again when it holds more than
// the other writer stored, as a file holds it, the secrets aside
library_took library_taken(std::vector<conversation>                  found,
                           const words_t &                            gone,
                           const std::map<std::string, std::string> & growing);

// a file the library owes: the conversation it holds, and the text it is to
// hold, or to gain at its end, none once the conversation is gone
struct library_file {
    std::string                id;
    std::optional<std::string> text;
    bool                       gains = false;
};

// the files the library owes, each as it stands now, taken: what it owes
// from then on is what changes after, and the files of the conversations
// gone that no host told erased, owed with it again; a host whose files can
// gain a line takes what a turn grew alone, the whole again once anything
// else changed, a write failed or the secrets changed
std::vector<library_file> library_owed(bool gains = false);

// what a follower holds of an entry a turn writes: the length of every string,
// the items the protocol of a round keeps, by their length, and the calls
// whose outcome came
struct library_shape {
    struct call {
        size_t name   = 0;
        size_t args   = 0;
        size_t result = 0;
        bool   done   = false;
    };

    struct round {
        size_t            reasoning = 0;
        size_t            text      = 0;
        size_t            opaque    = 0;
        std::vector<call> calls;
    };

    std::optional<size_t> entry;
    std::vector<round>    rounds;
};

// what a follower holds of a conversation: the version it read, the version
// that last required it whole, how many entries it holds, its turn,
// its question, the messages that wait, its file and the entry a turn writes
struct library_held {
    uint64_t      version   = 0;
    uint64_t      structure = 0;
    size_t        entries   = 0;
    std::string   turn;
    std::string   asking;
    uint64_t      waiting = 0;
    std::string   unwritten;
    library_shape shape;
};

// what a follower holds: whether it has every conversation yet, each
// conversation as it holds it, and the version of the library it last read
struct library_follower {
    bool                                started = false;
    std::map<std::string, library_held> held;
    uint64_t                            seen = 0;
    // how many times conversations had gone when it last asked
    uint64_t                            gone = 0;
};

// the version of the protocol of the events, which the first one names
constexpr int LIBRARY_PROTOCOL = 2;

// what a follower is to apply, as events, one JSON object per line: every
// conversation at its first call and on a change of secrets, with the protocol
// and now, the time on the clock of the host, the same as a pulse reads;
// after it, new entries, any changes to the leaf, title, model, schedule, time and pin,
// the reply whole once it ends,
// a conversation otherwise changed, whole, one gone, as null,
// the turn that answers in it, its pulse or null, what it asks the user, the
// question or null, the messages that wait for it, or null once none does,
// why its file is not written, or null once it is, and
// what an entry a turn writes grew by: the text a string gained, a round or a
// call that came, the items its protocol keeps, whole, a call whole once its
// outcome came; nothing when nothing changed
std::string library_follow(library_follower & f, double now);
