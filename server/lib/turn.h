#pragma once
// turn.h: one turn of the agent as it goes, a machine that starts no thread,
// reaches no socket and reads no clock: at every moment it awaits one thing,
// which its state names, of whoever hosts it; the host does that one thing,
// lists the tools of the MCP servers, sends a request, waits a pause, runs a
// tool, or waits for the user, and hands back what came of it under the
// number the turn awaits it by, with the moment it came. What comes under another number changes
// nothing, so a host is free to answer late, twice or never. The calls of
// every turn come one at a time: the host serializes them.

#include "lib/conversation.h"
#include "lib/mcp.h"
#include "lib/models.h"
#include "lib/output.h"
#include "lib/pulse.h"
#include "lib/reply.h"
#include "lib/tools.h"

#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// what a turn awaits, in the order a round goes: the tools the MCP servers of
// the round list; the models its endpoint lists, when the round reads them;
// the answer of the endpoint to the request it sends, the summary of the
// history first when it folds; the pause before the endpoint is asked again;
// then for each call the verdict of the user, the tool as it runs, the form
// it asks the user to fill, or the pages the call is theirs to run; nothing
// once done
enum turn_state {
    TURN_PREPARING,
    TURN_PICKING,
    TURN_STREAMING,
    TURN_PAUSING,
    TURN_GRANTING,
    TURN_RUNNING,
    TURN_FILLING,
    TURN_PAGING,
    TURN_DONE,
};

// the kinds of question a turn asks: a call to grant, a form to fill, the
// lines of a call the attached pages run
constexpr const char * ASK_CALL = "call";
constexpr const char * ASK_FORM = "form";
constexpr const char * ASK_RUN  = "run";

// what one round reads of the running configuration, as it stands when the
// round starts: the endpoints, the model chosen, the system prompt, the
// parameters of every model, numbers as numbers, the tokens that compact the
// history of a model and the steps its summary keeps, each tool of the server
// not off, whether the pages serve theirs, the MCP servers, and every name a
// tool of this server or of the pages holds, on or off, so the name of a tool
// of an MCP server never depends on what the user turns off; then what the
// round makes of it: the endpoint and the model picked, and each tool of
// every MCP server its item does not turn off, by its own name or, once a
// tool before holds it, by its server and its name
struct turn_round {
    std::vector<endpoint>            endpoints;
    std::string                      chosen;
    std::string                      system;
    std::map<std::string, api_named> parameters;
    std::map<std::string, double>    triggers;
    std::map<std::string, int>       preserves;
    std::vector<tool>                tools;
    bool                             pages = false;
    std::vector<remote>              servers;
    std::set<std::string>            taken;
    endpoint                         e;
    std::string                      model;
    std::vector<mcp_tool>            served;
};

// the tool a call reaches, as the host runs it: a tool of this server, with
// what the user typed when it runs again, or a tool of an MCP server, by the
// name that server knows it by; the pages run theirs themselves; its
// arguments as the call wrote them, the item of tools that sets it
struct turn_tool {
    std::optional<tool>   own;
    std::optional<remote> server;
    std::string           bare;
    bool                  paged = false;
    std::string           args;
    std::string           item;
    engine_typed          typed;
};

// the question a turn asks: its kind, none when it asks nothing, its number,
// and the moment it was asked
struct turn_question {
    std::string kind;
    uint64_t    number = 0;
    double      since  = 0;
};

