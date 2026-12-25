#pragma once
// turns.h: the turns of the conversations of a host, one at most in each,
// nothing of it starting a thread or reading a clock: a host starts a turn,
// hands it what its user answers, stops it, and holds each to do what it
// awaits; a turn done stays until its host lets it go, the conversation busy
// till then. The calls come one at a time: the host serializes them.

#include "lib/turn.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// what keeps a turn from starting in a conversation where one runs
constexpr const char * AGENT_BUSY = "a turn runs in this conversation";

// a message for a conversation whose turn ended and is not let go yet
constexpr const char * AGENT_ENDING = "this conversation is still ending its turn -> send again";

// the model answers a message of the user in a conversation, from the path up
// to it, the answer entering as a new entry beside those it had, or when it
// compacts writes the summary of the history after any entry; user names that
// entry, writing it first when it enters with the turn, so a message enters
// only with the turn that answers it; now is the moment it starts, seed what
// its ids come of; the message of what keeps it from starting, AGENT_BUSY
// while a turn runs there, empty once it runs
std::string turns_answer(const std::string &                                id,
                         const std::function<std::string(conversation &)> & user,
                         bool                                               compact,
                         double                                             now,
                         uint64_t                                           seed);

// a line the user typed runs as the config tool of the host runs it, as the
// turn of the conversation, its output entering after the thread, the summary
// of the history after it when it asks to compact; AGENT_BUSY while a turn
// runs there, empty once it runs
std::string turns_command(const std::string & id, const std::string & input, double now, uint64_t seed);

// a message sent in a conversation while its turn goes waits for that turn, to
// enter under the id entry names, by who wrote it when the user did not;
// AGENT_ENDING when the turn is done and not let go yet, empty once it waits
std::string turns_wait(const std::string &         id,
                       const std::string &         entry,
                       const std::string &         text,
                       const conversation_writer & by = {});

// a message that waits for the turn of a conversation, under the id entry
// names, says something else, or leaves that turn; false when none waits
// there under that id
bool turns_reword(const std::string & id, const std::string & entry, const std::string & text);
bool turns_unwait(const std::string & id, const std::string & entry);

// the answer to the question the turn of a conversation asks, of that kind
// and number: a verdict, the response to a form as JSON, or what a page
// answers; the message of what keeps it from reaching the turn, no such
// question standing, empty once it does
std::string turns_answered(const std::string & id,
                           const std::string & kind,
                           uint64_t            question,
                           const std::string & answer,
                           double              now);

// what an attached page answers the call a turn asks the pages to run: its
// output and whether it went, the first answer winning
std::string turns_ran(const std::string & id, uint64_t question, const std::string & output, bool ok, double now);

// the last page left: every call the pages were to run answers that none is
// attached
void turns_left(double now);

// the turn of a conversation stops: no call runs after it, and the answer
// keeps what settled before; whether one ran there
bool turns_stop(const std::string & id, double now);

// whether the turn a page saw still runs in this conversation
bool turns_matches(const std::string & id, const std::string & first);

// whether a turn runs in a conversation, or is done and not let go yet
bool turns_busy(const std::string & id);

// every turn
std::vector<std::shared_ptr<turn>> turns_all();

// the host does nothing more for the turn of a conversation, which is done:
// the conversation takes a turn again
void turns_leave(const std::string & id);

// The current action belongs to its sender, even when it answers another client.
log_context turns_actor(const std::string & id);
