# KiSS core

The reference of `core/`: what KiSS does, written once, whoever hosts it. [BACKEND.md](BACKEND.md)
tells what the server adds, [FRONTEND.md](FRONTEND.md) what the page adds.

## Help

The CLI tells of itself, the same to a person and to a model:

- `help` lists the commands and the settings, `help <word>` tells one, `help all` everything;
- a line that ends on ` ?` tells what may follow it, as on a router: `set endpoints ?`. At the end
  of a value already begun, a `?` is text.

Each command, module and key carries its words where it is declared, so nothing else lists them:
the config tools point a model to `help`, and the build writes [CLI.md](CLI.md) and
[CLI-PAGE.md](CLI-PAGE.md) from it. A thing without its words, or an example that no longer reads,
fails the build.

## One core, thin hosts

The core starts no thread and reaches no socket, clock or file: whoever hosts it hands it what
happened, the moment and the chance, and does the one thing it awaits, a request sent, a pause, a
file written, a tool run, an answer of the user. The server links it as it is and the page runs it
compiled to WebAssembly. `core/` builds on its own directory alone, so a file of it that includes
one of a host fails the build. A command, a module, a protocol registers itself by existing: a
feature adds a file, no file grows with the features, and the engine knows no module by name.

A host declares what it alone has, commands, modules, more keys for a module of the core, and the
engine reads them as its own.

```
core/engine/               the CLI: text, parse, filter, near, moment, schema, help, values,
                           registry, archive, run, complete, and the keychain;
                           folder.h, the folder of the configurations, as its host keeps it
core/commands/             one file per command
core/modules/              one file per module: its keys, its rules
core/protocols/            one file per protocol an endpoint speaks: chat, messages, responses
core/lib/conversation.cpp|h
                           the conversations as a file, and their tree of entries
core/lib/library.cpp|h     the conversations of a host, held in memory: what each follower is to
                           apply, and the files it owes; it tells its host each change and waits
                           for none
core/lib/actions.cpp|h     the actions of the user on the conversations, and the messages that
                           come due
core/lib/turns.cpp|h       the turns of the conversations, one at most in each
core/lib/turn.cpp|h        one turn of the agent as it goes, a machine that names what it awaits
core/lib/pulse.cpp|h       the clock of a turn
core/lib/compaction.cpp|h  the history as the model reads it, and what folds of it
core/lib/protocol.cpp|h    how an endpoint speaks: a request as a protocol writes it, an event of
                           a stream as it reads it
core/lib/reply.cpp|h       a reply of an endpoint as it is asked: its stream read, its attempts
core/lib/models.cpp|h      the models of the endpoints: the list of one, the endpoint and the
                           model a conversation answers with
core/lib/mcp.cpp|h         an MCP server as it is asked for its tools or for a call, and the
                           session of each
core/lib/listing.cpp|h     the servers that have not listed what they serve, which a host asks in
                           the background
core/lib/remote.cpp|h      a server an item names: its url, key and headers, their rules, and a
                           request as a host sends it
core/lib/doors.cpp|h       how the MCP servers stand to their keys, and what a page that unlocks
                           them does next
core/lib/tools.cpp|h       the tools a host serves, each source registered by its file
core/lib/output.cpp|h      UTF-8 repair and head plus tail truncation
core/lib/prompts-page.cpp|h
                           the texts of webui/src/prompts.json, which both hosts embed
core/lib/json.h            the JSON KiSS reads and writes, over yyjson
core/lib/log.cpp|h         what the core tells its host, one line per event
core/tests/                the laws, one file per concept; laws.h counts them, bodies.jsonl holds
                           the very bytes of the requests
```

## The CLI

The user types it, and the model sends it through the `config` tool of the host. Every line stands
alone, a key named whole, so there is no mode to enter or leave and no line depends on another.

```
batch   = line { newline line }              a line opening with ! is a comment
line    = command [ "|" filter ]
value   = bare | "json string" | 'literal'
filter  = ( "include" | "exclude" | "begin" | "count" ) pattern
pattern = the rest of the line as written    a regular expression minding case, | included
```

[CLI.md](CLI.md) lists the commands and the keys. `copy`, `write`, `erase` and `prune` run alone,
the last two once confirmed. `write` with a key or an item keeps that one, the startup-config else as
it was.

One verb per gesture: `set` and `no` write a line of the configuration, `copy` a configuration
whole, `write` the startup-config, `erase` removes a configuration or conversations whole, `show`
reads every one of them. A line that runs alone is the only one of its batch, so a batch never both
writes and erases a file.

A line takes one filter, after its first pipe outside quotes, as IOS does: `| include ^set
(tools|style)` reads whole. An output comes whole, as long as it is, the filter narrowing it.

### Words

A key is two fixed words, a module then a key, but for the modules that are one key each, `model`,
`system-prompt` and `automation`, what every conversation starts from. A key of a collection takes
the item name next, and the value always comes last. The word after a collection names a key when it
names one, else an item.

