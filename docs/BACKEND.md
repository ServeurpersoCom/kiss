# KiSS server

The reference of `server/`: one binary, `server`, that hosts the core on a machine and runs
commands, views, edits and creates files there, for KiSS or any other MCP client. [CORE.md](CORE.md)
holds what every host shares: the CLI, the configuration, the firewall, the conversations, the turn
of the agent.

## Commands

What the server adds to the tree of CORE.md, the keys at their reset value.

```
commands
  show logging                      the last lines of the log
  exit, quit                        the console only: stop the server

modules
  server
    listen-address <address>        127.0.0.1
    listen-port <1..65535>          8089
    hostname <word>                 the host name of the machine, the prompt and the prefix of
                                    every tool name
    key <secret>                    none, the bearer key of its clients, required off loopback
    working-directory <path>        the start directory, administrator only
    log-level error|info|debug      debug
    log-buffer <bytes>              65536, the log show logging keeps
    log-proxy <ip>                  none, trust X-Real-IP from this peer only, administrator only
  shells
    command <name> <line>           bash, zsh, powershell, pwsh, where found: the command line that
                                    runs a script read on stdin, administrator only
    timeout <name> <seconds>        290, a call runs at most
  files
    shell <name>                    none, this machine: the shell whose machine the tools on files
                                    act on, administrator only
    max-load <bytes>                52428800, a file loaded whole
    max-megapixels <count>          100, decoded at most
    max-dimension <pixels>          1920, the longest side sent
    jpeg-quality <1..100>           85, of a JPEG made again
  proxies
    url <name> <url>                a server proxied at proxy/<name>
    key <name> <secret>
    auth-header <name> <Header[: Scheme]>
                                    Authorization: Bearer
    headers <name> <Name: value; ...>
    timeout <name> <seconds>        300, it stays silent at most

tools
  <hostname>_server_config          description lines
  <hostname>_server_<shell>         description command
  <hostname>_server_view            description path [view_range]
  <hostname>_server_str_replace     description path old_str new_str
  <hostname>_server_create_file     description path file_text
```

## The server

`server` is an MCP server over Streamable HTTP and a process launcher. One runs on each machine that
works for the model: a GPU server, a Windows box, a laptop. A KiSS page drives as many as its
`client.conf` names, each under its own name, so the page never changes when a machine joins.

The C++ holds mechanisms only: HTTP, MCP, the process layer of each OS, decoding and truncation of
output, the security checks. Every behavior is data in the startup-config: which shells exist, how
each one starts, its limits, the working directory. A new shell, a remote host or a container is a
line of configuration, never a rebuild.

The binary also serves the KiSS page, so one download gives a working harness: start `server`, open
`http://127.0.0.1:8089/`.

## The repository

```
webui/                     the page, as FRONTEND.md describes it
core/                      the core, as CORE.md describes it
server/main.cpp            the start: options, prompts, defaults, startup-config, console, listener
server/prompts.json        what a model reads of the server: its tools, its modules
server/engine/             how the server hosts the engine: ask, its sources asked in threads,
                           outside the lock; folder, its configurations as a directory
server/commands/           one file per command of the server alone: show logging, show version
server/modules/            one file per module of the server alone: server, files, shells,
                           proxies
server/sources/            one file per module whose items come over the network, registered by
                           existing, apart from the module, which never reaches the network
server/tools/              one file per tool source, registered by existing
server/mcp/                the MCP: the entry of both eras, the JSON-RPC answers, the methods
server/lib/listener.cpp|h  the socket, moved by the batch that changes its address or port
server/lib/http.cpp|h      the routes and the checks of Host, Origin and the key
server/lib/proxy.cpp|h     the proxy of the servers the proxies module names
server/lib/console.cpp|h   the console of the interactive mode, opened on a terminal in the
                           foreground
server/lib/term.h          the terminal of the console, per OS: raw mode, a key, the width
server/lib/log-server.cpp|h the UTC clock, stderr and the last lines of the server
server/lib/job.cpp|h       spawn, pipes, tree kill, per OS
server/lib/base64.cpp|h    bytes as base64 text and back
server/lib/file.cpp|h      the files the tools on files reach: a path, a text loaded whole, a write
                           in place, a string found; a file the server keeps, replaced whole
server/lib/place.cpp|h     the place the tools on files act on: this machine, or the one a shell
                           reaches
server/lib/store.cpp|h     the files of the conversations, one each in conversations/, read
                           once, then written and removed as the library owes them
server/lib/changes.cpp|h   the wait of the streams of sync for the library to change
server/lib/sync.cpp|h      the conversations over HTTP: the stream of events of a page, and its
                           actions
server/lib/agent.cpp|h     the agent: the host of the turns, each on its own thread, doing the
                           one thing its turn awaits: a request sent, a pause, the file of the
                           conversation written, a tool of the server run, the user awaited
server/lib/clock.cpp|h     the one clock of the server: the time of the machine, never going back
server/lib/random.cpp|h    the chance of the server: the seed a turn derives its ids from, the id
                           of what enters outside a turn
server/lib/api.cpp|h       the client of every remote server: the one request a turn or a
                           source has sent, whatever asks it, and what stops it
server/lib/image.cpp|h     an image as a model is sent it: sized, turned, resized, made a JPEG
server/lib/prompts.cpp|h   the texts of prompts.json, read once
server/lib/utf8.h          the UTF-8 boundary of Windows: argv, fopen
server/lib/quit.cpp|h      the end of the process: the work in flight stopped, its threads joined
server/tests/factory.h     the factory configuration a law runs on, on a port free on the machine
server/tests/engine.cpp    the laws of the engine as the server hosts it: its files, the keys of
                           its administrator, its sources, built and run with the server
server/tests/files.cpp     the laws of lib/file.cpp, built and run with the server, a broken law
                           failing the build
server/tests/mcp.cpp       the laws of lib/mcp.cpp, its exchanges sent to a server of the test,
                           built and run the same way
server/tests/agent.cpp     the laws of lib/agent.cpp, a turn against an endpoint and MCP servers of
                           the test, built and run the same way
server/tests/place.cpp     the laws of lib/place.cpp, this machine and a POSIX shell answering the
                           same, built and run the same way
server/tests/http.cpp      the laws of the admission of a request, against the server listening on
                           loopback, built and run the same way
server/server.conf         the factory configuration the binary embeds
server/client.conf         the client.conf the server serves when its directory has none
vendor/                    cpp-httplib, LibreSSL for the TLS of Windows, yyjson, stb
public/                    index.html.gz, the page the binary embeds
cmake/xxd.cmake            embeds a file as a C array
cmake/version.cmake        the git commit of the build
CMakeLists.txt             the core and the server, built without npm, into build/server
buildwebui.sh              builds the core as WebAssembly and the page in webui/, gzipped into
                           public/, optional, first
build.sh                   builds the server with CMake alone
build.cmd                  the same on Windows, with Visual Studio Build Tools and Ninja
format.sh                  clang-format over the C++, vendors excluded
```

