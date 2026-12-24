#pragma once
// turn.h: one turn of the agent as it goes, a machine that starts no thread,
// reaches no socket and reads no clock: at every moment it awaits one thing,
// which its state names, of whoever hosts it; the host does that one thing,
// sends a request, waits a pause, writes the file of the conversation, runs
// a tool of its own, or waits for the user, and hands back what came of
// it under the number the turn awaits it by, with the moment it came. What comes under another number changes
// nothing, so a host is free to answer late, twice or never. The calls of
// every turn come one at a time: the host serializes them.

#include "lib/conversation.h"
#include "lib/library.h"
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

// what a turn awaits, in the order a round goes: the answer of an MCP server
// of the round asked for its tools, the servers asked one after the other;
// the models its endpoint lists, when the round reads them; the answer of the
// endpoint to the request it sends, the summary of the history first when it
// folds; the pause before the endpoint is asked again; then for each call the
// verdict of the user, the file of the conversation, the call written as sent
// in it before it reaches its tool, the tool of the host as it runs, the
// answer of the MCP server asked for the call, the form the tool or that
// server asks the user to fill, or the pages the call is theirs to run;
// nothing once done
enum turn_state {
    TURN_LISTING,
    TURN_PICKING,
    TURN_STREAMING,
    TURN_PAUSING,
    TURN_GRANTING,
    TURN_KEEPING,
    TURN_RUNNING,
    TURN_CALLING,
    TURN_FILLING,
    TURN_PAGING,
    TURN_DONE,
};

// the verdicts a user gives a call of a tool set to ask: once, always, which
// sets the tool to always, or refuse
constexpr const char * VERDICT_ONCE     = "once";
constexpr const char * VERDICT_ALWAYS   = "always";
constexpr const char * VERDICT_REFUSE   = "refuse";
constexpr const char * AGENT_VERDICTS[] = { VERDICT_ONCE, VERDICT_ALWAYS, VERDICT_REFUSE };

// the config tool of the pages attached to a host, one for all of them, the
// model seeing it while a page is attached
constexpr const char * AGENT_CLIENT_TOOL = "client_config";

// the kinds of question a turn asks: a call to grant, a form to fill, the
// lines of a call the attached pages run
constexpr const char * ASK_CALL = "call";
constexpr const char * ASK_FORM = "form";
constexpr const char * ASK_RUN  = "run";

// what one round reads of the running configuration, as it stands when the
// round starts: the endpoints, the model chosen, the system prompt, the
// parameters of every model, numbers as numbers, the tokens that compact the
// history of a model and the steps its summary keeps, each tool of the host
// not off, whether the pages serve theirs, the MCP servers, and every name a
// tool of the host or of the pages holds, on or off, so the name of a tool
// of an MCP server never depends on what the user turns off; then what the
// round makes of it: how many of its MCP servers listed their tools, the
// endpoint and the model picked, and each tool of every MCP server its item
// does not turn off, by its own name or, once a tool before holds it, by its
// server and its name
struct turn_round {
    std::vector<endpoint>            endpoints;
    std::string                      chosen;
    const char *                     chosen_by = DEFAULT_MODEL;
    std::string                      system;
    std::map<std::string, api_named> parameters;
    std::map<std::string, double>    triggers;
    std::map<std::string, int>       preserves;
    std::vector<tool>                tools;
    bool                             pages = false;
    std::vector<remote>              servers;
    std::set<std::string>            taken;
    size_t                           listed = 0;
    endpoint                         e;
    std::string                      model;
    std::vector<mcp_tool>            served;
};

// the tool a call reaches: a tool of the host, which runs it, with
// what the user typed when it runs again, or a tool of an MCP server, by the
// name that server knows it by, or the tool of the pages, which they run
// themselves; its arguments as the call wrote them, and as the conversation
// keeps them, those of a config tool with the value of every secret their
// lines write removed, and the item of tools that sets it
struct turn_tool {
    std::optional<tool>   own;
    std::optional<remote> server;
    std::string           bare;
    bool                  paged = false;
    std::string           args;
    std::string           kept;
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
    log_origin                  origin;
    // The last phase told, independent of how often the page reads a pulse.
    std::string                 reported;
    std::string                 reported_name;
    int                         reported_round = 0;
    // when the host took the request, then its head and the first of its
    // body came, none before each, reset at each attempt
    double                      sent_at        = -1;
    double                      head_at        = -1;
    double                      body_at        = -1;
    // the conversation, the first entry the turn writes (its stable id), and
    // the reply it writes now, none while a line runs alone
    std::string                 id;
    std::string                 first;
    std::string                 entry;
    // the seed the ids of the entries it writes come of
    uint64_t                    seed    = 0;
    // what it awaits, and the number it awaits it by
    turn_state                  state   = TURN_DONE;
    uint64_t                    awaited = 0;
    pulse                       p;
    // the line of the user that runs alone, until its output entered
    bool                        lining = false;
    std::string                 line;
    // a turn that writes the summary of the history alone, a compaction asked
    // before the next request, and the user stopping it
    bool                        compact = false;
    bool                        asked   = false;
    bool                        stopped = false;
    // the reply answers a message that came due, so nobody is there to answer a
    // question
    bool                        alone   = false;
    // the rounds made, and how many a turn makes at most
    size_t                      round   = 0;
    size_t                      rounds  = 0;
    // the tokens the last request held once answered, none once unknown
    std::optional<double>       context;
    // the MCP servers that failed in the turn, as they were named, and the
    // names it prefixed or left out, as logged, each once a turn
    std::set<std::string>       down;
    std::set<std::string>       renamed;
    // the MCP server asked now, for its tools or for a call
    mcp_asked                   mcp;
    // the round: what it read, the model list it asks its endpoint, the
    // request it sends, the reply it reads, whether that reply is the summary
    // of the history, where the round sits in the entry, its calls by the
    // index the stream gives them, the tokens the endpoint counted, how its
    // cache counted the prompt, whether the output limit cut the summary, and
    // the seconds of the pause it waits
    turn_round                  set;
    models_asked                models;
    api_request                 request;
    reply_asked                 reply;
    bool                        summary = false;
    size_t                      at      = 0;
    std::map<int, size_t>       calls;
    std::optional<double>       usage;
    std::string                 cache;
    bool                        cut   = false;
    double                      pause = 0;
    // the call: which one of how many, the tool it reaches, the output of a
    // tool of an MCP server as whole lines and the budget of what the model
    // reads of it
    size_t                      call  = 0;
    size_t                      count = 0;
    turn_tool                   tool;
    std::optional<output_lines> live;
    size_t                      budget = 0;
    turn_question               question;
    // the messages the user sent while it goes, in the order they came: once
    // the calls of a round ran, or the reply ends, the reply closes there,
    // the first one enters after it and the turn answers it in a new reply;
    // a turn that ends on what went wrong drops them
    std::vector<turn_waiting>   waiting;
};

