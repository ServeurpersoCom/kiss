# KiSS server

The reference of the backend: one binary, `server`, that runs commands, views, edits and creates
files on the machine it runs on, for KiSS or any other MCP client.

## Commands

```
commands
  set <module> <key> [name] <value>
  no <module> <key> [name]
  no <module> <name>
  show <module> [key] [name]
  show <module> <name>
  show running-config [all]
  show startup-config
  show saves [name]
  show diff <config> <config>
  show version
  show logging
  show conversations
  copy <config> <config>
  write [memory]
  write <module> <key> [name]       one key kept alone in the startup-config
  write <module> <name>             one item kept whole in the startup-config
  write erase                       erase startup-config, as IOS writes it
  erase <config>
  erase conversations|<id>          every one but the pinned ones, or one by its id
  compact                           in a conversation only: its history folds now
  <command> | begin|count|exclude|include <pattern>
  exit, quit                        the console only: stop the server

  <config>                running-config, startup-config or a save by its name

modules
  server
    listen-address <address>        127.0.0.1
    listen-port <1..65535>          8089
    hostname <word>                 the host name
    key <secret>                    required off loopback
    working-directory <path>        the start directory
    log-level error|info|debug      debug
    log-buffer <bytes>              65536, the log show logging keeps
    log-proxy <ip>                  trust X-Real-IP from this peer only, off by default
  shells
    command <name> <line>           bash, zsh, powershell, pwsh, where found
    timeout <name> <seconds>        290
  files
    shell <name>                    none, the tools on files on this machine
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
    timeout <name> <seconds>        300
  endpoints
    url <name> <url>                an LLM the agent talks to
    protocol <name> chat            chat
    key <name> <secret>
    auth-header <name> <Header[: Scheme]>
                                    the one of the protocol
    headers <name> <Name: value; ...>
    timeout <name> <seconds>        120, the endpoint stays silent at most
    max-retries <name> <count>      1800, on a status that passes
    retry-pause <name> <seconds>    2
  chat
    model <endpoint/model>          the one model of the one endpoint
    system-prompt <text>            none
  conversation                      in a conversation only, kept by it and by no configuration
    model <endpoint/model>          none, chat model
    title <title>                   its first message, 60 characters at most
    at <moment> <message>           none, a message that enters then, once
  models
    temperature, top_p, top_k, min_p, max_tokens, presence_penalty,
    frequency_penalty, seed, reasoning_effort <endpoint/model> <value>
                                    sent only when set
    compaction-trigger-tokens <endpoint/model> <tokens>
                                    none, never compacts
    compaction-preserve-steps <endpoint/model> <steps>
                                    none, keeps no step
  mcp
    url <name> <url>                an MCP server the agent calls
    key <name> <secret>
    auth-header <name> <Header[: Scheme]>
                                    Authorization: Bearer
    headers <name> <Name: value; ...>
    timeout <name> <seconds>        310, a call takes at most
  tools
    max-rounds <count>              1000
    max-output <bytes>              65536, the text of a call the model reads
    max-shown <bytes>               4194304, the output a call shows while it runs
    use <tool> never|ask|always     ask, the tools of the server always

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

The page, the core and the server are one project: `webui/`, `core/` and `server/`. The core is
what KiSS does, written once: the engine, the commands of a configuration, the modules both sides
have, the protocols, the conversations and the turn of the agent. It starts no thread and reaches
no socket, clock or file: whoever hosts it hands it what happened and does the one thing it awaits.
The server links it as it is and the page runs it compiled to WebAssembly: each is its host, laid
out the same way, the same `prompts.json`, `engine/`, `commands/`, `modules/`, `tools/` and `lib/`,
a file per concept. `core/` builds on its own directory alone, so a file of it that includes one of
a host fails the build. A feature adds a file; no file grows with the features.

```
webui/                     the page, as FRONTEND.md describes it
core/engine/               the CLI: text, parse, filter, near, moment, schema, values, registry, archive,
                           run, complete, and the keychain with its seal; folder.h, the folder
                           of its configurations, as its host keeps it
core/commands/             one file per command, registered by existing
core/modules/              one file per module both hosts have: its keys, rules, how it applies
core/protocols/            one file per protocol an endpoint speaks: chat, messages, responses
core/lib/conversation.cpp|h
                           the conversations as a file, which the page reads its files with
core/lib/library.cpp|h     the conversations of a host, held in memory: what each follower is
                           to apply, and the files it owes
core/lib/actions.cpp|h     the actions of the user of a page on the conversations, reaching no
                           socket
core/lib/turns.cpp|h       the turns of the conversations, one at most in each, held for the
                           host that runs them, the server or a page
core/lib/turn.cpp|h        one turn of the agent as it goes, a machine that starts no thread,
                           reaches no socket and reads no clock
core/lib/pulse.cpp|h       the clock of a turn, its moments those its host gives it
core/lib/compaction.cpp|h  the compaction of a history
core/lib/protocol.cpp|h    how an endpoint speaks: a request as a protocol writes it, an event
                           of a stream as it reads it
core/lib/reply.cpp|h       a reply of an endpoint as it is asked: its stream read, its attempts
core/lib/models.cpp|h      the models of the endpoints: the list of one as it is asked, the
                           endpoint and the model chat model names
core/lib/mcp.cpp|h         an MCP server as it is asked for its tools or for a call, a machine
                           whose state names the exchange it awaits, and the session of each
core/lib/remote.cpp|h      a server an item names: its url, key and headers, their rules, and
                           a request as a host sends it
core/lib/doors.cpp|h       how the MCP servers stand to their keys once each was asked its
                           tools, and what a page that unlocks them does next
core/lib/tools.cpp|h       the tools a host serves, each source registered by its file
core/lib/output.cpp|h      UTF-8 repair and head plus tail truncation
core/lib/prompts-page.cpp|h
                           the texts of the prompts.json of the page, which both hosts embed
core/lib/json.h            the JSON KiSS reads and writes, over yyjson
core/lib/log.h             what the core tells its host, one line per event
core/tests/laws.h          the laws a test holds: each counted, the first broken ones told
core/tests/engine.cpp      the laws of the engine, built and run with the server; the page holds
                           its own on the same engine
core/tests/seal.cpp        the laws of the seal, built and run with the server, a broken law
                           failing the build
core/tests/conversation.cpp
                           the laws of lib/conversation.cpp and lib/library.cpp, on the files
                           lib/store.cpp of the server keeps, built and run the same way
core/tests/protocol.cpp    the laws of the protocols, built and run the same way, each body the
                           very bytes core/tests/bodies.jsonl holds
core/tests/turn.cpp        the laws of lib/turn.cpp, the turn handed by the law what a host would
                           hand it, with no thread, no socket and a clock the law sets
