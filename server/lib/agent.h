#pragma once
// agent.h: the agent of the server, the host of the turns of its
// conversations: it gives them the clock and the chance of the server, makes
// every call of them one at a time, and runs each on a thread of its own, a
// page following it or not

#include "lib/actions.h"
#include "lib/turns.h"

#include <cstdint>
#include <functional>
#include <string>

// the model answers a message of the user in a conversation, from the path up
// to it, the answer entering as a new entry beside those it had, or when it
// compacts writes the summary of the history after any entry; user names that
// entry, writing it first when it enters with the turn, once the turn is
// taken, so a message enters only with the turn that answers it; the message
// of what keeps it from starting, AGENT_BUSY while a turn runs there, empty
// once it runs
std::string agent_answer(const std::string &                                id,
                         const std::function<std::string(conversation &)> & user,
                         bool                                               compact = false);

// a line the user typed runs on this server as its config tool runs it, as
// the turn of the conversation, the forms it asks shown to every page
// following it, its output entering after the thread, the summary of the
// history after it when it asks to compact; the message of what keeps it from
// starting, AGENT_BUSY while a turn runs there, empty once it runs
std::string agent_command(const std::string & id, const std::string & input);

// a page attaches, every attached page running the calls of the config tool
// of the pages
void agent_attach();

// a page leaves; once none is left, a call they run answers that no page is
// attached
void agent_detach();

// what an attached page answers the call a turn asks the pages to run in a
// conversation, the question it settles by its number, the first answer
// winning: its output and whether it went; the message of what keeps it
// from reaching the turn, no such question standing, empty once it does
std::string agent_ran(const std::string & id, uint64_t question, const std::string & output, bool ok);

// whether a turn runs in a conversation
bool agent_busy(const std::string & id);

// what the user answers to the call a turn asks about in a conversation, the
// question by its number, one of the verdicts; the message of what keeps it
// from reaching the turn, no such question standing, empty once it does
std::string agent_grant(const std::string & id, uint64_t question, const std::string & verdict);

// what the user answers to the form a turn asks them to fill in a
// conversation, the question by its number: their response as JSON,
// {"action":"accept","content":{...}} or {"action":"cancel"}; the message of
// what keeps it from reaching the turn, no such question standing, empty once
// it does
std::string agent_fill(const std::string & id, uint64_t question, const std::string & response);

// the turn of a conversation stops: its request closes, no call runs after
// it, and the answer keeps what settled before
void agent_stop(const std::string & id);

// every turn stops, as the process ends
void agent_quit();

// an action of the user of a page, as lib/actions runs it, at the moment and
// with the chance of the server: the turns it starts run, those it stops
// stop
action_done agent_act(const std::string & name, const std::string & body);