Every file has one source: the binary embeds `server/client.conf` and `server/server.conf` as they
are. `public/index.html.gz` is the one built file under git, so a C++ developer builds the server
with CMake alone; the page build writes it, gzipped deterministically.

The stb headers of Sean Barrett, which llama.cpp uses as well, decode, resize and encode images;
their implementations compile once in `vendor/stb/stb.c`, the decoder reading PNG, JPEG and GIF
only.

There is no process library in the vendors. sheredom/subprocess.h, which llama.cpp uses, offers no
process group on POSIX and no Job Object nor suspended start on Windows, so it kills the direct
child only and grandchildren outlive a timeout. `job.cpp` owns that layer.

## Configuration

The configuration runs on the engine of the core, as CORE.md describes it. The server gives it one
layer, the factory configuration `server/server.conf`, embedded in the binary.

Two roles send batches. The administrator writes the startup-config and the console, and no firewall
guards them but the confirmation of an `erase`: on the console `Erase running-config? [confirm]`,
Enter erasing and any other key leaving it undone, `% nothing done`. An MCP client, the agent of the
server and an attached page run the config tool, whose lines a model may write. The console masks
nothing typed, so it asks no secret: a line that leaves one out answers `% server key misses its
value`.

Where commands run is the administrator's alone: `shells command`, which shell exists and what it
starts, the host or a container, a VM, a machine it reaches, `files shell`, the machine the tools on
files act on, and `server working-directory`, which a relative path of such a command line reads on
the host, a volume it mounts, a key it names. A batch of an MCP client that changes one of them,
whatever line changes it, is refused whole: `shells command bash is the administrator's -> the
startup-config or the console`. The configuration the next start runs is held the same way: a
`write`, a `copy` to the startup-config or an `erase startup-config` that would change one of them
there is refused. So neither a model nor anyone holding the key of the server brings a shell back to
the host.

A batch that changes the address or the port binds its socket before it applies, the last step that
may refuse it: the new address binds beside the one served, or, when the two overlap, a wildcard on
either side, once the one served let the port go. An address that does not bind refuses the batch
whole, the server listening where it did.

### The startup-config

It is `configs/startup-config.conf` of the directory the server starts in, `configs` the folder of
every configuration it keeps, `<name>.conf` each, or the folder `--configs` names: beside the binary
wherever it is unpacked, relative, so a server moves with its directory; git ignores it at the root
of the repository during development. Several servers run on one machine from several directories,
or on several machines from one shared folder, each with a directory of conversations of its own. A
server that finds no folder but a `server.conf`, where the startup-config lived before, says where
to move it and stops.

### One file for every machine