core/tests/actions.cpp     the laws of lib/actions.cpp and lib/turns.cpp, with no thread and no
                           endpoint named, built and run the same way
core/tests/compaction.cpp  the laws of lib/compaction.cpp, built and run the same way
server/main.cpp            the start: options, prompts, defaults, startup-config, console, listener
server/prompts.json        what a model reads of the server: its tools, its modules
server/engine/             ask and folder, how the server hosts the engine: its sources asked in
                           threads, outside the lock, and the folder of its configurations as a
                           directory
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
server/lib/sync.cpp|h      the Conversations API: the stream of events of a page, and its actions
                           as they come over HTTP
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

Every file has one source: the binary embeds `server/client.conf` and `server/server.conf` as
they are. `public/index.html.gz` is the one built file under git, so a C++ developer builds the
server with CMake alone; the page build writes it, gzipped deterministically.

The stb headers of Sean Barrett, which llama.cpp uses as well, decode, resize and encode images;
their implementations compile once in `vendor/stb/stb.c`, the decoder reading PNG, JPEG and GIF
only.

There is no process library in the vendors. sheredom/subprocess.h, which llama.cpp uses, offers no
process group on POSIX and no Job Object nor suspended start on Windows, so it kills the direct
child only and grandchildren outlive a timeout. `job.cpp` owns that layer.

## Configuration

### The engine

The configuration runs on one engine, written in C++ in `core/`, which the page runs too, compiled
to WebAssembly: the same words, the same batches, the same laws, from the same files. A key is two
fixed words, a module then a key; a key of a collection takes the item name next, and the value
comes last. A word that names something already there may be any prefix that names it alone, the way
Cisco IOS reads a line: a command, a module, a key, a filter, the value of an enum (`set server
log-level inf` sets `info`), `all` and `memory`, the item of `no` and `show`, and a
configuration (`copy run start`); the configuration keeps the whole word. A word that may be new is
written whole: the item of a `set`, and every value but the one of an enum.

A batch compiles every line before the first one runs, runs them on a draft of the running
configuration, checks the rules of every module on the draft, then replaces the running
configuration and applies the modules whose keys changed. A failure at any step applies nothing.

The commands of the engine are the same on a server and on a page: `set`, `no`, `show <module>`,
`show running-config [all]`, `show startup-config`, `show saves`, `show diff` between two
configurations, `show version`, `copy` from one to another, `write memory`, or `write` alone, IOS's
way to save, `write <module> <key> [name]`, one key kept alone, or `write <module> <name>`, an item whole in one
write, the startup-config else as it was,
and `erase running-config`, back to the factory configuration, `erase startup-config`, gone so the
server starts on the factory configuration, or `erase <name>`, a save gone; `show conversations`,
and `erase conversations`, every one but the pinned ones, or `erase <id>`, one by its id, a prefix
being enough; and one of its own, `show logging`. A configuration is the running-config, the
startup-config, or a save by its name: `copy running-config lab` keeps the running configuration as
the save `lab`, `copy lab running-config` goes back to it, `show saves` lists them, oldest first.
Every configuration kept is a file of one folder, `configs/<name>.conf`, the startup-config one of
them, `configs/startup-config.conf`, read, written, erased and listed as a save is: `show saves`
lists it with the others. A name holds letters, digits, and `-`, `_`, `.` past the first, so it
names a file of that folder and no other. `copy`, `write` and `erase` run alone, as the only line
sent, so a batch never both writes and erases a file. A copy or an erase of a file happens once the
batch holds, so a batch that fails or waits for the user writes nothing. A line takes a filter after
a pipe, `begin`, `count`, `exclude` or `include`, as IOS does. A secret never prints: `show` writes
`! server key is set`.

Two roles send batches. The administrator writes the startup-config and the command line. An MCP
client runs the config tool, whose lines a model may write, so it writes no value of a secret: `set`
of a secret alone asks the user to type it, whoever sends the line; the console, which masks nothing
typed, answers `% server key misses its value`. And a `copy` or a `write` to the startup-config or
to a save from an MCP client waits for the user's yes, whatever the client lets the tool do. An
`erase` asks whoever sends it, as IOS takes its `[confirm]`: an MCP client in its form, the
administrator on the console, `Erase running-config? [confirm]`, Enter erasing and any other key
leaving it undone, `% nothing done`.

Where commands run is the administrator's alone: `shells command`, which shell exists and what it
starts, the host or a container, a VM, a machine it reaches, `files shell`, the machine the tools on
files act on, and `server working-directory`, which a relative path of such a command line reads on
the host, a volume it mounts, a key it names. A batch of an MCP client that changes one of them,
whatever line changes it, a `set`, a `no`, a `copy` or an `erase`, is refused whole: `shells command
bash is the administrator's -> the startup-config or the console`. The configuration the next start
runs is held the same way: a `write`, a `copy` to the startup-config or an `erase startup-config`
that would change one of them there is refused. So neither a model nor anyone holding the key of the
server brings a shell back to the host; a page attached to the server types its lines as an MCP
client does.

A module registers itself by existing, with its keys, its rules, what it readies and what it
applies: `server` binds its socket before a batch applies, the last step that may refuse it,
`shells` rebuilds the tool list, `files` bounds what its tools return. The engine knows no module by
name, so a module joins without a change to the engine.

### The startup-config

The startup-config holds set lines in the grammar of `client.conf`: a module, a key, the item name
for a collection, then the value. `!` starts a comment, and a `no` line takes back what the factory
configuration holds.

The startup-config is `configs/startup-config.conf` of the directory the server starts in, `configs`
the folder of every configuration it keeps, or the folder `--configs` names: beside the binary
wherever it is unpacked, relative, so a server moves with its directory; git ignores it at the root
of the repository during development. Several servers run on one machine from several directories,
or on several machines from one shared folder, each with a directory of conversations of its own. At
start the file runs as IOS boots: a line the parser refuses stays out, then the rest goes block by
block, an item with all its lines, a block a rule refuses staying out and tried again once others
entered, as one item may name another. The log tells each one, `startup-config skips shells z:
shells: shells command z is not set`, and the server starts on the rest, never stopped by a bad
line. A line that would have set a guarded register, `tools use`, and stays out, for its value or
for quotes that do not close, closes that item instead of leaving it on what the factory
configuration gives it: the line that sets it to its least open value stands for it, where it stood
among the lines of the file, `startup-config skips line 3: tools use: "off" is not one of never ask
always; "set tools use bash never" stands for it until the line is fixed`, so a file written for
another version opens no tool it meant to close, whatever its other lines say of that tool before.
The factory configuration holds the rules of every module, or the binary does not start. The result
is the running configuration, in memory; `copy running-config startup-config` writes it back to the
file whole. A server that finds no folder but a `server.conf`, where the startup-config lived
before, says where to move it and stops.