A word that names something already there may be any prefix that names it alone, the way Cisco IOS
reads a line: a command, a module, a key, a filter, the value of an enum (`set tools use bash al`
sets `always`), `all` and `memory`, the item of `no` and `show`, a configuration (`copy run start`),
a conversation by its id. An exact word always wins, and the configuration keeps the whole word. A
word that may be new is written whole: the item of a `set`, a save a copy creates, and every value
but the one of an enum, `model` included.

Right after `set`, `no` or `show`, the words of longer commands and the names of the modules
compete: on a page, `show d` is ambiguous between `diff` and `display`. A module named as a word of
a longer command is refused as it registers. A collection is named in the plural, `endpoints`,
`tools`, `saves`, `models`, its singular, a prefix of it, naming it too but for `model`, a key; an
acronym, `mcp`, or a whole, `display`, keeps its one name.

Every word completes: the words above, the items set and those their sources serve, the filters
after a pipe, and for a value its current one, a secret aside, and the items of the module it names.
`set model hf/` offers every model of `hf`, `set conversation title` the title the conversation
holds, to change it from there.

### Output

Every line an output writes, `help` aside, is one of four: a command, which pastes back as it is, a
change after `-` or `+`, a note after `!`, which a paste skips, or an error after `%`. What a
listing reads goes in notes: the saves with their dates, the conversations by id, the one the batch
runs in marked `*`, the words that may follow a line that stops short, and `count` in the words of
IOS, `! number of lines which match regexp = 12`. A batch always answers, `! no change` when it
writes nothing and changes nothing.

A listing from many sources goes by group, `! <group>` over its lines, with why its server failed
when it did: `show models` by endpoint, `! endpoints hf`, `show tools` by who serves it, `! KiSS`,
`! pages`, `! mcp exa`. An item that has a setting shows by its lines, another by its name, and
`show models hf/` names one by a prefix. A setting no server listed goes last, under
`! unavailable`, and stays until a `no` drops it. A module without sources reads at the margin.

A value given to `no` must match the one in force. When the last setting of an endpoint goes,
its model settings go with it. When the last setting of an MCP server goes, its tool permissions
go with it. KiSS reads both from the configuration, even when the server is offline. A server
added again under the same name starts without them, even in the same batch.

The usual rules still apply. If `set model` names the endpoint, clear or change it in the same
batch. A page must also stop using an MCP server as a proxy before removing it. A conversation
keeps its own model.

### Messages

Two rules hold every word KiSS writes. The CLI is the same with itself: one line, in lower case,
with no final period, keys and values verbatim, what was typed in double quotes, what KiSS names
bare. Everything else KiSS tells the user or the model opens with a capital, the result of a call,
the error of a turn, a status line, unless it opens on a URL, written as it is; what a server
answers goes as it came.

An error in a batch names its line, and the batch ends on `% nothing applied`. A fix follows an
arrow.

```
% unknown command "sow", did you mean show
% ambiguous word "d": diff display
% nothing goes after copy running-config a: b
% "2" is above 1
% no endpoint yet -> set endpoints url <name> <url>
% the user refused the change
! no line matches
```

## The configuration

Where a thing is kept follows from what it holds for:

- every conversation: the configuration, in the running-config until `write` keeps it;
- one conversation: its own file, written at once, never a configuration;
- one browser: that browser, as the width of the sidebar or a draft, never a server.

A configuration is the running-config, in memory, the startup-config, which the host starts on, or a
save by its name. Each one kept is a file of set lines, the startup-config listed among the saves.
`copy running-config lab` keeps the running configuration as the save `lab`, `copy lab
running-config` goes back to it, `show saves` lists them, oldest first. `erase running-config` goes
back to what lies below it, `erase startup-config` has the host start on it, `erase lab` drops the
save. The name of a save holds letters, digits, and `-`, `_`, `.` past the first, so it names one
file and no other.

A partial `write` that removes a server from the startup-config also removes its model settings
or tool permissions. Saving a server or its URL also drops settings for models and tools that
no longer have any in the running configuration, so a replacement cannot inherit them. If a
partial write would break a module rule, the startup-config stays as it was.

A configuration kept drops what no key takes anymore, a key gone or a value its key no longer takes,
wherever it is read; a line naming one fails.

### Values

A value resolves through layers, the first that holds it winning, as on a device of Cisco IOS:

1. the running configuration, a key it takes back giving its reset value at once;
2. the layers its host puts below: the factory configuration, only what differs from a reset value,
   and on a page the `client.conf` of its site over it;
3. the reset value the key declares.

`no` takes back what the running configuration sets, the layers below giving their value again, as
IOS goes back to the default. A key it sets nothing for that a layer below holds is taken back by a
line of its own, `no shells command powershell`, as IOS keeps `no ip http server`: its reset value
applies, and an item whose every key is taken back goes. `show running-config` writes that line, a
save keeps it, the start reads it back, a `set` of the key replaces it, and `erase running-config`
drops it with the rest. A `no` line that takes back nothing stays out at the start.

A save keeps what the running configuration sets only, its `no` lines included, and every
configuration shows as it runs, over what the site sets: a `client.conf` changed reaches every save
without being written in it. `show diff` compares two of them through the layers below, a reset
value that goes shown too. `show running-config all` lists every key of every module with its value,
the modules in the order of their names, and asks no server what it has.