struct turn {
    // the conversation, the reply the turn writes, none while a line runs
    // alone, and the path up to the entry it answers
    std::string                     id;
    std::string                     entry;
    std::vector<conversation_entry> before;
    // what it awaits, and the number it awaits it by
    turn_state                      state   = TURN_DONE;
    uint64_t                        awaited = 0;
    pulse                           p;
    // the line of the user that runs alone, until its output entered
    bool                            lining = false;
    std::string                     line;
    // a turn that writes the summary of the history alone, a compaction asked
    // before the next request, and the user stopping it
    bool                            compact = false;
    bool                            asked   = false;
    bool                            stopped = false;
    // the rounds made, and how many a turn makes at most
    size_t                          round   = 0;
    size_t                          rounds  = 0;
    // the tokens the last request held once answered, none once unknown
    std::optional<double>           context;
    // the round: what it read, the names it prefixed or left out, as logged
    // once a turn, the model list it asks its endpoint, the request it sends,
    // the reply it reads, whether that reply is the summary of the history,
    // where the round sits in the entry, its calls by the index the stream
    // gives them, the tokens the endpoint counted, whether the output limit
    // cut the summary, and the seconds of the pause it waits
    turn_round                      set;
    std::set<std::string>           renamed;
    models_asked                    models;
    api_request                     request;
    reply_asked                     reply;
    bool                            summary = false;
    size_t                          at      = 0;
    std::map<int, size_t>           calls;
    std::optional<double>           usage;
    bool                            cut   = false;
    double                          pause = 0;
    // the call: which one of how many, the tool it reaches, the output of a
    // tool of an MCP server as whole lines and the budget of what the model
    // reads of it, whether the form asked comes from a tool still running,
    // and what the user answered it
    size_t                          call  = 0;
    size_t                          count = 0;
    turn_tool                       tool;
    std::optional<output_lines>     live;
    size_t                          budget = 0;
    bool                            inner  = false;
    std::string                     response;
    turn_question                   question;
};

// the pages attached to this server, which run the config tool of the pages:
// how many, once more of them came or left
size_t turn_attached(int more = 0);

// the config tool of the attached pages, as the agent of this server sees it
tool turn_page_tool();

// what went wrong, with the command that fixes it when the endpoint is the
// cause, its first letter capital unless it opens on a URL
std::string turn_explain(const std::exception & e);

// the model answers a message of the user in a conversation, as agent_answer
// tells it: the reply appended after the entry user names, the turn then
// preparing its first round; the message of what keeps it from starting
std::string turn_answer(turn &                                             t,
                        const std::string &                                id,
                        const std::function<std::string(conversation &)> & user,
                        bool                                               compact,
                        double                                             now);

// a line the user typed runs alone, as agent_command tells it, the turn
// running the config tool of this server with it
void turn_command(turn & t, const std::string & id, const std::string & input, double now);

// the tools the MCP servers t.set.servers list, as TURN_PREPARING awaits
// them: those of each server in turn, a server that fails giving the tools
// it listed last
void turn_prepared(turn & t, uint64_t n, double now, const std::vector<mcp_tool> & listed);

// the request the turn awaits the answer of, in TURN_PICKING and in
// TURN_STREAMING
const remote_request & turn_sent(const turn & t);

// the answer to the request turn_sent gives, as TURN_PICKING and
// TURN_STREAMING await it: its head, its status, what that status says and
// its headers, false when its body is not worth reading; each piece of its
// body, false once read far enough; then its end, unanswered telling why when
// no head came
bool turn_head(turn & t, uint64_t n, int status, const std::string & said, const api_headers & headers);
bool turn_piece(turn & t, uint64_t n, double now, const char * piece, size_t size);
void turn_ended(turn & t, uint64_t n, double now, const std::string & unanswered);

// the pause of t.pause seconds over, as TURN_PAUSING awaits it
void turn_woken(turn & t, uint64_t n, double now);

// the tool t.tool as it runs, as TURN_RUNNING awaits it: the output it gives
// so far; an input a tool of an MCP server asks the user for before it goes
// on, the turn then in TURN_FILLING under the same number until t.response
// holds their response and it is back in TURN_RUNNING; and what it answered,
// a tool of this server or one of an MCP server
void turn_partial(turn & t, uint64_t n, const std::string & text);
void turn_asks(turn & t, uint64_t n, double now, const std::string & input);
void turn_ran(turn & t, uint64_t n, double now, const tool_outcome & out);
void turn_served(turn & t, uint64_t n, double now, const mcp_outcome & out);

// what the host did for the turn failed, whatever it awaited: the turn ends
// on why
void turn_failed(turn & t, uint64_t n, double now, const std::string & why);

// the answer to the question the turn asks, of that kind and number: a
// verdict, the response to a form as JSON, or what a page answers as JSON,
// {"output":...,"ok":...}; the message of what keeps it from reaching the
// turn, no such question standing, empty once it does
std::string turn_answered(turn & t, const std::string & kind, uint64_t number, const std::string & answer, double now);

// the last page left: a call the pages were to run answers that none is
// attached
void turn_left(turn & t, double now);

// the user stops the turn: no call runs after it, and the reply keeps what
// settled before
void turn_stopped(turn & t, double now);