A value resolves through layers, the first that holds it winning:

1. the running configuration, a key it takes back giving its reset value at once;
2. the factory configuration `server/server.conf`, embedded in the binary, only what differs from a
   reset value;
3. the reset value the key declares: the host name of the machine for `server hostname`, the start
   directory for `server working-directory`, `8089` for `server listen-port`.

Whoever hosts the engine gives it the layers below the running configuration, in order: a server
its factory configuration alone, a page the `client.conf` of its site over its own.

`no` takes back what the running configuration sets, the factory configuration giving its value
again, as IOS goes back to the default. A key the running configuration sets nothing for that the
factory configuration holds is taken back by a line of its own, `no shells command powershell`, as
IOS keeps `no ip http server`: its reset value applies, and an item whose every key is taken back
goes. `show running-config` writes that line, `write` saves it to the startup-config, the boot reads
it back, a `set` of the key replaces it, and `erase running-config` drops it with the rest, the
factory configuration whole again. A `no` line that takes back nothing stays out at boot, logged.

A batch answers with its change, every register the running layer moves, read through the layers
before and after, a register of an item existing while one of its keys has a value through them, as
on the page.

A value is read by the kind of its key: a string, a number within its bounds, an enum by any prefix
that names one value, a secret, or a url, of an endpoint, an MCP server or a proxy: `http://` or
`https://` in small letters, a host after it, kept without the slashes it ends on,
`"ftp://far.example" is not http or https`, `"far.example/mcp" is not a URL`.

### One file for every machine

One startup-config serves every machine: it is copied unchanged to `forge`, `studio` and `nomad`.
What differs from one machine to another is found on each, never written per OS: a shell whose
program is not found on the PATH stays out, the log and `show shells` saying which, `! shell zsh
left out, zsh is found nowhere`, `! shell bash runs /usr/bin/bash`. The factory configuration
therefore lists every candidate shell and each machine serves the ones it has.

### Modules

| key                          | kind   | meaning                                                         |
| ---------------------------- | ------ | --------------------------------------------------------------- |
| `server listen-address`      | string | address to listen on                                            |
| `server listen-port`         | number | port to listen on                                               |
| `server hostname`            | string | the prompt and the prefix of every tool name, as IOS's hostname |
| `server key`                 | secret | bearer key, required off loopback                               |
| `server working-directory`   | string | working directory of every tool, the start directory by default |
| `server log-level`           | enum   | `error`, `info` or `debug`, what the log tells                  |
| `server log-buffer`          | number | bytes of the last lines of the log `show logging` keeps         |
| `server log-proxy`           | string | single trusted peer for X-Real-IP, administrator only           |
| `shells command <name>`      | string | command line that runs a script read on stdin                   |
| `shells timeout <name>`      | number | seconds a call may run                                          |
| `files shell`                | string | the shell whose machine the tools on files act on, none here    |
| `files max-load`             | number | bytes of a file a tool loads whole, an image or a text to edit  |
| `files max-megapixels`       | number | megapixels an image may declare before it is decoded            |
| `files max-dimension`        | number | the longest side of an image sent, in pixels                    |
| `files jpeg-quality`         | number | the JPEG quality of an image made again, 1 to 100               |
| `proxies url <name>`         | url    | URL of a server this server proxies at `proxy/<name>`           |
| `proxies key <name>`         | secret | key sent to that server                                         |
| `proxies auth-header <name>` | string | the header of the key, `Header` or `Header: Scheme`             |
| `proxies headers <name>`     | string | more headers sent to it, `Name: value; Name: value`             |
| `proxies timeout <name>`     | number | seconds it may stay silent                                      |

A command line splits into arguments on spaces, double quotes grouping. On Windows it reaches
`CreateProcessW` unchanged, which is the command line Windows expects.

### The factory configuration

Every key powers on at the reset value the tree above gives it. The factory configuration
`server/server.conf` holds only what differs from them: the shells, a command line each, and the
tools of the server, which its own agent uses without asking.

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
own. `<boot>` stands for the PowerShell bootstrap below, written in
full in the file. A machine that must not serve a shell of the factory configuration takes it back,
`no shells command powershell`.

Each machine serves the shells it has: bash on Linux, zsh and bash on macOS, Windows PowerShell 5.1
on Windows, and PowerShell 7 wherever it is installed; on Windows the bash of Git Bash or of WSL
joins when its program is on the PATH.

## Conversations

The conversations of a server live in `conversations/` of the directory it starts in, or the
directory `--conversations` names, a file each, `<id>.json`, in the format the page exports: that
conversation alone, named by its id. The server reads them all as it starts; a file that does not
read is logged and left out. Copying a file out exports a conversation, copying one in imports it at
the next start. `show conversations` lists them, the newest first, the one a batch runs in marked `*
`, and `erase` removes a conversation with its file, an MCP client asking the user first, `Erase
"title"`, else `Erase this conversation`. The yes names the conversations the question was about:
one that came since has it asked anew, nothing erased.

The pages that show them follow them, as many as are open, and never write one: the server alone
changes a conversation, at once in its memory, and tells every page. The files follow as a page
does: one writer writes each file the conversations owe, whole, through a file beside it renamed
over it, so a change never waits for its file. While a turn goes, its file only gains a line before
each call, `{"entry":"<id>","at":<n>,"rounds":[...]}`, the rounds of its reply from one of them on,
which reading the file puts in place of those it held from there; the turn that ends has it written
whole again. A line a crash cut is left out, the file standing as before it. A file that is not written is an error of the log and
a state of its conversation, which stands as every page shows it: every page following it is told
why, until a write of it goes. A page shows what the server holds and sends what its user does; the
turns, the tools, the MCP servers, the questions to the user and the files are all the server's. The
conversations a page keeps in its own browser stay there.

### Scheduled messages

`set conversation at <moment> <message>` has a message enter the conversation at that moment, once,
the model answering it as it answers the user, no page open. A moment is the next `HH:MM`, a date
`YYYY-MM-DDTHH:MM`, or a delay, `+30m`, `+2h`, `+1d`, `+1h30m`, to the nearest minute, in the time
of the machine; the output names it whole, `+ set conversation at 2026-12-23T23:47 "..."`. There is
one message a moment, as many moments as wanted, and nothing repeats: the model schedules the next one
from the turn of this one, until the work is done. `show conversation` lists them, `no conversation at
23:47` takes one back, and erasing the conversation takes them all.

The entry holds the message as it was written and its moment, `scheduled`, which the page shows as
`Scheduled` beside its time. The model reads it behind the `scheduled` text of the prompts.json of
the page, `Scheduled message of 2026-12-23T23:47, the user is away:`, the same at every request, so
the endpoint keeps its cache. It never passes for one the user just wrote, and a new conversation
does not start on the model of the one it entered. It leaves the schedule in the very change that
enters it, so it enters once. It waits for a turn of its conversation to end, and never joins the
messages that a failed turn drops. Several due at once enter a second apart.