A value is read by the kind of its key: a string, a number within its bounds, a whole one within
what an int holds and one in seconds within a day, an enum by any prefix that names one value, a
secret, or a url: `http://` or `https://` in small letters, a host after it, with no blank in it,
kept without the slashes it ends on, `"ftp://far.example" is not http or https`,
`"far.example/mcp" is not a URL`. The url of an endpoint or of a route holds no `?` nor `#`, as a
path follows it. A value that is `?` alone is written in quotes, as a line that ends on ` ?` asks
for help.

### A batch

1. Every line compiles before the first one runs: the command resolves, whether it runs alone is
   checked, its arguments parse, its filter compiles.
2. The lines run in order on a draft, a copy of the running configuration.
3. What the user is to answer stops the batch once every line ran, before the rules.
4. The rules of every module hold on the draft, then the host checks and readies what it must: the
   routes of a proxy on a page, the address of a server.
5. The draft replaces the running configuration, the modules whose keys changed apply, and the batch
   answers with its output, then its change, `-` then `+`: every register the running layer moves,
   read through the layers before and after, a register of an item existing while one of its keys
   has a value through them.

A failure at any step applies nothing. A copy or an erase of a file, and what the conversation keeps
of its own, are written once the batch holds and the host is ready, so a batch that fails or waits
for the user writes nothing.

The engine never waits: when a batch needs something of its host it stops, applies nothing, and
names it, the items a module serves, what a command of the host says, the answer of the user; the
host answers, and the batch runs again from its first line, on the configuration as it stands then.
So no batch holds the configuration while it waits, and another runs meanwhile. A batch of a stopped
turn neither starts, nor asks, nor stores anything.

### Items and their sources

Two modules know items beyond those set: `models`, the models every endpoint lists, and `tools`, the
tools of the host and those of every MCP server. KiSS remembers what each server listed last, or why
it failed, one list for an endpoint whatever its protocol, the answer to the request made last alone
replacing it and a list that does not read leaving the one before, and what only reads, `show` and
completion, reads that memory. A server is asked:

- in the background, once the configuration names it, at the start as after a change of its url, its
  key or its headers, then every `scan-pause` seconds while it fails;
- when a `set` names an item of it that KiSS does not remember, that server alone;
- by `scan`, every server at once;
- by a round of a turn, an MCP server with no session that did not fail.

Each request for a list is given 10 seconds, or the `timeout` of its item when shorter, whatever a
reply or a call may take, so a server that never answers holds nobody.

A `set` names an item its module holds, one KiSS remembers or one its server serves; a server that
fails refuses the line with its error, and a name near one served tells it,
`unknown tools "nowhere"`. `model` names an endpoint of the configuration, the model left to the
endpoint: `set model llama-server`, the endpoint alone, takes the one model that server lists. The
start asks no server, so the startup-config sets any name. The name of an endpoint or of an MCP
server cannot contain `/`: the first one ends the name, so `hf/Qwen/Qwen4-35B-A3B` is the model
`Qwen/Qwen4-35B-A3B` of `hf`.

A batch that asks a server stops for it. Those of the user are asked for the draft, so one batch
gives an endpoint its url and sets one of its models; those of a model for the configuration as it
applies, so nothing it writes reaches the network before the firewall lets it.

### The start

The startup-config, on a page after the `client.conf` of its site, enters as IOS boots: a line the
parser refuses stays out, then the rest goes block by block, an item with all its lines, a block a
rule refuses staying out and tried again once others entered, as one item may name another. The host
tells each one, `startup-config skips shells z: shells: shells command z is not set`, and starts on
the rest, so the running configuration always holds the rules. The factory configuration holds them
too, or the host does not start.

A line that would have set a guarded register, `tools use`, and stays out, for its value or for
quotes that do not close, closes that item instead: the line that sets it to its least open value
stands for it, `startup-config skips line 3: tools use: "off" is not one of never ask always; "set
tools use bash never" stands for it until the line is fixed`. So a file written for another version
opens no tool it meant to close.

## The firewall

Two hands send batches. The administrator of the host, at its console, in its startup-config or as
the user of a page that hosts itself, only confirms an erase or a prune. Anyone else comes through
the `config` tool, a model, an MCP client or a line typed in a conversation of a server, and is
guarded, as a model may write its lines. What it may change is read on the effect of its batch,
never on its words: `set`, `no`, `erase` and `copy` all end as a change of resolved values, guarded
alike. Between the rules and the commit, that change is read key by key:

- a url asks when it takes a value, as the conversation or the arguments of a call would go there;
  one the running configuration or the startup-config already holds for that item does not ask;
- a guarded register asks when it opens: `tools use` moved toward its more open values, `never`,
  `ask`, `always`; closing never asks;
- a `copy` or a `write` to the startup-config or to a save asks;
- a key of the administrator, which only a server has, is refused.

The question shows the lines and takes once or refuse: nothing turns it off, and an answer covers
its batch only. Everything else, the model, the system prompt, the headers, the sampling, the
model changes freely, the change shown in its output.