inline log_context turn_context(const turn & t) {
    return { t.origin, t.id, t.first, t.entry };
}

// the pages attached to this host, which run the config tool of the pages:
// how many, once more of them came or left
size_t turn_attached(int more = 0);

// the config tool of the attached pages, as the agent of this host sees it
tool turn_page_tool();

// what went wrong, with the command that fixes it when the endpoint is the
// cause, its first letter capital unless it opens on a URL
std::string turn_explain(const std::exception & e);

// the model answers a message of the user in a conversation, from the path
// up to it, or when it compacts writes the summary of the history after any
// entry: the reply appended after the entry user names, which writes it first
// when it enters with the turn, the turn then on its first round, the ids of
// the entries it writes coming of seed; the message of what keeps it from
// starting
std::string turn_answer(turn &                                             t,
                        const std::string &                                id,
                        const std::function<std::string(conversation &)> & user,
                        bool                                               compact,
                        double                                             now,
                        uint64_t                                           seed);

// a line the user typed runs alone, the turn running the config tool of its
// host with it, its output entering after the thread, the ids of the entries
// it writes coming of seed
void turn_command(turn & t, const std::string & id, const std::string & input, double now, uint64_t seed);

// the request the turn awaits the answer of, in TURN_LISTING, TURN_PICKING,
// TURN_STREAMING and TURN_CALLING; the host takes it as it sends it, and the
// latencies of an attempt run from the first time it does
const remote_request & turn_sent(turn & t, double now);

// the answer to the request turn_sent gives, as those four states await it:
// its head, its status, what that status says and its headers, false when its
// body is not worth reading; each piece of its body, false once read far
// enough; then its end, unanswered telling why when no head came
bool turn_head(turn & t, uint64_t n, double now, int status, const std::string & said, const api_headers & headers);
bool turn_piece(turn & t, uint64_t n, double now, const char * piece, size_t size);
void turn_ended(turn & t, uint64_t n, double now, const std::string & unanswered);

// the pause of t.pause seconds over, as TURN_PAUSING awaits it
void turn_woken(turn & t, uint64_t n, double now);

// what the library owes written, as TURN_KEEPING awaits it: the library
// tells whether the file of the conversation holds it
void turn_kept(turn & t, uint64_t n, double now);

// the tool of the host t.tool.own as it runs, as TURN_RUNNING awaits it:
// the output it gives so far, then what it answered
void turn_partial(turn & t, uint64_t n, const std::string & text);
void turn_ran(turn & t, uint64_t n, double now, const tool_outcome & out);

// the time the user took on what the host itself asked them while it ran the
// tool TURN_RUNNING awaits, out of the clock of the turn
void turn_held(turn & t, uint64_t n, double ms);

// what the host did for the turn failed, whatever it awaited: the turn ends
// on why
void turn_failed(turn & t, uint64_t n, double now, const std::string & why);

// the answer to the question the turn asks, of that kind and number: a
// verdict, the response to a form as JSON, or what a page answers as JSON,
// {"output":...,"ok":...}; the message of what keeps it from reaching the
// turn, no such question standing, empty once it does
std::string turn_answered(turn & t, const std::string & kind, uint64_t number, const std::string & answer, double now);

// a message sent while the turn goes waits for it, to enter under that id, by
// who wrote it when the user did not; false once the turn is done
bool turn_waits(turn & t, const std::string & id, const std::string & text, const conversation_writer & by = {});

// a message that waits for the turn says something else, or leaves it, by
// the id it would enter under; false when none waits under that id
bool turn_rewords(turn & t, const std::string & id, const std::string & text);
bool turn_unwaits(turn & t, const std::string & id);

// the last page left: a call the pages were to run answers that none is
// attached
void turn_left(turn & t, double now);

// the user stops the turn: no call runs after it, and the reply keeps what
// settled before
void turn_stopped(turn & t, double now);