Nobody is there: a call of a tool set to `ask`, a call of the pages, a form or a question of a tool is
refused at once in that reply, `Nobody is here to agree, this message was scheduled`. A message the
user writes meanwhile brings the questions back.

A server that was off at the moment skips the message: as it starts, the line that set it enters the
conversation, `% missed, KiSS was not running`. A detached page keeps no schedule, as it may close.

### Conversations API

All of it lives under `/conversations`, behind the key of the server as the MCP is: `Authorization:
Bearer <server key>`, 401 without it, and the same CORS, the stream carrying the key in its first
message. Nothing else of the server serves a
conversation.

#### Reading: `/conversations/events`

A WebSocket. A browser sets no header on one, so its first message holds, as JSON, the headers a
request would carry, the key among them, `{"Authorization":"Bearer <server key>"}`; the server
closes a stream it refuses with 1008, policy violation, and why. Every next message is the server's:
events, one JSON object per line, an empty message after 15 seconds without one, so a page that
hears nothing for 45 seconds knows its stream gone and opens another; the server pings every 15
seconds and lets go of a page that answers neither of two pings in a row. A WebSocket counts in
none of the six connections a browser opens to a site in HTTP/1.1, which all its tabs share, so no
number of pages blocks another.
The server keeps no replay history of sync events. It holds what each page has and sends what it
lacks, so a page that comes back gets every conversation as it stands. The first event sets every
conversation, with the protocol of the events and the moment of the server on its clock, in
milliseconds since 1970; a page that does not read that protocol stops following the server and says
so. When the set of secrets in the running configuration changes, each page gets that first event
again, with the current secrets sealed. Replacing a key counts. Dropping one copy of a key still
in use elsewhere leaves the set unchanged. Files already on disk stay as they are until written
again. A value already stored as `<removed>` cannot be recovered from that file.

Every stream is an attached page: while one lasts, the agent calls the config tool of the pages,
`client_config`.

```
{"set":[],"value":{"protocol":2,"now":1792220666396,"conversations":[...]}}
```

Every next event changes what the page holds at its path, conversations by id, then the keys and
indices of the file format:

| Event | What it does |
|---|---|
| `{"set":["<id>"],"value":{...}}` | a conversation that came or changed, whole |
| `{"set":["<id>"],"value":null}` | a conversation gone |
| `{"add":[...],"text":"..."}` | the text a string of a turn gained |
| `{"add":[...],"value":{...}}` | a new entry (including a CLI line), round or call |
| `{"set":["<id>","entries",<n>],"value":{...}}` | the reply whole once it ends |
| `{"set":["<id>","leaf"],"value":"..."}` | the entry the thread ends on |
| `{"set":["<id>","title"],"value":"..."}` | the title the conversation takes |
| `{"set":["<id>","model"],"value":"..."}` | the model the conversation keeps, `null` once it keeps none |
| `{"set":["<id>","scheduled"],"value":[{at, text}]}` | the messages it scheduled, by their moment, `null` once none is left |
| `{"set":["<id>","pinned"],"value":true}` | pin the conversation, `null` to remove the pin |
| `{"set":["<id>","updated"],"value":<n>}` | the moment the reply entered, which orders the conversations |
| `{"set":[...,"calls",<n>],"value":{...}}` | a call whole, once its outcome came |
| `{"set":[...,"rounds",<n>,"opaque"],"value":{...}}` | the items the protocol of a round keeps, whole, as one more came |
| `{"set":["<id>","turn"],"value":{...}}` | the pulse of the turn that answers, `null` once it ended |
| `{"set":["<id>","asking"],"value":{...}}` | the question the turn asks the user, `null` once settled |
| `{"set":["<id>","waiting"],"value":[{id, text}]}` | the messages that wait for the turn, `null` once none does |
| `{"set":["<id>","unwritten"],"value":"..."}` | why the file of the conversation is not written, `null` once it is |

A page gets new entries in order, then the fields that changed since it last read. A CLI line
adds its entry and moves the leaf. Browsing moves only the leaf, even when the branch is long.
A pin, a title or a model can change while a reply grows. Only a new answer changes the time that orders
the conversations.

A reply brings its entry and the message it answers when that too enters. As the reply grows it
sends what it gains. Once it ends, its entry comes whole, with the calls that stand, its stats and
any error. Removing a command or taking a tree from another writer sends the conversation whole,
followed by its turn, question, waiting messages and any error writing its file.

```
{"add":["<id>","entries",3,"rounds",0,"text"],"text":"Hel"}
{"add":["<id>","entries",3,"rounds"],"value":{"reasoning":"","text":"","calls":[]}}
{"set":["<id>","entries",3,"rounds",0,"calls",0],"value":{...}}
```

The pulse is the line a page shows under the answer, its moments on the clock of the server:
`{"id","entry","round","phase","name","status","attempt","attempts","since","first","last","tokens"}`.
The first entry of the turn gives it its `id`, the same through every reply. The `entry` names the
reply growing now, empty while a command runs alone. The phase is
one of `preparing`, `connecting`, `waiting`, `generating`, `retrying`, `thinking`, `writing`, `calling`,
`running` and `compacting`. A round connects until the HTTP response headers arrive. On HTTP 200 it
waits for the first output, moving to `generating` if the endpoint signals the start of the response
before that output. The pulse gives the time the phase began, the endpoint or tool it names,
or the server a round waits
for before it streams as the configuration names it, `mcp sandbox`, `endpoints prod`, the status,
attempt and attempts of an endpoint asked again, and the first and last chunk of the round with its
tokens, `null` before them, the tokens themselves `null` while an endpoint that tells when its model
begins streams the round, since its chunks are no tokens. It changes as the turn does; a page reads
its moments on its own clock from `now`, and runs the line itself.

The question is `{"kind":"call","tool":...,"args":...}` for a call of a tool set to `ask`,
`{"kind":"form","server":...,"input":...}` for a form a tool asks the user to fill, `input` the MCP
input request of an `elicitation/create` form, or `{"kind":"run","lines":...}` for a call of
`client_config` the pages run (see The agent), each with `question`, its number, which no other
question of the server has.

The stream ends when the page leaves, when the listener moves and when the server stops: the server
sends its Close, and lets go of a page that does not answer it within a second.

#### Acting: `POST /conversations/<action>`

A JSON body; the server applies the action and every page, the one that sent it included, sees the
outcome through its stream. An action answers no state.

