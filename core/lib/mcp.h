#pragma once
// mcp.h: the MCP servers the agent calls, as each is asked, nothing of it
// reaching a socket: Streamable HTTP in the era each server speaks, one session per server, kept with its
// tool list while its url, key and headers stay. A server is asked for its
// tools or for a call by a machine whose state names the exchange it awaits:
// whoever hosts it sends the request of that exchange and hands back what
// comes of it. An exchange that fails closes the session, its tool list kept,
// and the next use connects again.

#include "engine/text.h"
#include "lib/conversation.h"
#include "lib/json.h"
#include "lib/remote.h"
#include "lib/reply.h"
#include "lib/tools.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

// a tool an MCP server serves: its server, its name, what it does, the JSON
// schema of its arguments
struct mcp_tool {
    std::string server;
    std::string name;
    std::string description;
    std::string input;
    // the name the model sees it by, its own or prefixed by its server
    std::string served;
    // the item of tools that sets it, <server>/<name>, so a setting stays with
    // its server whatever name the model sees
    std::string item;
};

// what a call answered: whether it went, its text, its images
struct mcp_outcome {
    bool                            ok = false;
    std::string                     text;
    std::vector<conversation_image> images;
};

// the item of tools that sets a tool of a server: the server, then the name
// it gives the tool, exa/search
std::string mcp_item(const std::string & server, const std::string & name);

// the name of a tool of a server prefixed by its server
std::string mcp_prefixed(const std::string & server, const std::string & name);

// the name the model sees a tool of a server by, the names before it taken:
// its own, or prefixed once one before holds it, which it takes in turn;
// none once that one is taken too, or is no name a model API takes: letters,
// digits, _ and -, TOOL_NAME_MAX at most
std::string mcp_unique(std::set<std::string> & taken, const std::string & server, const std::string & name);

// the tools a server lists as the source of the tools module names them: the
// group of the server, each tool by its item, and why the server failed,
// when it did, the tools then those it listed last
engine_group mcp_group(const std::string & server, const std::vector<mcp_tool> & tools, const std::string & error);

// what a tool of a server no name could serve is told: left out, the name it
// would have borne taken or no name a model API takes
std::string mcp_left_out(const std::string & server, const std::string & name);

// the tools a server listed last while its url, key and headers stay, none
// from a server never listed
std::vector<mcp_tool> mcp_kept(const remote & r);

// why a server failed to open or to list since, kept the same way, empty when it
// did not, none when it was never asked
std::optional<std::string> mcp_why(const remote & r);

// what a server said of itself as its session opened, its serverInfo as JSON,
// kept the same way, empty for one never reached
std::string mcp_said(const remote & r);

// the tools of every MCP server as KiSS remembers them, asking none
std::vector<engine_group> mcp_known(const engine_reader & config);

// the request a server sends for the user to answer, and the one mode of it
// KiSS answers; what the response of the user says, with its content or without
constexpr const char * MCP_ELICITATION = "elicitation/create";
constexpr const char * MCP_FORM_MODE   = "form";
constexpr const char * MCP_ACCEPT      = "accept";
constexpr const char * MCP_CANCEL      = "cancel";

// the fields of a form KiSS answers: a text, a yes
constexpr const char * MCP_TEXT_FIELD = "string";
constexpr const char * MCP_YES_FIELD  = "boolean";

// the headers of the protocol, and the keys of the envelope a request of the
// 2026-07-28 era carries in its _meta
constexpr const char * MCP_SESSION_HEADER    = "Mcp-Session-Id";
constexpr const char * MCP_VERSION_HEADER    = "MCP-Protocol-Version";
constexpr const char * MCP_METHOD_HEADER     = "Mcp-Method";
constexpr const char * MCP_NAME_HEADER       = "Mcp-Name";
constexpr const char * MCP_VERSION_META      = "io.modelcontextprotocol/protocolVersion";
constexpr const char * MCP_CLIENT_META       = "io.modelcontextprotocol/clientInfo";
constexpr const char * MCP_CAPABILITIES_META = "io.modelcontextprotocol/clientCapabilities";

// the partial results of a call of the 2026-07-28 era (SEP-2998): the
// capability a client declares, the key of the _meta of its call that names
// them, the notification each comes in, its text blocks appended to the
// output shown so far, the result of the call taking its place
constexpr const char * MCP_PARTIAL_RESULTS = "partialResults";
constexpr const char * MCP_PARTIAL_TOKEN   = "partialResultToken";
constexpr const char * MCP_PARTIAL_RESULT  = "notifications/tools/partial_result";