One startup-config serves every machine: it is copied unchanged to `forge`, `studio` and `nomad`.
What differs from one machine to another is found on each, never written per OS: a shell whose
program is not found on the PATH stays out, the log and `show shells` saying which, `! shell zsh
left out, zsh is found nowhere`, `! shell bash runs /usr/bin/bash`. The factory configuration
therefore lists every candidate shell and each machine serves the ones it has.

### The factory configuration

`server/server.conf` holds only what differs from the reset values: the shells, a command line each,
and the tools of the server, which its own agent uses without asking.

```
set shells command bash bash -s
set shells command zsh zsh -s
set shells command powershell powershell -NoProfile -NonInteractive -Command "<boot>"
set shells command pwsh pwsh -NoProfile -NonInteractive -Command "<boot>"
set tools use bash always
set tools use config always
set tools use create_file always
set tools use powershell always
set tools use pwsh always
set tools use str_replace always
set tools use view always
set tools use zsh always
```

Every shell runs at the reset value of its other key, `timeout` 290 seconds, until a line sets its
own. `<boot>` stands for the PowerShell bootstrap below, written in full in the file. A machine that
must not serve a shell of the factory configuration takes it back, `no shells command powershell`.

Each machine serves the shells it has: bash on Linux, zsh and bash on macOS, Windows PowerShell 5.1
on Windows, and PowerShell 7 wherever it is installed; on Windows the bash of Git Bash or of WSL
joins when its program is on the PATH.

A command line splits into arguments on spaces, double quotes grouping. On Windows it reaches
`CreateProcessW` unchanged, which is the command line Windows expects.

## Conversations

The conversations live in `conversations/` of the directory the server starts in, or the directory
`--conversations` names, a file each, `<id>.json`, in the format the page exports. The server reads
them all as it starts; a file that does not read is logged and left out. Copying a file out exports
a conversation, copying one in imports it at the next start. Two servers never share a directory of
conversations: each reads it once and writes it alone.

The server alone changes a conversation, at once in its memory, and tells every page that follows
it. The files follow as a page does: one writer writes each file the conversations owe, whole,
through a file beside it renamed over it, so a change never waits for its file. While a turn goes,
its file only gains a line before each call, `{"entry":"<id>","at":<n>,"rounds":[...]}`, the rounds
of its reply from one of them on, which reading the file puts in place of those it held from there;
the turn that ends has it written whole again. A line a crash cut is left out, the file standing as
before it. A file that is not written is an error of the log and a state of its conversation, told
to every page until a write of it goes. Files already on disk stay as they are until written again,
and a value stored as `<removed>` cannot be recovered from them.

### Over HTTP

The events and the actions of CORE.md live under `/conversations`, behind the key of the server as
the MCP is, `Authorization: Bearer <server key>`, 401 without it, and the same CORS. Nothing else of
the server serves a conversation.

`/conversations/events` is a WebSocket. A browser sets no header on one, so its first message holds,
as JSON, the headers a request would carry, the key among them, `{"Authorization":"Bearer <server
key>"}`; the server closes a stream it refuses with 1008, policy violation, and why. Every next
message is the server's: events, one JSON object per line, an empty message after 15 seconds without
one, so a page that hears nothing for 45 seconds knows its stream gone and opens another; the server
pings every 15 seconds and lets go of a page that answers neither of two pings in a row. A WebSocket
counts in none of the six connections a browser opens to a site in HTTP/1.1, which all its tabs
share, so no number of pages blocks another. The stream ends when the page leaves, when the listener
moves and when the server stops: the server sends its Close, and lets go of a page that does not
answer it within a second.

`POST /conversations/<action>` takes the body of an action. One more action is of the server alone:
`complete`, `{line, id?}`, answers `{words}`, the words that complete a line being typed, in the
conversation named when it is typed in one, as Tab and `?` of the console.

| Status        | When                                                                                                  |
| ------------- | ----------------------------------------------------------------------------------------------------- |
| 204           | applied                                                                                               |
| 200 `{id}`    | applied by `send` or `command`, with the conversation it went in                                      |
| 200 `{words}` | `complete`                                                                                            |
| 400           | a body that does not hold: not JSON, a field missing or of the wrong kind, an entry of the wrong role |
| 404           | a conversation or an entry the server does not hold                                                   |
| 409           | one of the conflicts CORE.md lists                                                                    |
| 500           | a turn that does not start                                                                            |

Every refusal tells why in its body, one line of text. The log names each action and its
conversation, never its body.

### The agent

The server runs the turns with no browser open, each on its own thread, which does the one thing its
turn awaits. It calls the tools of the server directly, each by its own name, `bash`, `view`,
`config`: `forge_server_bash` is how a client sees it. So the factory configuration sets them to
`always` for every machine, and a tool of another server stays on `ask`.

