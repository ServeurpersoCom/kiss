#pragma once
// agent.h: the agent of the server, the host of the turns of its
// conversations: it gives them the clock and the chance of the server, makes
// every call of them one at a time, and runs each on a thread of its own, a
// page following it or not

#include "lib/actions.h"

#include <string>
#include <vector>

// a page attaches, every attached page running the calls of the config tool
// of the pages
void agent_attach();

// a page leaves; once none is left, a call they run answers that no page is
// attached
void agent_detach();

// a message scheduled for now enters, asked every second while the server runs;
// and as it starts, those whose moment went by while it did not
void agent_due();
void agent_missed();

// every turn stops, as the process ends
void agent_quit();

// the conversations a batch erased go, as lib/actions lets them go
void agent_erase(const std::vector<std::string> & ids);

// a message a batch sends enters its conversation, the model answering it; the
// line that tells what came of it, and whether it entered
engine_told agent_send(const engine_message & m);

// an action of the user of a page, as lib/actions runs it, at the moment and
// with the chance of the server: the turns it starts run, those it stops
// stop
action_done agent_act(const std::string & name, const std::string & body);