| Action | Body | What it does |
|---|---|---|
| `send` | `{text, id?, turn?}` | a message after the thread, a turn answering it; one sent while a turn runs waits for that turn |
| `command` | `{input, id?}` | a line this server runs as its config tool does, its forms asked as the turn of the conversation, its output after the thread |
| `complete` | `{line, id?}` | answered `{words}`: the words that complete a line being typed, in the conversation named when it is typed in one, as Tab and `?` of the console |
| `edit` | `{id, entry, text, turn?}` | a version beside a message of the user, a turn answering it; other words for a message that waits for the turn |
| `retry` | `{id, entry}` | a new answer to a message, or beside an answer |
| `browse` | `{id, entry}` | the thread goes to the last entry written under that one |
| `stop` | `{id, turn}` | the named turn stops |
| `answer` | `{id, question, verdict}`, `{id, question, response}` or `{id, question, output, ok}` | the question of that number settled, the first answer winning |
| `pin` | `{id, pinned}` | the conversation pinned or not |
| `drop` | `{id, entry, turn?}` | a command entry leaves, its conversation going when it was the last one; a message that waits for the turn leaves it |
| `erase` | `{ids}` | the conversations go, files and all |

`turn` names the turn shown by the pulse in conversation `id`. A page sends it with Stop and
with a message sent during that turn. A send without a turn follows the conversation as it stands
on arrival. For `edit` and `drop`, an action with a turn addresses its queue alone. An action
without a turn addresses the history.
The host checks the target and applies the action in one step.

`send` and `command` without `id` open a conversation. The verdict is `once`, `always` or `refuse`;
the response is `{"action":"accept","content":{...}}` or `{"action":"cancel"}`.

| Status | When |
|---|---|
| 204 | applied |
| 200 `{id}` | applied by `send` or `command`, with the conversation it went in |
| 200 `{words}` | `complete` |
| 400 | a body that does not hold: not JSON, a field missing or of the wrong kind, an entry of the wrong role |
| 404 | a conversation or an entry the server does not hold |
| 409 | a turn runs, for every action on its conversation but `send`, `stop`, `answer`, `pin` and `erase`, and `edit` and `drop` of a message that waits; or the named turn, waiting message or question no longer stands |
| 500 | a turn that does not start |

Every refusal tells why in its body, one line of text. The log names each action and its
conversation, never its body.

#### Laws

- A page that applies every event it got, in order, holds what a page that just came gets, through
  any run of changes, read at any pace: the build checks it against thousands of random changes of
  every kind, read by three pages at three paces.
- An entry that settled never changes: every edit, retry and version adds entries and moves the
  leaf.
- One turn at a time answers in a conversation, and the server alone writes it.
- No secret leaves the server: the file, the events and what the model reads are sealed.
- The turn and its question live in memory alone; the file holds what settled, and a call reaches
  its tool only once the file holds it as sent: a call whose conversation is not written does not
  run.

## Running

`server` takes three options, each a place it starts on, a relative path read from the directory it
starts in, an absolute one as it is:

```
--configs <dir>        the folder of the configurations kept, configs by default
--client-conf <file>   the site configuration served at /client.conf, client.conf by default,
                       else the one the binary embeds
--conversations <dir>  the conversations, conversations by default
```

Any other argument prints the usage and exits 1. Two servers never share a directory of
conversations: each reads it once as it starts and writes it alone. Its stdin tells how it runs: a
terminal it runs in the foreground of opens the console; anything else, `/dev/null` under systemd, a
Windows service, `nohup`, `< /dev/null` or a start with `&` from a shell, runs it as a daemon that
leaves stdin alone.

The server writes one line per event to stderr. Each line starts with its component, UTC time
to the millisecond, level and source. A source is an IPv4 or IPv6 address, `console` or `-`
when no client owns the event. The server numbers incoming requests as `req` for its lifetime.
Follow `c` across a conversation and `t` across a turn. An action from a second page has its
own address and request number. A queued message keeps its sender until its reply starts, with
the same turn and a new `reply` entry. A batch of writes can serve several clients, so each file
carries its conversation alone.

```
[Sync] 2026-12-23T09:00:00.000Z info 2001:db8::8 req=7 Action send
[Core] 2026-12-23T09:00:00.002Z info 2001:db8::8 req=7 c=abc t=def Reply started
[Core] 2026-12-23T09:00:00.060Z debug 2001:db8::8 req=7 c=abc t=def round=1 phase=waiting name=e at=58ms
[Core] 2026-12-23T09:00:01.110Z info 2001:db8::8 req=7 c=abc t=def round=1 model=e/m attempt=1 headers=50ms body=75ms start=100ms first=1100ms elapsed=1100ms tokens=40
```

The example shortens the IDs. The core reports phase changes from the same pulse the page
displays. `at` counts from the start of the reply, excluding time spent answering a question.
Each attempt measures its own delays from the moment the host takes the request to send it. `headers` marks the status and headers,
`body` the first nonempty block delivered to the core, even a keepalive, `start` the model's
explicit start event, `first` the first reasoning, text or tool delta and `elapsed` the end of
the exchange. `tokens` is the output count the endpoint gave. What it did not tell reads
`-`, never an estimate. The line that ends a reply gives its whole time as `system`, on the clock
of `at`.

`set server log-level` changes the detail immediately. Each level includes the preceding ones.

- `error` records what is refused and what fails for good.
- `info` adds actions, turns, round summaries, retries, tools and configuration changes.
- `debug` is the default. It adds the access line of each request, phase transitions and storage
  operations. A stream of text in the same phase adds no line per token. An access line is written
  before the body: its `headers` is the time until the headers were ready, and a WebSocket has none.

An event is one line, written by the module that knows its cause, at the level of its final
outcome. A retry that recovers is no error, nor is a tool that ran and answered a failure. An error
ends on `why=`, in the words of KiSS: the URL and status of an endpoint, never the body it answered,
which the conversation shows.

`show logging` returns the same lines sent to stderr, retaining whole lines within
`server log-buffer` bytes (65536 by default). `set server log-buffer 0` clears the buffer
and stops retention. Stderr continues. The log omits prompts, streamed text, tool arguments,
raw commands and request query strings. The common formatter masks configured secrets,
replaces control characters and bounds what follows the time to 1024 bytes. The buffer may contain addresses and conversation identifiers
and is available to callers allowed to run `show logging`.

By default the source is the socket peer. Only an administrator can set
`set server log-proxy 127.0.0.1` for a reverse proxy on that address. Enable it only if the
proxy overwrites `X-Real-IP` on every request and only that proxy can connect from the trusted
address. One valid IPv4 or IPv6 value becomes the source, with the peer retained as `via`.
Missing, repeated or invalid values leave the peer alone. The setting affects logging only.
`no server log-proxy` restores the default.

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