Every stream is an attached page. While one lasts, the agent calls the config tool of the pages as
well, `client_config`, one tool for all of them, on `ask` until `set tools use client_config
always`: a page is a machine of its own, whose configuration this server never reads, and the pages
of one user share their configuration by running the same lines. Granted, every page following the
conversation runs them, on its own engine with the rights of a model, asking its user what they ask
on that page; the first page to answer settles the call, the question then withdrawn from every
page, which stops a run that waits there. Once the last page leaves, the call answers `No page is
attached`, and the tool leaves the next round.

A server that fails is logged once, a prefixed name once a turn:

```
[MCP] 2026-12-23T09:02:00.000Z error 192.0.2.1 req=12 c=abc t=def Listing exa failed cached=3 why=https://mcp.exa.ai/mcp does not answer: Connection refused
[MCP] 2026-12-23T09:02:00.100Z info 192.0.2.1 req=12 c=abc t=def MCP server twin: tool config served as twin_config
```

## Running

`server` takes three options, each a place it starts on, a relative path read from the directory it
starts in, an absolute one as it is:

```
--configs <dir>        the folder of the configurations kept, configs by default
--client-conf <file>   the site configuration served at /client.conf, client.conf by default,
                       else the one the binary embeds
--conversations <dir>  the conversations, conversations by default
```

Any other argument prints the usage and exits 1. Its stdin tells how it runs: a terminal it runs in
the foreground of opens the console; anything else, `/dev/null` under systemd, a Windows service,
`nohup`, `< /dev/null` or a start with `&` from a shell, runs it as a daemon that leaves stdin
alone.

The server stops as SIGINT or SIGTERM does, through `main` like any program: the listener lets its
port go, every request out ends as httplib stops its client, at whatever step it stands, a turn
stops as a page stops it, a call ends as its client leaves, every stream of a page closes, the
console clears its line and gives the terminal back as it found it, then every thread the server
started is joined before its statics go.

### The log

The server writes one line per event to stderr: its component, UTC time to the millisecond, level
and source, then what the core or a module of the server tells. A source is an IPv4 or IPv6 address,
`console`, or `-` when no client owns the event. `req` numbers the incoming requests for the
lifetime of the server; follow `c` across a conversation and `t` across a turn. An action from a
second page has its own address and request number, and a queued message keeps its sender until its
reply starts, with the same turn and a new `reply` entry. A batch of writes can serve several
clients, so each file carries its conversation alone.

```
[Sync] 2026-12-23T09:00:00.000Z info 2001:db8::8 req=7 Action send
[Core] 2026-12-23T09:00:00.002Z info 2001:db8::8 req=7 c=abc t=def Reply started
[Core] 2026-12-23T09:00:00.060Z debug 2001:db8::8 req=7 c=abc t=def round=1 phase=waiting name=e at=58ms
```

`set server log-level` changes the detail at once, each level including the preceding ones:

- `error` records what is refused and what fails for good.
- `info` adds actions, turns, round summaries, retries, tools and configuration changes.
- `debug`, the default, adds the access line of each request, phase transitions and storage
  operations. An access line is written before the body: its `headers` is the time until the headers
  were ready, and a WebSocket has none.

`show logging` returns the same lines, whole, within `server log-buffer` bytes; `set server
log-buffer 0` clears the buffer and stops retention, stderr going on. Each line has the secrets
masked, control characters replaced and what follows the time bounded to 1024 bytes. The buffer may
contain addresses and conversation identifiers and is available to callers allowed to run `show
logging`.

The source is the socket peer. Behind a reverse proxy, `set server log-proxy 127.0.0.1` takes it
from `X-Real-IP`, the peer retained as `via`: enable it only if the proxy overwrites that header on
every request and only that proxy can connect from the trusted address. Missing, repeated or invalid
values leave the peer alone. The setting affects logging only.

### The console

The console is the interactive mode, as the console port of a Cisco router: the prompt names the
server, each line runs as a batch of the administrator, and the log passes above the line being
typed, which it never cuts.

```
[Server] 2026-12-23T09:00:00.000Z info - KiSS Operating System, server 5633ee7 (2026-10-11) on linux
[Server] 2026-12-23T09:00:00.001Z info - Listening on http://127.0.0.1:8089
forge# show version
! KiSS Operating System
! server forge 5633ee7 (2026-10-11) on linux
forge# set server listen-port 9000
[Engine] 2026-12-23T09:01:00.000Z info console Configured by the administrator
forge# copy run start
! copied running-config to startup-config
```

The line is edited as in a shell, and completes as IOS does, from the words the engine reads:

- Tab completes the word when one word fits, else the start every fitting word shares, else lists
  them: the words of the engine, the items set and those their sources serve, the filters after a
  pipe, and for a value its current one, a secret aside, and the items of the module it names, `chat
  model` the models, `files shell` the shells; `?` lists what may follow, or the words the word
  typed starts, and leaves the line as it is. Ctrl-V types the next key as it is, a `?` in a value.
- Left and Right, Home and End or Ctrl-A and Ctrl-E move; Backspace and Delete erase a character,
  Ctrl-U the line before the cursor, Ctrl-K the line after it; Up and Down walk the history.