An `erase` or a `prune` asks whoever sends it, the user too, as IOS takes its `[confirm]`. The yes
names what the question was about: a conversation that came since has it asked anew, nothing erased.
Several erased by their ids are asked once, each told by its title. A word naming a configuration
names no conversation, and `erase conversations` keeps the pinned ones, which go only when named.

### Secrets

KiSS shows no secret, to the model nor to the user: `show` writes `! endpoints key hf is set`, a
change `! mcp key sandbox changed`. A `set` line that leaves its value out has the user asked for
it, whoever wrote the line, `! the user typed mcp key sandbox`. The model writes no value of a
secret: its line is refused, the answer naming the line that asks. A line kept in a conversation
holds `<removed>` in place of the value it wrote, even a line that does not read, and `<removed>` is
never a value: a `set` refuses it, so a line pasted back keeps the secret it masks.

The secrets of an item go with it to a url the user lets the model give it, the question naming
them, `! endpoints key u goes with it`, so a key is never typed again for a url that changes. A
secret and a url born in one batch go together, in either order.

A module reads a secret as `<removed>`: the keychain alone reads its value, and puts it at one place
as a request leaves, the header `auth-header` names, `Header` or `Header: Scheme`, to the url the
configuration names with it. The headers of an item never name that header, and no request that
carries a key follows a redirect.

What a tool reads is not filtered: a model that opens a file holding a key reads it, and the
conversation keeps it, as its export does.

## Conversations

A conversation is a tree, kept flat: every entry holds its id, the entry it follows and the moment
it entered, and the conversation holds its leaf, the entry the thread ends on. The thread is the
path up from the leaf, and so is the history the model reads. An entry is a message of the user, a
reply of the model, one whole turn round by round, or a line of the CLI with its output, which the
model never reads.

An entry that settled never changes. An edit enters the new text beside the message it edits, a
retry a new answer beside those a message had, each from the very prefix the other had, so the
endpoint reuses its cache. A branch comes back as it was last written in. A line of the CLI removed
leaves the tree, what followed it following the entry before it, the thread going where that of a
message pruned goes when it ended there; a conversation it leaves empty goes with it. The
configuration belongs to no branch: a command of one branch stays applied when another shows.

A conversation dates from its last answer: a command, a branch shown, a pin or a title dates
nothing.

One file format holds one conversation or many, marked `kiss`, every branch, every id and every pin
in it, read whole or refused with where it goes wrong: every conversation once, every entry id once,
every parent before its child, a leaf that ends a branch. A server keeps a file of it for each
conversation, a browser a record, and an export is one.

Any conversation reads from any other: `show conversations` names them, `show messages <id>` lists
the messages of the thread one shows, numbered from the first, and `show messages <id> last`, or a
number, gives the text of one as it was written. The thinking, the calls and the summaries of a
reply stay out, a reply that wrote nothing for the user is no message, and a reply that goes on says
so.

### What leaves a conversation

`prune` leaves the thread and nothing else: every version an edit or a retry left goes, with all
that followed it. It asks whoever sends it, as an erase does, and anew when a branch grew since the
question. A model may run it while it answers, the thread being the one it answers in. The action
`prune` takes one message of the user away with all that follows it, never an answer alone, which
would leave two messages of the user in a row: the thread, when it ended there, goes to the version
before it, else the one after, else ends on what stood before it.

A title the conversation took of a message that leaves is taken of the first one that stays, so
nothing in its file tells of what left. What its calls did stays done, and a message it scheduled
stays scheduled.

### What a conversation keeps of its own

`conversation` holds what the conversation a batch runs in keeps, written, taken back, shown and
told as the keys of any module, with the batch. It is no configuration: no save keeps it, no `copy`
moves it, `show running-config` leaves it out, and a line typed out of any conversation finds none.

`model` is the default, `conversation model` stands over it in one conversation until `no
conversation model`. A conversation that opens keeps none, whoever opens it, so the default answers
it; only a copy keeps the model of the conversation it copies. A default that moves under a model
the conversation keeps says so. An endpoint gone leaves the conversation on an error that names it,
never on another model.

A conversation takes its title from its first message; one the CLI opened has none until then.

### Automations

```
set automation 10 "Note in your memory what we decided"
no automation 2
```

An automation is a message that enters every conversation as one of the user, once: when the reply
to their message of its number ended, or a later one, in a turn like any other. The entry holds the
message and `automation`, its number. The messages of the user that wait enter first, then the
automations due, the lowest number first; none enters after a reply stopped or failed, and none
counts as a message of the user. A branch that opens before it has it enter again.

The factory configurations hold one, `automation 2`, which asks the model to title the conversation
with `set conversation title`. Its text is the only thing that makes it a title: another one, set
under the same number, takes its place.

### Scheduled messages

```
set conversation at +40m Look at the encode, post it once done
show conversation
no conversation at 2026-12-23T22:47Z
```