Two modules know items beyond those set, on the page as here: `models`, the models every endpoint
serves, asked in the protocol of each, and `tools`, the tools of this server, the one the pages
serve, and those of every MCP server. `show models` and `show tools` list them by source, `!
endpoints hf`, `! KiSS`, `! mcp exa`, an item that has a setting by its lines, another by its name,
those set that no source serves under `! unavailable`, a source that fails by why on its header;
`show models hf/` names one by a prefix, and `show running-config all` lists them the same way. A
`set` names an item its module holds or its sources serve, the sources asked only for an item the
batch does not hold yet: of the draft for the administrator, so one batch gives an endpoint its url
and sets a model it serves, of the running configuration for an MCP client, whose change the user
has not let yet. `set tools use nowhere always` answers `unknown tools "nowhere"`, a name near one
served telling it, a source that fails telling why; at the start the engine asks no source, so the
startup-config sets any name. The sources answer over the network, so the engine never asks them
while it holds the configuration: a batch that reads the items of a module not asked yet stops,
applying nothing, the sources are asked, and the batch runs again with their answer, as a batch of
the page stops for the network and runs again. An answer belongs to the configuration it was asked
of: one replaced meanwhile, and the sources are asked again. The engine keeps their answer ten
seconds for the same configuration, the time a line takes to type. A `show` waits for them;
completion never does: it offers what they served last and asks them again in the background, so a
source slow or down never holds a Tab, and its answer completes the words typed next. A page
attached completes and shows from this server as a page alone does from itself.

The line is edited as in a shell, and completes as IOS does, from the words the engine reads:

- Tab completes the word when one word fits, else the start every fitting word shares, else lists
  them: the words of the engine, the items set and those their sources serve, the filters after a
  pipe, and for a value its current one, a secret aside, and the items of the module it names,
  `chat model` the models, `files shell` the shells; `?` lists what may follow, or the words the
  word typed starts, and leaves the line as it is. Ctrl-V types the next key as it is, a `?` in a
  value.
- Left and Right, Home and End or Ctrl-A and Ctrl-E move; Backspace and Delete erase a character,
  Ctrl-U the line before the cursor, Ctrl-K the line after it; Up and Down walk the history.
- `exit` and `quit`, Ctrl-C, and Ctrl-D on an empty line stop the server. They are words of the
  console, not of the CLI, so no MCP client can stop it.

The server stops as SIGINT or SIGTERM does, through `main` like any program: the listener lets its
port go, every request out ends as httplib stops its client, at whatever step it stands, a turn
stops as a page stops it, a call ends as its client leaves, every stream of a page closes, the
console clears its line and gives the terminal back as it found it, then every thread the server
started is joined before its statics go.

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
`minLength` refuses the call before it runs, with `Unknown argument <key>`,
`<Key> argument required` or `<Key> argument is not a string`, so a misnamed argument never runs as
if it were absent. A string the tool needs is never empty because its schema says `minLength` 1, and
a string that may be empty says nothing.

A result is plain text in sentences, no prompt and no `!`: the CLI is the config tool alone. The
model wrote the call and keeps it in its context, so a result never echoes it.

### The agent

The server runs the agent of KiSS itself, the one a detached page runs too, with no browser open: a
message a page sends, `POST /conversations/send`, starts a turn on its own thread, which answers
round by round, each round reading the running configuration as it stands, until a round calls
nothing or `tools max-rounds` is reached. The modules it reads are those of the page: `endpoints`,
`chat`, `models` and `tools`, with the same keys.

A message sent while a turn runs waits for it, and steers it: once the calls of a round ran, or the
reply ends, the reply closes there with what it spent. The first message that waits follows that
reply even if another tab selected a sibling. The same turn answers it in a new reply. The
conversation holds a message, an answer, a message, an answer, as if each had been sent once the
answer before it was over. One message enters
at a time, in the order they came. Nothing is cut short for it: a stream and a call go to their end,
and a question to the user stands until it is answered; Stop is what stops them. A turn that ends on
what went wrong, a stop among it, drops the messages that waited: none enters. While it waits, a
message is named by the id it will enter under, which `waiting` tells: `edit` gives it other words
and `drop` takes it back, from any page, and neither reaches one that entered since. A line of the
CLI is refused while a turn runs, and stays in the field of its page.

It speaks three protocols, which the page speaks from the same sources, compiled to WebAssembly:
`chat`, OpenAI chat completions, the open standard of llama.cpp, vLLM and Hugging Face;
`messages`, the Messages API of Anthropic, its thinking blocks signed and sent back as they came,
and `responses`, the Responses API of OpenAI, stateless, its encrypted reasoning sent back the same
way. What a protocol needs back enters the round as the turn streams and reaches every page with
it. A model holds no parameter its protocol never sends, `models top_k` for `responses` say; and
`messages` takes its tokens from `models max_tokens`, else from what the endpoint lists of the
model, else asks for it.

A round ending without text or a tool call reports an error. A refusal can arrive after text or
a call has started. The turn drops that round from the conversation before running any of its
calls, keeps earlier rounds and reports the refusal with the final token counts when supplied.
For `messages`, `message_delta` carries `stop_reason: "refusal"` and, when given, the category
in `stop_details`. The stream still closes with `message_stop`.
For `chat`, the refusal comes in pieces in `delta.refusal`. For `responses`, `response.refusal.done`
gives the whole text after the pieces of `response.refusal.delta`. KiSS also reports `content_filter`
when `chat` names it in `finish_reason` or `responses` in `incomplete_details.reason` of an
incomplete response.

It compacts a history from the `compaction` texts of the prompts.json of the page, which it embeds:
once a request held `models compaction-trigger-tokens`, the steps but the last
`compaction-preserve-steps` fold into a summary round of the turn before the next request, the
summary asking the very prefix the endpoint cached, a law of `agent_test` reading the bytes it sends
from the golden `server/tests/compaction.jsonl`.

`compact` folds the history at once. The engine knows no conversation, so the config tool of the
agent runs its batch in one and the batch hands the request back, as `copy` hands back a write: a
line the user sends is followed by a turn that writes the summary alone, in an entry holding
`compaction` that a retry writes again after whatever it follows, and a batch of the model folds the
history before its next request. When a message waits, the summary belongs to the reply that
called `compact`, with the message entering after the summary. A summary the output limit cuts
fails its turn, every protocol telling the cut: `finish_reason` length, `stop_reason` max_tokens or `response.incomplete`. The
console and every MCP client run without a conversation, so `compact` refuses there. The summary of
a line sends the bytes the golden `server/tests/compact.jsonl` holds.

The agent calls the tools of the server directly, each by its own name, `bash`, `view`, `config`, as
a router names its interfaces: `forge_server_bash` is how a client sees it, and the configuration of
the machine, which no other machine reads, names it `bash`. So the factory configuration sets them
to always for every machine, `set tools use bash always`, and a tool of another server stays on `ask`.