- `exit` and `quit`, Ctrl-C, and Ctrl-D on an empty line stop the server. They are words of the
  console, not of the CLI, so no MCP client can stop it.

A `show` waits for the sources of `models` and `tools`; completion never does: it offers what they
served last and asks them again in the background, so a source slow or down never holds a Tab, and
its answer completes the words typed next. The engine keeps their answer ten seconds for the same
configuration, the time a line takes to type. A page attached completes and shows from this server
as a page alone does from itself.

## Tools

A tool name is `<hostname>_server_<tool>`: `forge_server_bash`, `studio_server_powershell`,
`nomad_server_zsh`, the machine, then its role, then the tool, so a model never takes a tool of a
server for one of a page. The hostname is by default the one of the machine, lowercased with every
character outside `[a-z0-9]` made `_`, which keeps the name valid for every model API. Two machines
never collide, and KiSS filters a tool by its name with `set tools use <tool> never`.

A description is short: what the tool does and the machine it acts on, `Run a bash command on
forge`. A cut output, a timeout or a resized image, the result tells. Only the hostname changes it,
so the tool list stays the same from turn to turn and the prompt cache of the model holds. Every
text a model reads of the server lives in `server/prompts.json`, as every one of the page lives in
`webui/src/prompts.json`: each tool with its description and the JSON Schema of its arguments,
`{hostname}`, `{platform}`, `{shell}` and `{modules}` standing for what only the running server
knows, and each module with what it sets. A module that has no text there stops the server as it
starts. The server embeds `webui/src/prompts.json` too: `client_config` is the config tool of the
page, its description read from there, `{page}` naming every attached page where a page names itself
this chat page.

Every tool takes `description` first, why the call is made, then what it does: its schema lists it
first and says so, for a model to write the why before the what. A model still writes its arguments
in the order it likes, so KiSS shows `description` on a folded call by its name, wherever it stands:
`display preview-argument description` is its default, which `tools preview-argument <tool>`
overrides for one tool. The schema of a tool is its law, as JSON Schema reads it: a key outside it,
a required key missing, a string property given something else, or a string shorter than its
`minLength` refuses the call before it runs, with `Unknown argument <key>`, `<Key> argument
required` or `<Key> argument is not a string`, so a misnamed argument never runs as if it were
absent. A string the tool needs is never empty because its schema says `minLength` 1, and a string
that may be empty says nothing.

A result is plain text in sentences, no prompt and no `!`: the CLI is the config tool alone. The
model wrote the call and keeps it in its context, so a result never echoes it.

### Shell tools

One tool per shell item that starts. Its arguments are `description` and `command`, the command to
run, which the shell reads on stdin. The result is the output, then its last line, the exit code and
the duration:

```
hello
Exit code 0 (12 ms)
```

A code other than 0 marks the result as an error, as do `Killed after 290 s`, `Cancelled` and
`Cannot start <command>: <reason>`. The run ends after the `timeout` of the item; the model has no
timeout of its own to set.

### The view tool

`<hostname>_server_view` takes `description`, `path`, relative to `server working-directory` or
absolute, and `view_range`, the lines `[start, end]` of a text file, from 1, `end` -1 for the last.
It gives the model what a shell gives badly, an image it sees and a text it can cite by line. With
`view` on `always` and every other tool on `never` in KiSS, a machine is open to the model for
reading only.

- A directory lists every entry two levels deep, sorted by path, each with the size of all it holds,
  as `find` and `du -sh` would: hidden entries and the content of `node_modules` stay out. The last
  line counts the entries.
- A PNG, JPEG, GIF or WebP image, known by its first bytes, comes back as an image block. A JPEG
  that fits `files max-dimension` goes as it is, and an opaque PNG that fits too when it weighs less
  than its JPEG, as a drawing or a screenshot does. Any other image is made a JPEG of `files
  jpeg-quality` that fits it: resized in linear light with the same scale on both sides, turned as
  its EXIF says, a transparent one laid on white. A text block before it tells the image read and
  the image sent, `Image image/png 6000x4000, 47087504 bytes, sent as image/jpeg 1920x1280, 292632
  bytes`, so the model knows what it sees. A WebP goes as it is when it fits, and is refused when it
  does not.
- Before anything decodes it, an image is refused past `files max-load` bytes, or when its header
  declares more than `files max-megapixels` megapixels, so neither a huge file nor a small one that
  inflates holds the memory of the machine. A photo of 50 MB reaches the model in a few hundred KB,
  well within the 5 MiB a request may weigh on the Hugging Face router.
- A text file comes back with numbered lines, `N<tab>line`, then `300 lines`, or `Lines 10-20 of
  300` for a range. Past `tools max-output`, the head and the tail stay, as for a shell. On the
  machine of the server the file streams through, so its size costs time and never memory; through
  `files shell` it loads whole, up to `files max-load` bytes.