A message enters the conversation at that moment, once, the model answering it as it answers the
user, no page open. A moment is set by a delay from now, `+30m`, `+2h`, `+1d`, `+1h30m`, to the
nearest minute, a year at most. It is held, shown and named in UTC, `2026-12-23T22:47Z`, the output
naming it whole, `+ set conversation at 2026-12-23T22:47Z "..."`: setting one types no time and no
date and nothing is read in the time of the machine, so a moment comes due when it was meant to
whatever the time zone of the machine does, and `no` takes it back by that name, whole or by a
prefix that names it alone. There is one message a moment, as many moments as wanted, and nothing
repeats: the model schedules the next one from the turn of this one, until the work is done. Erasing
the conversation takes them all.

The entry holds the message as it was written and its moment, `scheduled`. The model reads it behind
the `scheduled` text of `prompts.json`, `Scheduled message of 2026-12-23T22:47Z, the user is away:`,
the same at every request, so the endpoint keeps its cache. It leaves the schedule in the very
change that enters it, so it enters once. It waits for a turn of its conversation to end, and never
joins the messages that a failed turn drops. Several due at once enter a second apart.

Nobody is there: what needs the user is refused at once in that reply, `Nobody is here to agree,
this message was scheduled`. A message the user writes meanwhile brings the questions back.

A server that was off at the moment skips the message: as it starts, the line that set it enters the
conversation, `% missed, KiSS was not running`. A detached page keeps no schedule, as it may close.

### Messages between conversations

```
send new on hugging-face/Qwen/Qwen4-35B-A3B "Read /srv/app/main.c and send me the bugs you find"
send copy "Try the other way, and tell me which one is shorter"
send 4f2a "Look at the tests too"
```

`send` writes to another conversation, whose model answers there: one that opens for the message,
one that opens on a copy of this thread, or one that stands. There is no other notion: what opens is
a conversation as any, which the user reads, writes in and erases. A new one keeps no model of its
own and the default answers it, a copy keeps the model of the conversation it copies, and `on` names
another for either.

The message enters the other conversation as one of its user: its model answers it there and knows
of no sender. Nothing comes back by itself and KiSS wakes nobody up: whoever sent reads the answer
with `show messages <id> last`, which says `still writing` until it is over, and writes again with
`send <id>`. So the one that sends drives the others, and no two models answer each other unless one
is told to. A message for a conversation that answers waits as one of the user does, and enters
between two rounds. `stop <id>` ends the turn that runs in another conversation as its user would:
the conversation stays, with what its model wrote so far, and a line that stops a conversation where
nothing runs says so.

A model out of a conversation, an MCP client, sends nothing.

A copy holds the thread up to the call that made it, which answers there that this is the copy; the
calls after it in the same round stay out.

## Events and actions

Whoever shows the conversations follows them by events and changes them by actions: a page attached
to a server over HTTP, as BACKEND.md tells, a detached page within itself, by the very same ones.

### Events

One JSON object per line, each changing what the follower holds at its path, conversations by id,
then the keys and indices of the file format. The core keeps no history of events: it knows what
each follower has and sends what it lacks. The first one sets every conversation, with the protocol
of the events and the moment on the clock of the host, in milliseconds since 1970:

```
{"set":[],"value":{"protocol":2,"now":1792220666396,"conversations":[...]}}
```

| Event                                               | What it does                                                         |
| --------------------------------------------------- | -------------------------------------------------------------------- |
| `{"set":["<id>"],"value":{...}}`                    | a conversation that came or changed, whole, `null` once it is gone   |
| `{"add":[...],"text":"..."}`                        | the text a string of a turn gained                                   |
| `{"add":[...],"value":{...}}`                       | a new entry, a line of the CLI among them, round or call             |
| `{"set":["<id>","entries",<n>],"value":{...}}`      | the reply whole once it ends                                         |
| `{"set":["<id>","leaf"],"value":"..."}`             | the entry the thread ends on                                         |
| `{"set":["<id>","title"],"value":"..."}`            | the title the conversation takes                                     |
| `{"set":["<id>","model"],"value":"..."}`            | the model the conversation keeps, `null` once it keeps none          |
| `{"set":["<id>","scheduled"],"value":[{at, text}]}` | the messages it scheduled, by their moment, `null` once none is left |
| `{"set":["<id>","pinned"],"value":true}`            | the conversation pinned, `null` once it is not                       |
| `{"set":["<id>","updated"],"value":<n>}`            | the moment the reply entered, which orders the conversations         |
| `{"set":[...,"calls",<n>],"value":{...}}`           | a call whole, once its outcome came                                  |
| `{"set":[...,"rounds",<n>,"opaque"],"value":{...}}` | the items the protocol of a round keeps, whole, as one more came     |
| `{"set":["<id>","turn"],"value":{...}}`             | the pulse of the turn that answers, `null` once it ended             |
| `{"set":["<id>","asking"],"value":{...}}`           | the question the turn asks the user, `null` once settled             |
| `{"set":["<id>","waiting"],"value":[{id, text}]}`   | the messages that wait for the turn, `null` once none does           |
| `{"set":["<id>","unwritten"],"value":"..."}`        | why the host does not store the conversation, `null` once it does    |