It calls the tools of the MCP servers the `mcp` module names as well, after the tools of the server,
each by the name its server gives it, or by `<server>_<name>` once a tool before holds that name.
The configuration sets a tool of a server by its item, the server then the name it gives,
`set tools use exa/web_search_exa always`, so a setting stays with its server whatever name the model
calls the tool by. A server is reached over Streamable HTTP in the era it speaks: one that answers
`server/discover` with 2026-07-28 gets the envelope and the headers of that era on every request,
any other the `initialize` handshake of 2025-06-18 and its session. Its tools are listed once a
session, kept while its url, key and headers stay, and forgotten once the configuration no longer
names it. A round asks the servers that have no session one after the other, each exchange a request
the turn awaits the answer of, as it awaits its endpoint. A server that fails goes on serving the
tools it listed last, each call answering its error, so the tools and the system prompt stay the
same from round to round and the endpoint reuses its prefill; it is logged once and asked again by
the next turn or once its url, key or headers change, and a server never listed serves nothing. A
prefixed name is logged once a turn, and a tool whose prefixed name is taken too, or is no name a
model API takes, is left out with an error:

```
[MCP] 2026-12-23T09:02:00.000Z error 192.0.2.1 req=12 c=abc t=def Listing exa failed cached=3 why=https://mcp.exa.ai/mcp does not answer: Connection refused
[MCP] 2026-12-23T09:02:00.100Z info 192.0.2.1 req=12 c=abc t=def MCP server twin: tool config served as twin_config
```

The model reads the system prompt alone.

A turn that needs the user asks every page following the conversation and waits, the first answer
settling it and `{"set":["<id>","asking"],"value":null}` withdrawing it from every page; Stop
withdraws it and ends the turn. Every question carries its number, `question`, and every answer
names it, so a page that sees one question follow another sets the first aside, and an answer to a
question that stands no more settles nothing. A call of a tool set to `ask` poses
`{"set":["<id>","asking"],"value":{"kind":"call","tool":...,"args":...}}`, which
`POST /conversations/answer {"id":...,"question":...,"verdict":"once"|"always"|"refuse"}` settles:
`always` runs `set tools use <tool> always`, `refuse` answers `The user refused the call`. A tool that
asks the user to fill a form poses
`{"set":["<id>","asking"],"value":{"kind":"form","server":...,"input":...}}`, the MCP input request
of an `elicitation/create` form: the `config` tool of the server, a secret to type or a url to let,
under the hostname of the server, or a tool of an MCP server of the 2026-07-28 era whose call
answers `input_required`, under the name of that server.
`POST /conversations/answer {"id":...,"question":...,"response":{"action":"accept","content":{...}}}`
settles it, the call running again with the response, or `{"action":"cancel"}`, which answers
`The user answered nothing`. A form whose fields are other than text or yes fails the call unasked.
Text the user types in the forms of an MCP call is sealed out of its partial results and its final
answer. The call releases those values when it ends.

While a page is attached, the agent calls the config tool of the pages as well, `client_config`, one
tool for all of them, on `ask` until `set tools use client_config always`: a page is a machine of
its own, whose configuration this server never reads, and the pages of one user share their
configuration by running the same lines. Granted, the call poses
`{"set":["<id>","asking"],"value":{"kind":"run","lines":...}}`, which every page following the
conversation runs, on its own engine with the rights of a model, asking its user what its lines ask
on that page; `POST /conversations/answer {"id":...,"question":...,"output":...,"ok":...}` settles
it with what the lines answered, the first page to answer winning, the question then withdrawn from
every page, which stops a run that waits there. Once the last page leaves, the call answers `No page
is attached`, and the tool leaves the next round.

The turn writes its answer in the conversation as it streams, the pages that follow it getting each
piece; the file of the conversation follows every change, and a turn waits for it once, before each
call reaches its tool, so a server that stops mid turn starts again on what it held, a call sent
keeping the output it gave, then the line `Stopped before it answered: the tool may have acted`.
`POST /conversations/stop` ends a turn at once, its request closed, no call running after it.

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
`view` on `always` and every other tool on `never` in KiSS, a machine is open to the model for reading only.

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

`<hostname>_server_config` takes `description` and `lines`, runs the lines as a batch of CLI on the
engine and answers with its output and its change, as the `config` tool of the page does. Its
description lists every module with its keys and what it sets, from the modules themselves and
`prompts.json`, so the model knows the server before it reads a line of it. KiSS configures every
backend from the page through it, under the firewall that asks the user when the model calls it, and any other
MCP client gets the same CLI. A change of `server listen-address` or `server listen-port` moves the
listener within the batch: the new address binds beside the one served, or, when the two overlap, a
wildcard on either side, once the one served let the port go. An address that does not bind, another
process holding it, refuses the batch whole, the server listening where it did, its configuration
unchanged; the configuration never names an address the server does not listen on.

A secret never crosses the context of the model. The administrator writes it in the startup-config
or on the console. An MCP client writes `set server key` alone: the batch applies nothing, and the
call answers `input_required` with a form of one text field per secret, MCP elicitation of the
2026-07-28 era, its message naming the url each secret goes to. The client asks the user and calls
again with the values in `inputResponses`, out of the context of the model; the batch runs again
with them and answers `! the user typed server key`. The server keeps nothing between the two calls.
A batch that asks for more than a secret asks it all in that form, under one question, `Allow this
change of the KiSS server forge?`, then one line per thing asked, as the lines of the batch. A url
an MCP client gives a route asks the user to let it, `let proxy/exa proxy https://mcp.exa.ai/mcp`,
unless the running-config before the batch or the startup-config already holds it; the secrets of
the route go with it once the user lets it, and its line names them, `let proxy/b proxy
https://b.example/mcp, proxies key b with it`, so a key is never typed again for a url that changes.
A `copy`, a `write` or an `erase` asks its line the same way, `copy running-config to
startup-config`, and a batch that opens a tool, its `tools use` moved toward `always` by whatever
line, a `set`, a `no`, a `copy` or an `erase`, asks one for each, `set tools use exa/web_search_exa
always`, before the model opens a way out; the page confirms them all by one answer, the batch
running again once the user says yes, and the administrator opens one at once. A line that writes
the value of a secret is refused, and a client that takes no form, every client of the 2025 era, is
told the secret goes in the startup-config or on the console. The text every tool answers goes
through the keychain of the server and reads `<removed>` where the value of a secret of the server
stood, so a shell, `view` or `show logging` never hands a key on; a value the server never read, a
line it refused, is no secret it knows. `<removed>` is never a value: a line that sets a secret to
it is refused, so a line pasted back from `show running-config` keeps the secret it masks. A module
reads a secret `<removed>`: the keychain alone reads its value beside the engine, as a route sends
its key and as the key of a client is checked. A line the startup-config refuses is logged by its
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
- Past the `output` budget, the server keeps the head, where the command shows what it does, and the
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
client that drops every partial result misses nothing of it. The agent of the server takes them the
same way from the MCP servers it calls, up to `tools max-shown` bytes, and shows them, and the
output of its own shells, in the call while it runs: a page following the conversation reads them
as the text the call gains, the result taking their place. What an MCP server answers reaches the
model within `tools max-output` bytes, and a call stopped once sent keeps what it showed within
them, then the line that says it stopped.