- Another binary file, one with a NUL byte near its start, is refused with `Binary file`.

### The str_replace and create_file tools

A shell writes a file through a heredoc, whose quoting differs from bash to PowerShell and breaks on
the text it carries. These two tools write the bytes of a JSON string as they are, the same on every
OS, and a model trained on `str_replace` and `create_file` calls them as it learned them. Both take
`path` as `view` does, a path holding a NUL refused with `Path holds a NUL byte`, as every OS would
cut it to another path. They write in place: the mode, the owner and the links of a file stay, and
an error of the disk on the way, a full one, can leave the file partial, the call failing with
`Cannot write the file: <reason>`.

`<hostname>_server_str_replace` takes `description`, `path`, `old_str` and `new_str`, all four
required, so a model that forgets `new_str` is told so and a deletion is a `new_str` written empty.
The file loads whole, up to `files max-load` bytes, and `old_str` must occur in it exactly once,
byte for byte: a CRLF file takes an `old_str` in CRLF. The result says where the change went, so the
model can view the lines around it:

```
Replaced at line 42 of src/main.cpp, 18 -> 25 bytes
```

`Not found in <path>` and `Found 3 times in <path>, old_str must be unique` change nothing, nor do
`Binary file` and `File larger than <limit> bytes`.

`<hostname>_server_create_file` takes `description`, `path` and `file_text`, makes the directories
the path needs and writes the file whole, over the one already there: `Created src/new.cpp, 12
lines, 345 bytes`, or `Overwrote` when it existed. `file_text` may be empty: `Created .gitkeep, 0
lines, 0 bytes`.

### The config tool

`<hostname>_server_config` takes `description` and `lines`, runs the lines as a batch and answers
with its output and its change, under the firewall of CORE.md. Its description lists every module
with its keys and what it sets, from the modules themselves and `prompts.json`, so the model knows
the server before it reads a line of it. KiSS configures every backend from the page through it, and
any other MCP client gets the same CLI.

What a batch asks, an MCP client answers in a form, MCP elicitation of the 2026-07-28 era: the batch
applies nothing, and the call answers `input_required` with one text field per secret, its message
naming the url each goes to, and one yes per change to let. The client asks the user and calls again
with the values in `inputResponses`, out of the context of the model; the batch runs again with
them. The server keeps nothing between the two calls. A batch that asks for more than a secret asks
it all in that form, under one question:

```
Allow this change of the KiSS server forge?
let proxy/b proxy https://b.example/mcp, proxies key b with it
copy running-config to startup-config
set tools use exa/web_search_exa always
```

A client that takes no form, every client of the 2025 era, is told the secret goes in the
startup-config or on the console. The text every tool answers goes through the keychain, so a shell,
`view` or `show logging` never hands a key on. A line the startup-config refuses is logged by its
number, never by its text: `startup-config skips line 4: unterminated "`.

## The shell contract

The server starts the command line of the item with one pipe as stdin and one pipe shared by stdout
and stderr. It writes the script as UTF-8 without BOM, closes stdin, and reads the merged output to
end of file. The result is the output, its total size, whether it was truncated, and the exit code.

Every shell takes the script on stdin, so one mechanism serves bash, zsh, PowerShell, a remote shell
through ssh and a shell in a container.

### PowerShell

PowerShell reads stdin line by line by default, which breaks multiline blocks. The bootstrap reads
the raw bytes of stdin, decodes them as UTF-8 and evaluates the whole script at once:

```
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false); $m = New-Object IO.MemoryStream; [Console]::OpenStandardInput().CopyTo($m); Invoke-Expression ([Text.Encoding]::UTF8.GetString($m.ToArray()) + [char]10 + 'if (-not $?) { if ($LASTEXITCODE) { exit $LASTEXITCODE }; exit 1 }')
```

The appended last line returns the exit code of a native program that ends the script, and keeps an
empty script valid. The bootstrap uses single quotes only, so it fits in a double quoted value.

The contract holds on Windows PowerShell 5.1, the floor of KiSS, as measured by `shells.ps1` on
Windows 10 19045 and Windows 11 26100: multiline blocks, here strings, CRLF scripts, UTF-8 in and
out including `Write-Host` and native programs, `exit N`, `throw`, parse errors, stderr merged
without CLIXML, a native program reading stdin to its end, 20000 lines, and a timeout ending the
whole tree.

### Processes

- POSIX: `posix_spawn` with `POSIX_SPAWN_SETPGROUP`, the child leads its own process group, and a
  timeout or a cancel sends `SIGKILL` to the group.