New entries come in order, then the fields that changed. A reply brings its entry, and the message
it answers when that enters too, then what it gains as it grows, then its entry whole once it ends,
with the calls that stand, its stats and any error. Browsing moves the leaf alone, even when the
branch is long. A command removed or a tree taken from another writer sends the conversation whole,
followed by its turn, its question, its waiting messages and why it is not stored.

```
{"add":["<id>","entries",3,"rounds"],"value":{"reasoning":"","text":"","calls":[]}}
{"add":["<id>","entries",3,"rounds",0,"text"],"text":"Hel"}
{"set":["<id>","entries",3,"rounds",0,"calls",0],"value":{...}}
```

### Actions

An action has a name and a JSON body. The host checks its target and applies it in one step; every
follower, the one that sent it included, sees the outcome through its events.

| Action    | Body                                                                                  | What it does                                                                                                               |
| --------- | ------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------- |
| `send`    | `{text, id?, turn?}`                                                                  | a message after the thread, a turn answering it; one sent while a turn runs waits for that turn                            |
| `command` | `{input, id?}`                                                                        | a line the host runs as its config tool does, its forms asked as the turn of the conversation, its output after the thread |
| `edit`    | `{id, entry, text, turn?}`                                                            | a version beside a message of the user, a turn answering it; other words for a message that waits                          |
| `retry`   | `{id, entry}`                                                                         | a new answer to a message, or beside an answer                                                                             |
| `browse`  | `{id, entry}`                                                                         | the thread goes to the last entry written under that one                                                                   |
| `stop`    | `{id, turn}`                                                                          | the named turn stops                                                                                                       |
| `answer`  | `{id, question, verdict}`, `{id, question, response}` or `{id, question, output, ok}` | the question of that number settled, the first answer winning                                                              |
| `pin`     | `{id, pinned}`                                                                        | the conversation pinned or not                                                                                             |
| `drop`    | `{id, entry, turn?}`                                                                  | a line of the CLI leaves, its conversation going when it was the last one; a message that waits leaves the turn            |
| `prune`   | `{id, entry}`                                                                         | a message of the user leaves with all that follows it, its conversation going when nothing stays                           |
| `erase`   | `{ids}`                                                                               | the conversations go, the turn of each stopped                                                                             |

`send` and `command` without `id` open a conversation. `turn` names the turn the pulse shows, sent
with `stop` and with a message sent during that turn; without it, a send follows the conversation as
it stands on arrival. For `edit` and `drop`, an action with a turn addresses the messages that wait
alone, one without a turn the history. The verdict is `once`, `always` or `refuse`; the response is
`{"action":"accept","content":{...}}` or `{"action":"cancel"}`.

An action is refused with why: a body that does not hold, a conversation or an entry unknown, a turn
that does not start, or a conflict. A turn that runs conflicts with every action on its conversation
but `send`, `stop`, `answer`, `pin`, `erase`, and `edit` and `drop` of a message that waits; so does
a turn, a waiting message or a question that no longer stands.

## A turn

The model answers round by round, each round reading the running configuration as it stands, until a
round calls nothing or `tools max-rounds` is reached: what a call changes, a tool opened, a model, a
system prompt, holds from the next round on. One turn at a time answers in a conversation, and the
conversations answer beside each other; a server of models running one at a time loads them in turn.

A turn answers with the endpoint and the model its conversation keeps, else those of `model`,
else the one model of the one endpoint, any other choice being the user's, since a router loads
whatever model it is asked for. A request holds at most one system message, first, the system prompt
alone, the same from round to round.

A turn keeps what settled: what streamed, the calls that ended before a stop, and the one a stop cut
while it ran, with the output it gave, then `Stopped before it answered: the tool may have acted`; a
call never sent leaves nothing. A call reaches its tool only once its conversation is stored holding
it, so a host that stops mid turn starts again on what it held, and a call whose conversation is not
stored does not run.

### Messages that wait

A message sent while a turn runs waits for it, and steers it: once the calls of a round ran, or the
reply ends, the reply closes there with what it spent, and the same turn answers the message in a
new reply, even if another branch shows meanwhile. The conversation holds a message, an answer, a
message, an answer, as if each had been sent once the answer before it was over. One message enters
at a time, in the order they came. Nothing is cut short for it: a stream and a call go to their end,
and a question to the user stands until it is answered; Stop is what stops them.

While it waits, a message is named by the id it will enter under: `edit` gives it other words,
`drop` takes it back, and neither reaches one that entered since. A turn that ends on what went
wrong, a stop among it, drops the messages that waited. A line of the CLI is refused while a turn
runs.

### Calls and questions

The tools the model sees are those of its host, each by its own name, `bash`, `view`, `config`, as a
router names its interfaces, then those of every MCP server, by the name the server gives or by
`<server>_<name>` once a tool before holds that name; a tool whose prefixed name is taken too, or is
no name a model API takes, is left out with an error. The configuration sets a tool of a server by
its item, `set tools use exa/web_search_exa always`, so a setting stays with its server whatever
name the model calls the tool by.

A tool on `never` is never seen by the model, and a call reaches its tool only while it is not on
`never`, as it stands when the call goes. A tool on `ask` asks the user before each call. A result
reaches the model within `tools max-output` bytes, whatever tool answers, its head and its tail;
past it, `Long output with N bytes hidden from context` stands between them.