A reverse proxy notices a client gone at its own pace: through Apache the tree ends a few seconds
after the Stop.

A shell runs 290 seconds at most by default and KiSS waits 310 on a call, as FRONTEND.md sets it:
ten below 300 on one side, ten above on the other. The server ends the run first and the model reads
`Killed after 290 s`, never a timeout of the page; figures that do not fall on 300 say the gap is
meant. A shell given more needs `set mcp timeout` raised past it in KiSS.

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

`shells command`, `files shell` and `server working-directory` are the administrator's, so no model
brings a command or a file back to the machine of the server.

## MCP

The server is stateless and speaks both eras on `POST /mcp`:

- 2026-07-28: every request carries its envelope in `_meta`, and the headers `MCP-Protocol-Version`
  and `Mcp-Method` must match the body; `server/discover` answers.
- 2025-11-25: `initialize` answers without `Mcp-Session-Id`. Any other version a client asks for
  gets 2025-11-25, as the protocol states.

Notifications get 202, `GET` and `DELETE` get 405. Methods: `tools/list`, `tools/call`,
`resources/list`, `ping`.

The `serverInfo` of either era names the server by its hostname, its title `KiSS Operating System`,
its version, and as its description the line it gives of itself in `show version`:
`server forge 5633ee7 (2026-10-11) on linux`. KiSS lists that line in its own `show version`.

## Proxy routes

The server proxies the servers its `proxies` module names, MCP servers and LLM endpoints alike, each
at `proxy/<name>` of the server, so a page reaches a server it could not: one without CORS, one only
this machine sees, or one whose key stays on the server. The server holds the route,
`set proxies url hf https://router.huggingface.co/v1` and `set proxies key hf`, and the page reaches
it by the item of the same name, `set endpoints proxy hf backend` or
`set mcp proxy deepwiki backend`, its own url and key waiting unused while it goes through; the
model may add a route through the config tool, the user letting its url and typing its key, the form
naming where each goes. `resources/list` publishes every route as `kiss:proxy/<name>`, its `_meta`
`kiss/keyed` telling whether it holds a key, so the page checks the route before it sends an item
there. `show proxies` writes after each route where a client reaches it,
`! proxy/hf proxies https://router.huggingface.co/v1`.

The proxy speaks HTTP and knows no protocol: a request to `proxy/<name>/<rest>` goes to the url of
the route then `<rest>`, joined by one slash, its query kept, `proxy/hf/chat/completions` to
`https://router.huggingface.co/v1/chat/completions`. Each request is built anew with its method, its
body and every header but those that stay on its side (`Host`, `Origin`, `Cookie`, `Authorization`,
`x-api-key`, `Accept-Encoding`, the length and the connection), then the headers of the route, which
replace those of the same name and never name the header of its key, then its key in the header
`proxies auth-header` names, `Header` or `Header: Scheme`, a bearer token unless set,
`set proxies auth-header claude x-api-key` for the Messages API of Anthropic; the key of this server
never goes on. The answer comes back with its status and every header but those that stay on its
side, each through the keychain, every secret of the configuration the route was read from read
`<removed>`: a stream of events event by event as it arrives, its data lines joined as a client
joins them, an event the stream leaves open dropped as a client drops it, any other body whole,
uncompressed. JSON goes through yyjson: every string and every name of a property is sealed as
decoded, whatever escapes wrote the key, and the JSON is written again, its numbers as they were
written; any other text, a header and a refusal of the proxy are sealed as they are written. A page
served elsewhere passes CORS: the server lets the headers it asks to send and shows every header it
answers. A server that refuses the key of its route answers 424 with the fix,
`set proxies key <name>`, so the page never takes it for a refusal of its own key nor for a server
down for a while, which it asks again; one that redirects answers 424 naming where,
`set proxies url <name>`, since a redirect followed would carry the key elsewhere; an url no client
of the build reaches answers 424 too. A server that cannot be reached, or that cuts a body short of
the length it announced, answers 502; a request this server stops before its answer goes answers
503. A route the configuration does not name answers 404. The request out goes on a thread of its
own, which hands the answer of this server the head of its answer, then its body as it comes; a
client that leaves lets it go. A server that hides its own key some other way, deeper than the JSON
a page decodes or in pieces across events, betrays a key it holds, which no filter stops, so a key
goes only to a server trusted with it. The client speaks HTTPS: LibreSSL built with the binary on
Windows, the system OpenSSL elsewhere.

## HTTP and security

- `GET /` serves the embedded page, `GET /client.conf` the site configuration, `POST /mcp` the MCP,
  `/proxy/<name>` the servers it proxies, `/conversations` the conversations (see Conversations
  API), behind the same checks.
  The site configuration is `client.conf` of the directory the server runs in, else the one it
  embeds, which names the backend by a relative URL, `set mcp url backend mcp`, so the page reaches
  the server that serves it on any port and behind any proxy or path prefix.
- On a loopback address, `Host` must name loopback and the port, against DNS rebinding.
- `GET /` and `GET /client.conf` answer anyone, as the page loads before it knows a key, and so do
  the preflights a browser sends; everything else needs the key once it is set.
- Once `server key` is set, every request needs it as `Authorization: Bearer <key>`, whatever the
  address the server listens on, the address it comes from and its `Origin`: a reverse proxy on the
  same machine, another user of the machine and a CLI client are all asked for it. The page sends it
  as `mcp key`, which KiSS keeps out of the context of the model.
- With no key, on loopback, a request without `Origin` (a CLI client) or from the origin of the page
  itself passes, and a request from any other origin is refused: without that rule any site the
  user visits could run commands through `fetch`.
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

## Batches

Each batch ends with a test from end to end on a Linux machine, a KiSS page running a command
through the binary.

1. Skeleton: the engine with the `server` module, `server.conf`, HTTP, page, security, MCP of both
   eras, the config tool, the console and the log.
2. Process layer on POSIX and the shell tools, output repair and truncation, SSE and cancel.
3. The view tool.
4. Windows: process layer, OEM decoding, the PowerShell bootstrap, checked on Windows 10 and 11.
5. Static builds of the three platforms.
6. The conversations, a file each, the agent of the server, and the pages that follow them.
