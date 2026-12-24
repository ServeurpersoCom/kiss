#pragma once
// actions.h: the actions of the user of a page on the conversations, nothing
// of it reaching a socket: whoever hosts them hands the name of an action and
// its body, the moment and a seed, and gets what it answers; the turns they
// start, stop and answer are those of the agent of that host

#include "engine/engine.h"
#include "lib/conversation.h"
#include "lib/library.h"

#include <cstdint>
#include <string>
#include <vector>

// what keeps an action from being applied, by the HTTP status that tells it:
// a body that does not hold, a conversation or an entry unknown, a turn that
// runs or a question that does not stand, a turn that does not start
constexpr int ACTION_MALFORMED = 400;
constexpr int ACTION_UNKNOWN   = 404;
constexpr int ACTION_CONFLICT  = 409;
constexpr int ACTION_FAILED    = 500;

// what an action answers: the status that keeps it from being applied, none
// once applied, and why; the conversation it opened or a line went in, which
// the page is told
struct action_done {
    int         status = 0;
    std::string why;
    std::string created;
};

// the names of the actions, joined by |, as the pattern of a path takes them
std::string actions_names();

// an action of the user on conversations, its body JSON: send {text, id?, turn?}, a
// message after the thread, which waits for the turn of its conversation
// while one goes; command {input, id?}, a line the host runs as
// its config tool does, its output after the thread once it ran; both open a
// conversation without id; edit {id, entry, text, turn?}, a version beside a message,
// or other words for one that waits; retry {id, entry}; browse
// {id, entry}; stop {id, turn}; answer {id, verdict}, once, always or refuse to
// the call its turn asks about, {id, response}, the response of the user to
// the form it asks them to fill, or {id, output, ok}, what a page that runs a
// call answers, the first answer settling it; pin {id, pinned}; drop {id,
// entry, turn?}, a command or a message that waits leaving; prune {id, entry}, a
// message of the user leaving with all that follows it; erase {ids}.
// A named turn must still run. With a turn, edit and drop address only its
// queue. Now is the moment what it writes enters, seed what its ids come of
action_done actions_run(const std::string & name, const std::string & body, double now, uint64_t seed);

// the first message scheduled for now or before enters its conversation, after
// the thread, the model answering it, and leaves the schedule in the same
// change, so it enters once; a conversation whose turn goes takes it once that
// turn ends. One a call, a host making one every second while it runs
void actions_due(double now, uint64_t seed);

// as a host starts, the messages whose moment went by while none ran leave the
// schedule and enter nowhere, each leaving the line that set it, marked missed
void actions_missed(double now, uint64_t seed);

// the conversations a batch erased go, the turn of each stopped first; one
// another hand erased since is gone as the batch said, and holds none of the
// others back, where the erase action of the user refuses them all
void actions_erased(const std::vector<std::string> & ids, double now);

// a message a batch sends enters the conversation it names, waiting for its
// turn while one goes, or one it opens, on the model it names or that of the
// conversation it comes from, a copy of whose thread it starts from when it asks
// one; the model answers it there; the line that tells it, or why it does not
// enter, and whether it did
engine_told actions_sent(const engine_message & m, double now, uint64_t seed);

// what another writer of the same files stored is taken, what this one
// holds that the other could not know kept, as the library says. The turn of
// a conversation it changed goes on while the reply it writes stands in what
// comes of it, a pin or a title taking nothing from it; a turn whose reply
// is gone, or whose conversation was erased, is stopped, having no place
// left to write.
library_took actions_taken(std::vector<conversation> found, const std::vector<std::string> & gone, double now);