A turn that needs the user poses a question, numbered, `question`, and waits. An answer names that
number, so one to a question that stands no more settles nothing; Stop withdraws it and ends the
turn. The time the user takes leaves every clock of the turn.

- `{"kind":"call","tool":...,"args":...}`, a call of a tool on `ask`, takes a verdict: `always` runs
  `set tools use <tool> always`, `refuse` answers `The user refused the call`.
- `{"kind":"form","server":...,"input":...}`, a form a tool asks the user to fill, `input` the MCP
  input request, takes a response: the call runs again with it, or answers `The user answered
  nothing`. The `config` tool of the host asks this way for a secret to type or a change to let. A
  form whose fields are other than text or yes fails the call unasked.
- `{"kind":"run","lines":...}`, a call of `client_config` the attached pages of a server run, takes
  what the lines answered, the first page to answer winning.

### Protocols

An endpoint speaks the protocol `endpoints protocol` names: the protocol builds the request from the
history, carries the key and reads the stream, and the rest of KiSS sees the same deltas whatever it
is. A round keeps what its protocol needs back and nothing else rebuilds, a signed thinking block,
an encrypted reasoning item, what a chat endpoint adds to a call, and sends it back to that protocol
only. A line of the stream that does not read stops the turn, naming the endpoint and the line.

- `chat`, by default: the chat completions of OpenAI, the open standard of llama.cpp, vLLM and
  Hugging Face, the key as a bearer token. A tool message holds text only, so the images of a round
  follow its results in one user message.
- `messages`: the Messages API of Anthropic, the key in `x-api-key`, the betas the headers of the
  endpoint name joining its own, the thinking summarized and sent back as it came, the prompt cached
  an hour up to its last block, every tool streaming its arguments, the images of a call in its
  result. A signed block is bound to the system, the tools and the messages before it: one the
  configuration changed since is dropped by the API and thought again, never refused. It takes its
  tokens from `models max_tokens`, else from what the endpoint lists of the model, else asks for it;
  `min_p`, the penalties and `seed` never go.
- `responses`: the Responses API of OpenAI, stateless, the whole history sent every round and
  nothing stored on the server, the key as a bearer token, the system prompt as its instructions,
  the reasoning streamed as its summary and sent back encrypted, the images of a call in its output.
  `max_tokens` goes as `max_output_tokens`; `top_k`, `min_p`, the penalties and `seed` never go.

A model holds no parameter its protocol never sends. `reasoning_effort` goes as the template of the
model reads it.

The images of a call go to the model with its result, every round, when the list of the endpoint
says it sees them, `architecture.input_modalities` or `capabilities.image_input`, or says nothing; a
model that does not reads the line its result keeps of each, `Image image/png, 4096 bytes`.

A round ending without text or a tool call is an error. So is a refusal, `stop_reason: "refusal"` of
`messages`, with its category when given, `delta.refusal` and `content_filter` of `chat`,
`response.refusal.done` and `content_filter` of `responses`: the turn drops that round before
running any of its calls, keeps the earlier ones and reports it. A reply the output limit of the
model cuts, as a summary is told cut, runs none of the calls of that request, as the last may be cut
short: the turn fails on `Endpoint hf cut the reply at its output limit, its calls did not run`.

```
set endpoints url claude https://api.anthropic.com/v1
set endpoints protocol claude messages
set endpoints url openai https://api.openai.com/v1
set endpoints protocol openai responses
set endpoints auth-header azure api-key
set endpoints auth-header h 'Authorization: Token'
! every model, by endpoint, with its settings
show models
set model hugging-face/Qwen/Qwen4-35B-A3B
set models temperature hugging-face/Qwen/Qwen4-35B-A3B 0.6
! every setting of that model, gone
no models hugging-face/Qwen/Qwen4-35B-A3B
```

### Compaction

```
! fold at 100k tokens, the last 4 steps kept as written
set models compaction-trigger-tokens hugging-face/Qwen/Qwen4-35B-A3B 100000
set models compaction-preserve-steps hugging-face/Qwen/Qwen4-35B-A3B 4
```

A model compacts its history once a request held as many tokens as `compaction-trigger-tokens`, its
prompt and what it generated as the endpoint counted them. Before the next request, the steps the
model reads but the last `compaction-preserve-steps` fold into a summary, a step being a message of
the user or one round of a reply. The summary asks the endpoint the very prefix it cached, the same
system prompt and tools, so only the ask is new to it; it streams as a round of the turn, and the
next request reads it, then the preserved steps, in place of what it folds.

The history keeps every step, so what the model reads follows from it alone: an export, a reload or
a change of trigger, preserve or model leaves it as it is, and an edit or a retry before the summary
opens a branch without it. A summary that writes nothing, or that the output limit of the model
cuts, `finish_reason` length, `stop_reason` max_tokens or `response.incomplete`, fails the turn.