- Windows: `CreateProcessW` suspended with `CREATE_NO_WINDOW`, assigned to a Job Object with
  `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, then resumed, so no descendant starts outside the job; a
  timeout or a cancel closes the job.

### Output

- Valid UTF-8 passes unchanged. On Windows, output that is not valid UTF-8 is decoded from the OEM
  code page of the machine (`GetOEMCP`), since some native programs write it whatever the console
  says. Each run of bytes that stays invalid becomes one U+FFFD, so the JSON is always valid and a
  binary output stays close to the size read.
- Past `tools max-output`, the server keeps the head, where the command shows what it does, and the
  tail, where builds report their errors, both cut on line ends, and writes between them one line,
  `Long output with N bytes hidden from context`. The pipe is drained to the end either way, so the
  child never blocks on a full pipe.

### Long calls and cancel

A `tools/call` answers as an SSE stream. While the process runs, the server writes an SSE comment
every second: proxies keep the connection open, and the first write that fails means the client is
gone, the user pressed Stop, so the server ends the tree. One mechanism, nothing to track. Both eras
of the SDK abort that stream on a cancel. A client that does not accept SSE gets plain JSON, and the
tree ends once its socket closes.

A client of the 2026-07-28 era that declares `partialResults` among its capabilities and names a
`partialResultToken` in the `_meta` of its call also gets the output of a shell as it comes, its
whole lines up to `tools max-shown` bytes, then a line that says the rest shows once the call ends,
each a `notifications/tools/partial_result` on that stream before the result
([SEP-2998](https://github.com/modelcontextprotocol/modelcontextprotocol/pull/2998)), its secrets
sealed as the result seals them. The result keeps `tools max-output` bytes, its head and its tail: a
client that drops every partial result misses nothing of it.

A reverse proxy notices a client gone at its own pace: through Apache the tree ends a few seconds
after the Stop.

A shell runs 290 seconds at most by default and KiSS waits 310 on a call, `mcp timeout`: ten below
300 on one side, ten above on the other. The server ends the run first and the model reads `Killed
after 290 s`, never a timeout of the page; figures that do not fall on 300 say the gap is meant. A
shell given more needs `set mcp timeout` raised past it in KiSS.

### Remote hosts and containers

Since the script travels on stdin, ssh and container engines forward it unchanged, and remoting is
configuration:

```
set shells command gpu ssh -T -o BatchMode=yes root@forge bash -s
set shells command box podman exec -i sandbox timeout 290 bash -s
```

The OpenSSH client ships with Linux, macOS and Windows 10 and later. Ending a local ssh or container
client does not end the process on the far side, so a remote item wraps its shell in `timeout`
there.

`files shell` names the shell whose machine `view`, `str_replace` and `create_file` act on; unset,
they act on the machine of the server. Through a shell they keep their logic in the server and send
it scripts of a POSIX shell. Each script answers between a line `KISS-BEGIN` and a line `KISS-END`,
so what a wrapper prints around it, a banner, a host key warning, a container warning on the merged
output, stays out. A file reads and writes through `base64`, decoded strictly, its count of bytes
checked against what the far side counts, so a line slipped into the answer fails the call rather
than adds a byte. A directory lists through `find`, one record of type, size and path per entry, the
records apart by NUL, the one byte no name holds, so a name with a line break or an arrow reads as
it is; one `wc -c` counts a batch of files. The far side needs `sh`, `base64` with `-d`, `find` with
`-mindepth`, `wc`, `dirname` and `mkdir`, as every Linux, macOS, WSL and container image has, and a
listing where `find` or `wc` is missing fails saying so rather than shows an empty directory; a
PowerShell item is no `files shell`. A path is read on the far side, relative to the directory its
shell starts in, and a message names it as given.

A `files shell` that names no shell, a VM taken out of the startup-config or a line refused at the
start, stays as it is written, and the three tools answer `files shell vm names no shell`: a
destination asked and missing never becomes the machine of the server. A far side down answers as
its client does, `ssh: connect to host vm port 22: Connection refused`.

The far side confines, not KiSS: the directory a shell starts in is no prison, and an absolute path,
`..` or a link reaches whatever its account may there. KiSS holds that no model changes where the
commands and the files go. A machine whose commands and files all live elsewhere takes back every
shell of the factory configuration:

```
! every command and every file in a VM, nothing on the machine of the server
set shells command vm ssh -T -o BatchMode=yes kiss@vm bash -s
no shells command bash
no shells command zsh
no shells command powershell
no shells command pwsh
set files shell vm
```

## MCP

The server is stateless and speaks both eras on `POST /mcp`:

- 2026-07-28: every request carries its envelope in `_meta`, and the headers `MCP-Protocol-Version`
  and `Mcp-Method` must match the body; `server/discover` answers.
- 2025-11-25: `initialize` answers without `Mcp-Session-Id`. Any other version a client asks for
  gets 2025-11-25, as the protocol states.

Notifications get 202, `GET` and `DELETE` get 405. Methods: `tools/list`, `tools/call`,
`resources/list`, `ping`.

The `serverInfo` of either era names the server by its hostname, its title `KiSS Operating System`,
its version, and as its description the line it gives of itself in `show version`: `server forge
5633ee7 (2026-10-11) on linux`. KiSS lists that line in its own `show version`.

## Proxy routes

The server proxies the servers its `proxies` module names, MCP servers and LLM endpoints alike, each
at `proxy/<name>` of the server, so a page reaches a server it could not: one without CORS, one only
this machine sees, or one whose key stays on the server. The server holds the route, `set proxies
url hf https://router.huggingface.co/v1` and `set proxies key hf`, and the page reaches it by the
item of the same name, `set endpoints proxy hf backend` or `set mcp proxy deepwiki backend`, its own
url and key waiting unused while it goes through; the model may add a route through the config tool,
the user letting its url and typing its key, the form naming where each goes. `resources/list`
publishes every route as `kiss:proxy/<name>`, its `_meta` `kiss/keyed` telling whether it holds a
key, so the page checks the route before it sends an item there. `show proxies` writes after each
route where a client reaches it, `! proxy/hf proxies https://router.huggingface.co/v1`.