// forgets every server the configuration no longer names, its tools with it
void mcp_forget(const words_t & named);

// a session with a server: what it was opened with, whether it stands, the
// era the server speaks, its id in the 2025 era, what the server says of
// itself as its session opens, its serverInfo as JSON, and the tools of the
// server; a session that fails stops standing and keeps its tools
struct mcp_session {
    std::string           signature;
    bool                  open   = true;
    bool                  modern = false;
    std::string           id;
    std::string           says;
    std::vector<mcp_tool> tools;
    // why the server failed to open or to list since, if it did
    std::string           why = {};
};

// one exchange with a server: the request it sends, a POST of a JSON-RPC
// message, whether that message is a notification, which awaits no answer,
// and what came of it so far: the status it answered, none before its head,
// the session id the server gave, whether its body is a stream of events,
// that body when it is none, the events of one that is, and the answer once
// found, the first event that holds a result or an error
struct mcp_exchange {
    remote_request sent;
    bool           notification = false;
    int            status       = 0;
    std::string    given;
    bool           streamed = false;
    std::string    all;
    api_events     events;
    json_doc       found;
};

// what a server asked awaits, in the order it goes: its answer to
// server/discover, which tells its era; in the 2025 era its answer to
// initialize, then to the notification that follows it; its answer to
// tools/list, page by page; its answer to tools/call; the response of the
// user to an input that answer asks for, the call going again with it; its
// answer to a request read as it is; nothing once done
enum mcp_state {
    MCP_DISCOVERING,
    MCP_INITIALIZING,
    MCP_INITIALIZED,
    MCP_LISTING,
    MCP_CALLING,
    MCP_ASKING,
    MCP_READING,
    MCP_DONE,
};

// a server as it is asked, for its tools or for a call: what it awaits, the
// exchange it awaits the answer of, the session it uses or opens, the cursor
// of the page of the tool list it asks; whether it is asked a call, the name
// its server knows the tool by, its arguments, the token of its partial
// results, the inputs the server asks the user for, each by its key, the
// responses the user gave so far, and the state the server wants back with
// them; or the method of a request read as it is; then what came of it once
// done: the tools of the server, what the call answered, the result of the
// request read, JSON
struct mcp_asked {
    remote                server;
    mcp_state             state = MCP_DONE;
    mcp_exchange          exchange;
    mcp_session           session;
    std::string           cursor;
    // the pages of the tool list asked so far, by their cursor
    std::set<std::string> pages;
    // the number of this ask among those of every server
    uint64_t              asked = 0;
    bool                  calls = false;
    std::string           name;
    std::string           args;
    uint64_t              token = 0;
    api_named             inputs;
    api_named             responses;
    std::string           held;
    std::string           method;
    std::vector<mcp_tool> tools;
    mcp_outcome           outcome;
    std::string           result;
};

// a server asked for its tools: done at once while its session stands, else
// the session opens first, the era of the server found, its tools listed
mcp_asked mcp_ask(const remote & r);

// a server asked for its tools again, whatever session stands
mcp_asked mcp_list(const remote & r);

// a server asked for a call of a tool, its arguments a JSON object: the call
// goes at once while its session stands, else the session opens first
mcp_asked mcp_ask(const remote & r, const std::string & name, const std::string & args);

// a server asked a request that takes no parameter, resources/list, its
// result read as the server answers it: the request goes at once while its
// session stands, else the session opens first
mcp_asked mcp_read(const remote & r, const std::string & method);

// the head of the answer to the exchange a server asked awaits: its status,
// what that status says, its headers; false when its body is not worth
// reading, a notification the server took
bool mcp_head(mcp_asked & m, int status, const std::string & said, const api_headers & headers);

// a piece of the body of that answer, partial taking the text of each partial
// result a call of the 2026-07-28 era names, as it comes; false once the
// answer is found
bool mcp_piece(mcp_asked & m, const char * piece, size_t n, const tool_partial & partial);

// the exchange ended, unanswered telling why when no head came: the server
// awaits its next exchange, or the user, or is done; throws why the server
// fails, done then, its session closed
void mcp_end(mcp_asked & m, const std::string & unanswered);

// the input MCP_ASKING awaits the response of the user to, as JSON, a form
// whose fields are text or yes
const std::string & mcp_input(const mcp_asked & m);

// the response of the user to that input, as JSON,
// {"action":"accept","content":{...}} or {"action":"cancel"}: the next input
// is awaited, or the call goes again with every response
void mcp_answered(mcp_asked & m, const std::string & response);