`compact` folds the history at once, whatever the trigger. Typed by the user, a turn of its own
writes the summary after the line, in an entry holding `compaction` that a retry writes again,
failing with `Nothing to compact` while no step lies past the preserved ones. Run by the model, the
history folds before its next request; when a message waits, the summary belongs to the reply that
called it. It runs only in a conversation, so a console and an MCP client are refused.

## MCP servers

KiSS calls the tools of any MCP server over Streamable HTTP, in the era it speaks: one that answers
`server/discover` with 2026-07-28 gets the envelope and the headers of that era on every request,
any other the `initialize` handshake of 2025-06-18 and its session.

Its tools are listed once a session, kept while its url, key and headers stay, and forgotten once
the configuration no longer names it. A round asks the servers that have no session one after the
other. A request that fails closes the session; the server goes on serving the tools it listed last,
each call opening it again or answering its error. One that fails to list holds no round after that:
the host asks it again in the background. The tools and the system prompt so stay the same from
round to round and the endpoint reuses its prefill. A server never listed serves nothing.

A call declares `partialResults` and names a `partialResultToken` in its `_meta`. A server of the
2026-07-28 era that streams partial results
([SEP-2998](https://github.com/modelcontextprotocol/modelcontextprotocol/pull/2998)) sends each
piece as it comes: the call shows their whole lines up to `tools max-shown` bytes, its result takes
their place, and only the result reaches the model. A call stopped once sent keeps what it showed
within `tools max-output` bytes.

A server may ask the user, the form mode of MCP elicitation: a call that answers `input_required`
poses its form, and goes again with the answers, which never reach the model.

```
set mcp url sandbox https://example.com/mcp
set mcp key sandbox
set mcp auth-header exa x-api-key
! the seconds a call may take
set mcp timeout sandbox 600
! every tool, by who serves it
show tools
set tools use sandbox/str_replace never
! every setting of that tool, gone
no tools sandbox/str_replace
```

## The pulse and the log

The pulse is what a turn does now, its moments on the clock of its host:
`{"id","entry","round","phase","name","status","attempt","attempts","since","first","last","tokens"}`.
`id` names the turn, the same through every reply, `entry` the reply growing now, empty while a
command runs alone, `name` the endpoint, the tool or the server waited for, `mcp sandbox`, and
`since` when the phase began. `first` and `last` are the chunks of the round, `null` before them, as
are its `tokens`.

The phase is one of `preparing`, `connecting`, `waiting`, `generating`, `retrying`, `thinking`,
`writing`, `calling`, `running` and `compacting`. A round connects until the response headers
arrive. On HTTP 200 it waits for the first output, moving to `generating` if the endpoint signals
the start of the response before it, `message_start` of `messages`, `response.created` of
`responses`.

A request asks the endpoint to count its tokens, `stream_options` of `chat`, one per chunk counting
until it does; an endpoint that tells when its model begins streams chunks that are no tokens, so
`tokens` stays `null` until it counts them. The generation of a round runs from when the model
begins, so the tokens it thinks unseen are timed too; an endpoint that tells nothing is timed from
its first chunk, counted as long as each of the others, and a round of one chunk is timed by
nothing. What a turn spent, its tokens, the time of its generation and its whole time, measures the
system alone.

The core writes one line per event, by the module that knows its cause, at the level of its final
outcome, and its host adds the time and the source:

```
Reply started
round=1 phase=waiting name=e at=58ms
round=1 model=e/m attempt=1 headers=50ms body=75ms start=100ms first=1100ms elapsed=1100ms tokens=40
```

`at` counts from the start of the reply, excluding the time spent answering a question. Each attempt
measures its own delays from the moment the host takes the request: `headers` the status and
headers, `body` the first nonempty block, even a keepalive, `start` the explicit start event of the
model, `first` the first reasoning, text or tool delta, `elapsed` the end of the exchange, `tokens`
the count the endpoint gave. A round of `messages` adds the three counts of its prompt,
`input_tokens`, `cache_read_input_tokens` and `cache_creation_input_tokens`, the last one high when
the cache is written again. What it did not tell reads `-`, never an estimate. The line that ends a
reply gives its whole time as `system`, on the clock of `at`.

A retry that recovers is no error, nor is a tool that ran and answered a failure. An error ends on
`why=`, in the words of KiSS: the URL and status of an endpoint, never the body it answered, which
the conversation shows. The log omits prompts, streamed text, tool arguments and raw commands.

## Laws

The laws are tests that hold what this document says, checked by breaking what they guard. A law
guards what would lose data, tell a key, block a turn or mislead the user, never the wording of a
message. A rule of the core has its law in `core/tests/`, run natively as the build of the server
ends, a broken one failing it; `cli.cpp` runs the whole CLI on the core alone, the test its host.
The tests of a host hold what that host adds.

- A follower that applies every event it got, in order, holds what one that just came gets, through
  any run of changes, read at any pace: the build checks it against thousands of random changes of
  every kind, read by three followers at three paces.
- The bytes of a request are held by golden files: `core/tests/bodies.jsonl` per protocol,
  `server/tests/compaction.jsonl` and `compact.jsonl` for a summary, which sends the very prefix the
  model last read.
- A turn is handed by its laws what a host would hand it, with no thread, no socket and a clock the
  law sets.