The proxy speaks HTTP and knows no protocol: a request to `proxy/<name>/<rest>` goes to the url of
the route then `<rest>`, joined by one slash, its query kept, `proxy/hf/chat/completions` to
`https://router.huggingface.co/v1/chat/completions`. Each request is built anew with its method, its
body and every header but those that stay on its side (`Host`, `Origin`, `Cookie`, `Authorization`,
`x-api-key`, `Accept-Encoding`, the length and the connection), then the headers of the route, which
replace those of the same name and never name the header of its key, then its key in the header
`proxies auth-header` names, `Header` or `Header: Scheme`, a bearer token unless set, `set proxies
auth-header claude x-api-key` for the Messages API of Anthropic; the key of this server never goes
on. The answer comes back with its status and every header but those that stay on its side, each
through the keychain, every secret of the configuration the route was read from read `<removed>`: a
stream of events event by event as it arrives, its data lines joined as a client joins them, an
event the stream leaves open dropped as a client drops it, any other body whole, uncompressed. JSON
goes through yyjson: every string and every name of a property is sealed as decoded, whatever
escapes wrote the key, and the JSON is written again, its numbers as they were written; any other
text, a header and a refusal of the proxy are sealed as they are written. A page served elsewhere
passes CORS: the server lets the headers it asks to send and shows every header it answers. A server
that refuses the key of its route answers 424 with the fix, `set proxies key <name>`, so the page
never takes it for a refusal of its own key nor for a server down for a while, which it asks again;
one that redirects answers 424 naming where, `set proxies url <name>`, since a redirect followed
would carry the key elsewhere; an url no client of the build reaches answers 424 too. A server that
cannot be reached, or that cuts a body short of the length it announced, answers 502; a request this
server stops before its answer goes answers
503. A route the configuration does not name answers 404. The request out goes on a thread of its
     own, which hands the answer of this server the head of its answer, then its body as it comes; a
     client that leaves lets it go. A server that hides its own key some other way, deeper than the
     JSON a page decodes or in pieces across events, betrays a key it holds, which no filter stops,
     so a key goes only to a server trusted with it. The client speaks HTTPS: LibreSSL built with
     the binary on Windows, the system OpenSSL elsewhere.

## HTTP and security

- `GET /` serves the embedded page, `GET /client.conf` the site configuration, `POST /mcp` the MCP,
  `/proxy/<name>` the servers it proxies, `/conversations` the conversations, behind the same
  checks. The site configuration is `client.conf` of the directory the server runs in, else the one
  it embeds, which names the backend by a relative URL, `set mcp url backend mcp`, so the page
  reaches the server that serves it on any port and behind any proxy or path prefix.
- On a loopback address, `Host` must name loopback and the port, against DNS rebinding.
- `GET /` and `GET /client.conf` answer anyone, as the page loads before it knows a key, and so do
  the preflights a browser sends; everything else needs the key once it is set.
- Once `server key` is set, every request needs it as `Authorization: Bearer <key>`, whatever the
  address the server listens on, the address it comes from and its `Origin`: a reverse proxy on the
  same machine, another user of the machine and a CLI client are all asked for it. The page sends it
  as `mcp key`, which KiSS keeps out of the context of the model.
- With no key, on loopback, a request without `Origin` (a CLI client) or from the origin of the page
  itself passes, and a request from any other origin is refused: without that rule any site the user
  visits could run commands through `fetch`.
- Listening off loopback requires `server key`; the server refuses to start without it. The key is
  compared in constant time.
- `/mcp` answers CORS preflights and allows `Authorization`, `Content-Type`, `MCP-Protocol-Version`
  and `Mcp-Method`.

The server listens without TLS: a LAN or the internet reaches it through a reverse proxy or an ssh
tunnel.

## Delivery

Prebuilt static binaries: Linux built against musl, macOS with no dependency outside the system,
Windows with the static runtime (`/MT`). Each archive holds `server` and nothing else; the page and
the factory configuration live inside it.
