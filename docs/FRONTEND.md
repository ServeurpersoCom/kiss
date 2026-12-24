# KiSS page

The reference of the frontend: how the page is built, the CLI it runs on, and the laws its tests
hold.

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
  show css
  show conversations
  show version
  copy <config> <config>
  write [memory]
  write <module> <key> [name]       one key kept alone in the startup-config
  write <module> <name>             one item kept whole in the startup-config
  write erase                       erase startup-config, as IOS writes it
  erase <id>|conversations|<config>
  export [<id>|conversations|<config>]
  import
  compact                           the history folds into a summary now
  attach
  detach
  <command> | begin|count|exclude|include <pattern>

  <config>                running-config, startup-config or a save by its name
  <model>                 endpoint/model, as show models lists it

modules
  chat
    model <model>                   the one model of the one endpoint
    system-prompt <text>            none
  conversation                      kept by the conversation a line runs in, by no configuration
    model <model>                   none, chat model
    title <title>                   its first message, 60 characters at most
    at <moment> <message>           none, on a KiSS server alone, a message that enters then, once
  display
    thinking closed|open|inference  inference
    tool-calls closed|open|inference
                                    inference
    rendering thinking|reply markdown|plain
                                    markdown
    preview-argument <argument>     description, the argument every folded call shows
  endpoints
    url <name> <url>                guarded
    protocol <name> chat|messages|responses
                                    chat
    key <name> <secret>
    auth-header <name> <Header[: Scheme]>
                                    the header of the protocol
    headers <name> <Name: value; ...>
    timeout <name> <seconds>        120
    max-retries <name> <count>      1800, a reply asked again on 408, 429, 5xx, 529
    retry-pause <name> <seconds>    2, between two
    proxy <name> <server>           guarded, the KiSS server whose route holds it
  mcp
    url <name> <url>                guarded
    key <name> <secret>
    auth-header <name> <Header[: Scheme]>
                                    Authorization: Bearer
    headers <name> <Name: value; ...>
    timeout <name> <seconds>        310
    proxy <name> <server>           guarded, the KiSS server whose route holds it
  models                            show models lists them, by endpoint
    temperature <model> <number>
    top_p <model> <0..1>
    top_k <model> <integer>
    min_p <model> <0..1>
    max_tokens <model> <integer>
    presence_penalty <model> <-2..2>
    frequency_penalty <model> <-2..2>
    seed <model> <integer>
    reasoning_effort <model> <word>
    compaction-trigger-tokens <model> <integer>   none, never compacts
    compaction-preserve-steps <model> <integer>   none, keeps no step
  style
    <variable> <value>              show style lists them; bg, fg, accent set a theme
    sheet <name> <css>
  tools                             show tools lists them, by who serves them
    max-rounds <count>              1000
    max-output <bytes>              65536, the text of a call the model reads
    max-shown <bytes>               4194304, the output a call shows while it runs
    use <tool> never|ask|always     ask, always for the tools of KiSS, guarded
    preview-argument <tool> <argument>
                                    display preview-argument, the argument of this tool over it

tools
  config                            lines
```

## The page

The whole app is one file, `webui/dist/index.html`, built by Vite with every script, style and font
inlined, and the WebAssembly of the C++ it shares with the server. It talks to an OpenAI compatible
endpoint and to MCP servers straight from the browser; the KiSS server of `server/`, described in
`BACKEND.md`, is one MCP server among others.

```
webui/client.conf       the factory configuration the page bundles
webui/src/main.ts       the start: site configuration, startup-config, conversations, page
webui/src/prompts.json  what a model reads of the page: its tools, its notes
webui/src/engine/       host.ts, the page as it hosts the engine of the server; the registry of
                        what the page declares, its words, and the keychain with its seal
webui/src/commands/     one file per command the page runs itself, registered by existing
webui/src/modules/      one file per module: its keys, its checks, how it applies to the page
webui/src/lib/          the page side: sync, the conversations followed as a KiSS server tells
                        them; local, the page as the server of its own; servers, form, state,
                        conversation, db, and shared.ts, the calls of the C++ the page shares
                        with the server
webui/shared/           shared.cpp, that C++ as the page calls it: the engine of the CLI, the
                        conversations and the turns of the agent that answers in them, the very
                        sources of core/ compiled to WebAssembly into shared.wasm, which the
                        page inlines; host.cpp, what the engine reaches of a server through
                        files, given by the page instead
webui/src/rendering/    how the page shows what it holds: App.svelte, components/, thread,
                        message, round, ask, dialog, composer, sidebar, fit.ts, a field as tall
                        as its lines, markdown/, the remark and rehype stack and its incremental
                        renderer, variables.css, the variables of the page, read as the keys of style,
                        and modules/ and commands/ of the configuration that drive it: display,
                        style, show css
webui/tests/            the laws, under vitest and happy-dom
```

A file in `commands/` or `modules/` registers itself by existing, as one in
`rendering/commands/` or `rendering/modules/` does, in the same configuration. A command of the
page or a module is where the CLI meets the page: it imports what it drives in `lib/`, the
link to a server, a file, and reaches the batch it runs in through its `Context`. A plugin
declared wrong or twice stops the page at load, never later.

## The engine

The page runs the engine of the server: the grammar, the batch, the layers, the rules, the commands
of a configuration and the modules both have, `chat`, `endpoints`, `mcp`, `models` and `tools`, are
the files of `core/`, compiled into the WebAssembly the page loads, as `BACKEND.md` describes
them. Nothing of it is written twice.

`engine/host.ts` hosts it. As the page loads, it declares to the engine what the page alone has, as
data: the keys of its modules, `display`, `style`, and those it adds to the modules it shares, the
`proxy` of an endpoint or of an MCP server, the `preview-argument` of a tool; and the commands it
runs itself, `show css`, `show version`, `attach`, `detach`, `export`, `import`. The engine reads
them as its own.

A batch is a loop of attempts. Each runs whole inside the engine, which never waits: when it needs
something of the page it stops, applies nothing, and names it; the page answers, and the batch runs
again from its first line. The page answers four things: the items a module serves, the models of
an endpoint, the tools of a server, asked of the network for the configuration the engine names;
what one of its own commands says; what it finds of a module it verifies before a change applies,
the routes of a proxy; and what the user answers, every change the model opens on one card, a
secret in its masked field, an erase or a copy by its own yes. Once a batch holds, the page stores
the configurations it wrote and applies the modules whose keys changed. No batch holds the
configuration while it waits, so another runs meanwhile.

The configurations are kept in the browser as the engine writes them, their lines, under one key,
`configs`: the startup-config and every save, by name.

### Values

A value resolves through layers, the first that holds it winning, as on a device of Cisco IOS: what
the session sets, then `client.conf` of the site, then the factory configuration `webui/client.conf`
the page bundles, then the reset value the key declares. The factory configuration holds only what
differs from a reset value. `no` takes back what the session sets, the layers below giving their
value again, as IOS goes back to the default; a key the session sets nothing for that `client.conf`
or the factory configuration holds is taken back by a line of its own, `no tools use config`, as IOS
keeps `no ip http server`: its reset value applies, and an item whose every key is taken back goes.
`client.conf` takes back what the factory configuration holds the same way. A save keeps the session
layer only, its `no` lines included, and so does the startup-config; shown or exported, each reads
as it runs, with the lines of `client.conf` as those its user set themselves. A key is two fixed
words, a module then a key; a key of a collection takes the item name next, and the
value always comes last. Its kind is `string`, `number`, `enum`, `url`, `secret` or `css`, a value
of the CSS property it names, which the engine asks the browser to check as the line reads.

### A batch

1. Every line compiles before the first one runs: the command resolves, whether it runs alone is
   checked, its arguments parse, its filter compiles.
2. The lines run in order on a draft, a copy of the running configuration; a command of the page
   runs there too, and what a line gives the conversation waits for the batch to hold.
3. What the user is to answer stops the batch once every line ran, before the rules.
4. The rules of every module hold on the draft, then the page verifies the modules it verifies.
5. The draft replaces the running configuration, the modules whose keys changed apply to the page,
   and the batch answers with its output, then its change, `-` then `+`: every register the session
   layer moves, read through the layers before and after, a register of an item existing while a
   layer names the item.

A failure at any step applies nothing. A batch of a stopped turn neither starts, nor asks, nor
stores anything.

### Words

A word that names something already there may be any prefix that names it alone, the way Cisco IOS
reads a line; an exact word always wins, and the configuration keeps the whole word. That holds for
a command, a module, a key, a filter, the value of an enum (`set display tool-calls op` sets
`open`), `all` and `memory`, the item of `no` and `show`, a configuration (`copy run start`), and
what `erase` and `export` name. A word that may be new is written whole: the item of a `set`, which
may create it, a save a copy creates, and every value but the one of an enum, `chat model` included.

Right after `set`, `no` or `show`, the words of longer commands and the names of the modules
compete, so `show d` is ambiguous between `diff` and `display`. A module named as a word of a longer
command could never be told from it, so the registry refuses it.

Every word completes, on Tab or by a click on the words under the composer: the words above, the
items set and those the modules know (the models of every endpoint, the tools of every server),
listed again each time a line opens on the CLI, the filters after a pipe, and for a value its
current one, a secret aside, and the items of the module it
names: `set chat model hf/` offers every model of `hf`, and `set conversation title` the title the
conversation holds, to change it from there.

### The firewall

The model changes the page itself, so the engine guards the effect of its batches, never their
words. Between the rules and the commit, the resolved change of a batch of the model is read key by
key:

- a url, of an endpoint or an MCP server, asks when it takes a value: the page would send there
  the conversation, or the arguments of a call; one the running configuration or the startup-config
  already holds for that item does not ask, the user having let it already;
- a guarded register asks when it opens: `tools use` moved toward its more open values, `never`,
  `ask`, `always`, so closing never asks, and a `proxy` given a value.

The question shows the lines and takes once or refuse: nothing turns it off, and an answer covers
its batch only, so none given once leaves a way out open. Since `set`, `no`, `erase` and `copy` all
end as a change of resolved values, they are guarded alike. Everything else, the model of the chat,
its prompt, the style, the headers, the sampling, the model changes freely, the change shown in its
output.

The secrets of an item go with it to a url the user lets the model give it: the question names them,
`! endpoints key u goes with it`, so a key is never typed again for a url that changes. A secret and
a url born in one batch go together, in either order, the url asking the user, who refuses both at
once.

What loses data asks too: an erase asks whoever sends it, the user too, and a copy to the
startup-config or a save asks when the model sends it. Nothing is left that the user alone may do.

The page loads its images, fonts, media and styles from itself only, a Content-Security-Policy in
`index.html` saying so, which lets it compile the WebAssembly it carries; requests go anywhere, to
the endpoints and the MCP servers the configuration names. So neither an image in a reply nor a
`url()` in a style sheet ever carries anything out of the page.

A `set` line that leaves out the value of a secret asks the user for it in a masked field, whoever
wrote the line; the value goes to the draft and never enters the conversation, and the output says
`! the user typed mcp key sandbox`. The model writes no value of a secret: its line is refused, the
value having crossed its context already, and the answer names the line that asks, as the server
does. A line that writes the value of a secret is kept with it removed,
`set mcp key sandbox <removed>`, the way Cisco IOS strips a secret from what it hands out: the
brackets tell it is no value, and a `set` refuses it as one. A line that asks is kept as written, so
the history tells who gave the secret. A secret replaced reads as one line,
`! mcp key sandbox changed`.

As the page opens, an MCP server that takes no request without its key, a KiSS server with a key,
asks the user for it the same way: the page runs `set mcp key <name>`, again while the key is
wrong, until the user gives none.

## The CLI

The user types it after a `/`, and the model sends it through its tool.

```
batch   = line { newline line }              a line opening with ! is a comment
line    = command [ "|" filter ]
command = "set" key [ value ]                a secret left out is asked
        | "no" key [ value ] | "no" module item  a value is left as IOS does
        | "show" module [ word [ item ] ] | "show" module item
        | "show running-config" [ "all" ]    the overlays, or the state of every key
        | "show" ( "startup-config" | "css" | "version" )
        | "show saves" [ save ]              every save, or one as the lines that set it
        | "show conversations"
        | "show diff" config config
        | "copy" config config               alone; the model writes another config once confirmed
        | "write" [ "memory" ]               alone, IOS's copy running-config startup-config
        | "write" key                        alone, that key kept, the startup-config else as it was
        | "write" module name                alone, that item kept whole, in one write
        | "write erase"                      alone, IOS's erase startup-config
        | "compact"                          the history of this conversation folds now
        | "attach" | "detach"                the page follows its KiSS server, or leaves it
        | "export" [ "conversations" | config | id ] alone, the only line sent
        | "import"                           alone, the only line sent
        | "erase" ( "conversations" | config | id ) alone, once the user confirms it
key     = module word [ item ]               an item names one of a collection
config  = "running-config" | "startup-config" | save   any prefix: run, start, a save
save    = name                               whole when a copy makes it, one of that name giving way
value   = bare | "json string" | 'literal'
filter  = ( "include" | "exclude" | "begin" | "count" ) pattern
pattern = the rest of the line as written    a regular expression minding case, | included
```

One verb per gesture: `set` and `no` write a line of the configuration, `copy` a configuration
whole, `write memory` the running-config to the startup-config as IOS saves, `erase` removes a
configuration or conversations whole, `import` adds conversations, and `show` reads every one of
them.

Every line stands alone, a key named whole, so the CLI has no mode to enter or leave and no line
depends on another. An output by group writes each header as a note before its lines, so a whole
output pastes back as it is.

Every line an output writes is one of four: a command, which pastes back as it is, a change after
`-` or `+`, a note after `!`, which a paste skips, what a command did, or an error after `%`. What a
listing reads goes in notes: the saves with their dates, the conversations by id, the one the batch
was sent in marked `*`, the version, the words that may follow a line that stops short, and `count`
in the words of IOS, `! number of lines which match regexp = 12`; `show css` alone writes the rules
of the page as they are, under its notes by component.

Two rules hold every word KiSS writes. The CLI is the same with itself: its words as they are, in
lower case, keys and values verbatim. Everything else the page tells the user or the model opens
with a capital, the result of a call KiSS writes, the error of a turn, the status line, unless it
opens on a URL, written as it is; what a server answers goes as it came.

| Module         | Keys                                                                                                                                                                                       |
| -------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `chat`         | `model`, `system-prompt`                                                                                                                                                                   |
| `conversation` | `model`, `title`, `at <moment>`, of the conversation a line runs in, in no configuration                                                                                                   |
| `display`      | `thinking`, `tool-calls`, `rendering <thinking or reply>`, `preview-argument`                                                                                                              |
| `endpoints`    | `url <name>` guarded, `protocol <name>`, `key <name>` secret, `auth-header <name>`, `headers <name>`, `timeout <name>`, `max-retries <name>`, `retry-pause <name>`, `proxy <name>` guarded |
| `mcp`          | `url <name>` guarded, `key <name>` secret, `auth-header <name>`, `headers <name>`, `timeout <name>`, `proxy <name>` guarded                                                                |
| `models`       | `temperature` to `reasoning_effort <endpoint/model>`, `compaction-trigger-tokens <endpoint/model>`, `compaction-preserve-steps <endpoint/model>`                                           |
| `style`        | `bg` to `sidebar-max`, the variables of the page, `sheet <name>`                                                                                                                           |
| `tools`        | `max-rounds`, `max-output`, `max-shown`, `use <tool>` guarded when opening, `preview-argument <tool>`                                                                                      |

### Laws

Each one is held by a test in `tests/`, and each guarantee checked by mutation.

- A line takes one filter, after its first pipe outside quotes, as IOS does: the pattern is the rest
  of the line as written, so `| include ^set (tools|style)` reads whole; an output comes whole, as
  long as it is, the filter narrowing it.
- A word naming something already there, a command, module, key, filter, enum value, item of `no` or
  `show`, configuration or conversation, may be any prefix that names one only; a word that may be
  new, the item of a `set`, a save a copy creates, a value, is written whole; right after `set`,
  `no` or `show`, command and module words compete, `show d` being ambiguous between `diff` and
  `display`; an exact word always wins. A collection is named in the plural, `endpoints`, `tools`,
  `saves`, `models`, its singular, a prefix of it, naming it too; an acronym, `mcp`, or a whole,
  `display`, `style`, keeps its one name.
- Every word completes: a value with its current one, never the one of a secret, and with the items
  of the module it names, the models of every endpoint for `chat model`.
- A batch compiles all its lines, then runs them on a copy of the running configuration that
  replaces it only when every line succeeds, and answers with what changed; it always answers, `! no
  change` when it writes nothing and changes nothing, so a request never ends in silence.
- Nothing the model writes reaches the network before it passes the firewall: its batch writes a
  draft, and what lists models or tools reads the configuration as it applies, so its show after
  its set in the same batch reads what was there before. The user, whom no firewall guards, reads
  the draft: one batch gives an endpoint its url and lists its models.
- A batch never holds the configuration while it waits: an attempt runs whole inside the engine, and
  another batch runs meanwhile. Once a turn is stopped, a batch of the model neither starts, nor
  asks, nor stores anything.
- A request holds at most one system message, first, as every template takes it: the system prompt
  alone, the same from round to round.
- The line under a turn and what the turn spent measure the system alone: the time the user takes on
  a question leaves every clock of the turn that asks, a round counts its tokens once, by the count
  of the endpoint when it gives one, and the rate starts from the second token.
- A turn tries each MCP server once: a server that fails serves the tools it listed last for its
  other rounds, each call answering its error, and the next turn tries it again; a server connects
  as soon as the configuration names it.
- Each conversation answers on its own, beside the others: its turn, its Stop and its questions are
  its own, and deleting it stops its turn alone. Questions wait their turn, each answered to the
  turn that asked it.
- A message sent while a turn runs waits for it, dim under the thread, and enters once the calls of
  the round ran, or the reply ends, one at a time, the turn answering it in a new reply. While it
  waits, its pencil edits it in place and its cross takes it back. A turn that ends on what went
  wrong drops it. Stop, a steering message and a change of the queue name the turn the page saw.
  A late edit cannot start a reply. A line of the CLI waits in the field until the turn ends.
- A value resolves from what the session sets, over `client.conf`, over the factory configuration,
  over the reset value of its key; `no` takes back what the session sets, then what a layer below
  holds, as a `no` line of its own that a save keeps and the start reads back, a `no` that nothing
  below holds anymore left out; `erase running-config` drops what the session sets, its `no` lines
  too, a copy to `running-config` puts back the configuration it names.
- Every configuration shows as it runs, what the session and the site set over the factory, a line
  of `client.conf` showing as one the user set themselves, a line no key takes anymore left out as
  it is read: `show running-config`, `show startup-config`, `show saves <name>` and `export` alike,
  while a save keeps what the session sets only, so a `client.conf` changed reaches every save
  without being written in it. `show diff` compares two of them through the layers below, a reset
  value that goes shown too. `show running-config all` lists every key of every module as
  `show <module>` lists it, the modules in the order of their names.
- A line kept in the conversation never holds a secret, not even a line that does not read.
- The page places no key in a request itself: a module reads a secret `<removed>`, and the engine
  puts the key at one place, the header its `auth-header` names, `Header` or `Header: Scheme`, read
  as the request leaves, to the url the configuration names with it, the requests to the KiSS server
  the page follows as those of a turn; a stream the page left sends nothing, and no request that
  carries a key follows a redirect. What leaves the memory of the page is sealed: the request
  to the model, a conversation stored or exported, every string in it and every name of a property
  read `<removed>` where a secret of the running configuration stood. The page refreshes its
  conversations when that set changes. Once a key goes, its value in an old conversation can be
  shown and sent again. Text typed into an MCP form is sealed out of the results of that call
  alone. A string is sealed as decoded, so a key escaped or
  streamed in pieces is caught, and a conversation kept before is sealed as it leaves again. The
  screen shows what came. The headers of an item never name the header its `auth-header` writes.
- The word after a collection names a key when it names one, else an item, for `no` and `show`
  alike.
- The secrets of an item go with it to a url the model writes once the user lets it, the question
  naming them; a secret and a url born in one batch go together, in either order.
- The model opens a way out only once the user agrees, whatever command spells the change: a url
  given a value, a tool opened; closing never asks, nor a url the startup-config holds for that
  item.
- A question offers always only for a call, and says what it gives.
- The thinking and the reply render as Markdown unless set `plain`; `rendering` takes these two
  blocks only.
- No reply and no sheet makes the page load from elsewhere: images, fonts, media and styles come
  from the page itself, checked in Chromium.
- The images of a call go to the model with its result, every round, when the list of its endpoint
  says it sees them or says nothing, never when it says it does not.
- A tool set to `ask` asks the user before each call: once, always, which sets it to `always`, or
  refuse. The tools of KiSS are on `always`. A call reaches its tool only while the tool is not on
  `never`, as it stands when the call goes: a tool a call sets to `never` is reached by no later call
  of the round.
- A secret a `set` line leaves out is asked of the user, and never enters the conversation; the line
  that asks stays as written, a value written is kept as `<removed>`, which no `set` takes.
- The model writes no value of a secret: its line is refused and names the one that asks.
- No style sheet applies while a question stands, whatever it sets meanwhile: no sheet rewrites
  the card the user answers. The variables of the page stay, the page and the card keeping their
  look. The lines a server takes back from an attached page answer no to what they asked it.
- `conversation` holds what the conversation the batch was sent in keeps of its own, its model and its
  title, written, taken back, shown and told as the keys of any module, with the batch, as on a
  server; it is no configuration: no save keeps it, no `copy` moves it, `show running-config` leaves
  it out. The lines a server has an attached page run reach no conversation, which the server holds:
  its own `config` tool takes them.
- `chat model` is the default, `conversation model` stands over it in one conversation until `no
  conversation model`. A conversation that opens starts on the model of the one the user last wrote
  in, a message or a line, on the default when that one keeps none. A default that moves under a
  model the conversation keeps says so. An endpoint gone leaves the conversation on an error that
  names it, never on another model.
- A conversation takes its title from its first message; one the CLI opened has none until then, and
  reads `CLI` where a title would: its title is a name, never a line typed.
- `erase` removes nothing before the user confirms it, whoever asks; a word naming a configuration
  names no conversation; every conversation it names goes in one write, `erase conversations`
  keeping the pinned ones, which go only when named. The model writes a configuration but the
  running-config once the user confirms it too.
- `client.conf`, then the startup-config, enter as IOS boots: a line the parser refuses stays out,
  then the rest goes block by block, an item with all its keys, a block a rule refuses staying out
  and tried again once others entered; the console tells each one, `startup-config: endpoints u:
  endpoints: endpoints url u is not set`, and the page starts on the rest, so the
  running configuration always holds the rules. The factory configuration holds them too, or the
  page does not start.
- The page starts with the startup-config over `client.conf`: a copy to `startup-config` writes it
  and `erase startup-config` empties it, a save never touches it; the archive changes only once the
  browser stores it.
- Every line `show running-config` writes pastes back after `no`, whatever value follows its key,
  and removes only itself, unless a rule of its module says why it stays: a model still names the
  endpoint it would remove.
- A line names only an item its module may hold: one the configuration holds, or one its source
  serves, a model its endpoint lists, a tool KiSS or an MCP server serves, the source read from the
  draft for the user and from the configuration as it applies for the model; a source that fails
  refuses the line with its error. `chat model` names an endpoint of the configuration, the model
  left to the endpoint. A model names an endpoint, and holds no parameter its protocol never sends.
- A save or the startup-config drops what no key takes anymore, a key or a value its key no longer
  takes, at boot, in a copy and wherever it shows, without a word but at boot; a line naming one
  fails. An item its source no longer serves stays, listed under `! unavailable` until a `no` drops
  it.
- A model list answers within its timeout, its body included, so no endpoint holds a batch; every
  endpoint lists at once, one that fails beside the others.
- A copy from `running-config` warns when no model answers the chat: `chat model` empty with more
  than one endpoint, or naming a model its endpoint does not serve; an endpoint that fails warns
  once, by its name.
- The keys of `style` are the variables of the page of a value of their own, the model free on
  them; a variable derived from others is no key. The sheets of `style` apply by name over every
  style and every variable of the page, whatever their selectors.
- The page reads every size of text floored, so no size hides what the thread shows.
- A listing from many sources goes by group, `! <group>` over its lines, `! <group> <error>` alone
  when the source fails: `show models` by endpoint, `show tools` by who serves it, `show css` by
  component; a listing from one source, `show display`, reads at the margin. A setting no source
  serves now goes last, under `! unavailable`, whatever keeps it away, a source down or a name gone,
  and stays until a `no` drops it.
- Every round of a turn reads the configuration as it stands: what a call changes holds from the
  next round on.
- A turn keeps, on the page and in the browser, what settled: what streamed, the calls that ended
  before a stop, and the one a stop or a page closed cut while it ran, with its arguments, the output
  it gave and a line that says it stopped, since the tool may have acted; a call never sent leaves
  nothing.
- A message copied gives its source: the text typed, the answer without its thinking or calls, the
  output of a command.
- An edit opens a branch beside the message it edits, the branch edited kept; the thread and the
  history the model reads are the path up from the leaf; a version comes back as it was last written
  in.
- An answer again enters beside the answers of its message, from the very prefix, every branch kept.
- A message enters with the moment it entered, and reads how long ago that was in the language of
  the browser, past a day in days of the calendar, so yesterday is the day the sidebar names so.
- A command closed leaves the tree, what followed it following the entry before it, the versions and
  the history the model reads as they were; a conversation it leaves empty goes with it.
- A conversation file reads back to every conversation as it settled, ids and branches kept, or
  imports nothing and says where it goes wrong; an import adds only the conversations whose id is
  new, and neither `export` nor `import` changes a conversation.
- Every MCP server serves its tools under their own names, after those of KiSS; a tool set to `never` is
  never seen by the model; a server that does not answer serves nothing, and a name already served
  stays with the first: the model is told, a copy warns of it, nothing ever stops.

### Messages

Every message reads alike for a person and for a model: one line, in lower case, with no final
period. What was typed stands in double quotes, what KiSS names stands bare. An error starts with
`%`, a note with `!`; in a batch an error names its line, and the batch ends on
`% nothing applied`. Each kind of message has one form:

```
% unknown command "sow", did you mean show
% ambiguous word "d": diff display
% nothing goes after copy running-config a: b
% "2" is above 1
% nobody is here to pick a file
% the user refused the change
! no line matches
```

A fix follows an arrow: `no endpoint yet -> /set endpoints url <name> <url>`; a fix the engine
writes comes as the server writes it, a line of the CLI without the slash of the composer.

## Consent

The question shows in the conversation, in a card marked by the accent: the change the model asks
for, with Once and Refuse, or the call with its real arguments, with Once, Always and Refuse, and
what Always does, a sentence under the answers, `Always lets the model call echo without asking
again.` A secret takes a masked field with OK and Cancel, an export Save or Cancel, an import Choose
file or Cancel, an erase or a copy OK or Cancel; Enter and Escape answer too, never alone. A
question shows in the conversation that asks it, one at a time in the order they come there, and the
dot of that conversation in the sidebar blinks while it waits. A batch that asks stops while the
user thinks, nothing applied, so the other conversations and the commands of the user run meanwhile;
it then runs again from its first line with the answer, on the configuration as it stands then. A
batch that needs the network, the models an endpoint lists, the tools or the routes of a server,
stops the same way while the network answers, so no batch holds the configuration meanwhile; the
network is asked of the configuration the batch names, the draft of the user or the one that runs
for the model, and each batch asks it again. An erase removes the conversations its question named
and none that came since. The Stop of a conversation answers no to its own questions. While a
question stands the named sheets hold off, since a sheet may hide the lines of a card or write
words into it; the variables of the page stay, so the page does not flash from its theme to the
factory and back each time a card opens or closes, and the card reads in the theme of the page, its
answers wrapping when they do not fit in one row.
Monospace is for what a machine wrote: the calls of tools and their outputs, the commands of the CLI
and their outputs, the lines and the arguments a card shows, code, and a block rendered plain, so a
`-` and a `+` line up; the heads of the cards and of the commands, the answers and the error of a
turn read in the font of the page.

```
! each call asks, until always
set tools use sandbox/bash_tool ask
! no value: a masked field asks for it
set mcp key sandbox
```

## A turn

The page runs the agent of the server: a turn, the protocols its endpoint speaks, the MCP servers
it calls, the compaction of its history, the conversations it writes in and the actions of the user
on them are the files of `core/`, compiled into the WebAssembly the page loads, as `BACKEND.md`
describes them. A detached page is its own KiSS server: `lib/sync.ts` follows the conversations by
the very events a server sends and changes them by the very actions, answered by that core, and
`lib/local.ts` does for each turn the one thing it awaits: it sends the request the core wrote,
resolved against the page, following no redirect, and hands back the answer as it comes; it waits a
pause; it stores the conversations in the browser; it runs the lines of `config`, the one tool of
the page. The core reaches no network, clock or store itself: the page gives it the moment and the
chance with each call.

A turn picks the endpoint and the model its conversation keeps, else those `chat model` names,
`endpoint/model`; left empty, it takes the one model of the one endpoint, any other choice being the
user's, since a router loads whatever model it is asked for. The tools the model sees are those of KiSS, then those of every MCP server,
those set to `never` left out; a server that fails serves the tools it listed last, and a name served
twice stays with the first, both told to the user on save and in `show tools`, never to the model,
so the tools and the system prompt stay the same from round to round. Each round streams its
thinking, its text and its calls, the arguments of a call read as the stream writes them, their JSON
closed where it stops; a round that calls nothing ends the turn, at most `tools max-rounds` of them,
which the model may raise like any free key, a cost shown in its change. A line of the stream that
does not read stops the turn naming the endpoint and the line. Every round reads the configuration
as it stands, so a tool a call opens is offered from the next round on, as is a model, a system
prompt or a parameter a call changes. A tool set to `ask` asks before its call, and a turn stopped
keeps what settled. A message sent while a turn runs steers it between two rounds, as The agent of
`BACKEND.md` tells.

Every endpoint speaks the protocol `endpoints protocol` names: the protocol builds the request from
the history, carries the key and reads the stream, and the rest of KiSS sees the same deltas
whatever it is. A round keeps what its protocol needs back and nothing else rebuilds, a signed
thinking block, an encrypted reasoning item, and sends it back to that protocol only. The images a
call answers with go to the model with its result, every round, in the form its protocol takes,
when the list of the endpoint says the model sees them or says nothing; a model that does not
reads the line its result keeps of each, `Image image/png, 4096 bytes`.

- `chat`, by default: the chat completions of OpenAI, the open standard of llama.cpp, vLLM and
  Hugging Face, the key as a bearer token unless `auth-header` says. A tool message holds text only,
  so the images of a round follow its results in one user message; `architecture.input_modalities`
  in the list, as llama-server and Hugging Face give it, says whether the model sees them.
- `messages`: the Messages API of Anthropic, the key in `x-api-key` unless `auth-header` says, with
  the headers a page needs, the betas the headers of the endpoint name joining its own, the thinking
  summarized and sent back as it came, the prompt cached up to its last block, every tool streaming
  its arguments, the images of a call in its result, unless `capabilities.image_input` says
  otherwise. A signed block is bound to the system, the tools and the messages before it: one the
  configuration changed since, a tool opened or a prompt edited, is dropped by the API and thought
  again, never refused. The list of the endpoint gives the most tokens the model writes and whether
  it thinks, `models max_tokens` over it; `min_p`, the penalties and `seed` never go.
- `responses`: the Responses API of OpenAI, stateless, the whole history sent every round and
  nothing stored on the server, the key as a bearer token unless `auth-header` says, the system
  prompt as its instructions, the reasoning streamed as its summary and sent back encrypted as it
  came, every tool as it is written, the images of a call in its output. `max_tokens` goes as
  `max_output_tokens`; `top_k`, `min_p`, the penalties and `seed` never go.

An endpoint is reached directly at its url, or through the route of its name on a KiSS server, as an
MCP server is: `set endpoints proxy hf monstre` reaches `hf` at `proxy/hf` beside the url of
`monstre`, an item of `mcp`, with the key, auth-header and headers of `monstre` beside the fixed
headers of the protocol; the route holds the url and the key it sends, so a key of a cloud API never
reaches the browser, and the url and key of `hf` here wait unused until `no endpoints proxy hf`
sends it direct again, one line either way. The batch that sets a proxy asks the server for its
routes, which it publishes as MCP resources: one without a route of that name, or without a key when
the item holds one, stops the batch with the fix, `set proxies key hf on mcp monstre`, so the model
never cuts itself off its own endpoint. The proxy names a KiSS server of the page that has a url and
no proxy itself, the refusal of any other listing those, and the model sets it only once the user
agrees, as a url.

```
set endpoints url claude https://api.anthropic.com/v1
set endpoints protocol claude messages
set chat model claude/claude-opus-5-5
set endpoints url openai https://api.openai.com/v1
set endpoints protocol openai responses
```

The Claude API speaks `chat` too, once the headers of its endpoint name the page,
`anthropic-dangerous-direct-browser-access: true`, and give `anthropic-version: 2023-06-01`, which
its list needs. Every MCP server sends its key as a bearer token unless `auth-header` says: `set mcp
auth-header exa x-api-key`, `set endpoints auth-header azure api-key`, `set endpoints auth-header h
'Authorization: Token'`. Every endpoint and every MCP server sends the headers it is given besides,
`Name: value` pairs split by `;`, to it alone.

Every model holds its own request parameters, sent under their OpenAI names and only when set.

```
! every model, by endpoint, with its settings
show models
set chat model prod/qwen3:8b
set models temperature prod/qwen3:8b 0.6
set models reasoning_effort prod/qwen3:8b high
! every setting of that model, gone
no models prod/qwen3:8b
! the seconds to start answering, and between two pieces of an answer, 120 by default
set endpoints timeout prod 300
```

The parameters are `temperature`, `top_p`, `top_k`, `min_p`, `max_tokens`, `presence_penalty`,
`frequency_penalty`, `seed` and `reasoning_effort`, the last one as the template of the model
reads it. A reply streams until it ends or the turn is stopped. Several conversations answer at
once, each turn in its own; a server running one model at a time loads them in turn.

A model compacts its history once a request held as many tokens as `compaction-trigger-tokens`,
its prompt and what it generated as the endpoint counted them, the keys of KiSS itself, never sent.
Before the next request, the steps the model reads but the last `compaction-preserve-steps` fold
into a summary, a step being a message of the user or one round of an assistant turn. The summary
asks the endpoint the very prefix it cached, the same system prompt and tools, so only the ask is
new to it; it streams as a round of the turn, folded under Summary, and the next request reads it
then the preserved steps in place of what it folds. The history keeps every step, on the screen and
in every file, so what the model reads follows from the history alone: an export, a reload or a
change of trigger, preserve or model leaves it as it is; an edit or a retry before the summary
opens a branch without it. A summary that writes nothing, or that the output limit of the model
cuts, fails the turn, and none folds while no step lies past the preserved ones.

`compact` folds the history at once, whatever the trigger. Typed by the user, its line enters the
thread and a turn of its own writes the summary after it, failing with Nothing to compact while no
step lies past the preserved ones; its entry holds `compaction`, so a retry writes the summary
again after the entry it follows, the line dismissed or not. Run by the model through
its config tool, the history folds before its next request, the turn going on from the summary. It
runs only in a conversation.

```
! fold at 100k tokens, the last 4 steps kept as written
set models compaction-trigger-tokens prod/qwen3:8b 100000
set models compaction-preserve-steps prod/qwen3:8b 4
```

A detached page writes the same core events as the server to the browser console with the
source `local` and a request number for each action. Enable verbose console output to see
phase transitions. The core logs what is its own alone: what fails in the page outside it goes to
the console as the page tells it. The page sends no console log to the server. An attached turn runs on the
server and its phases appear in the [server log](BACKEND.md). The round summary separates
the HTTP headers, first body block, model start and first useful output. A keepalive can
arrive while the page still says `Waiting`.

One line under the turn says what the system does now, redrawn at every frame of the screen:

- `Preparing - 12 ms` while a round reads its model and gathers its tools, `Preparing mcp sandbox -
  812 ms` while it waits for a server
- `Connecting to local - 95 ms` from the request until the response headers arrive
- `Waiting for local - 842 ms` from HTTP 200 until the model signals its start or sends its first
  reasoning, text or tool call
- `Generating - 38 ms` from `message_start` (Messages) or `response.created` (Responses) until that
  first output. Chat Completions goes straight from waiting to the output
- `Retrying hf - Error 429 - Attempt 2/1800 - 3,200 ms` while a busy endpoint is asked again
- `Thinking - 1,040 ms - 52 tokens - 50.0 t/s` while the model reasons
- `Writing - 3,518 ms - 177 tokens - 51.3 t/s` while it answers
- `Calling config - 312 ms` while a call streams
- `Running config - 47 ms` while the tool runs
- `Compacting local - 2,104 ms - 310 tokens - 48.2 t/s` while the summary streams
- `Round 2 - Running config - 47 ms` from the second round on
- `Connection lost - https://kiss.example/mcp does not answer` while an attached page has no stream
  from its server, whose turn may go on

It hides while a question of the turn stands, as the time the user takes is none of the system. A
request asks the endpoint to count its tokens, `stream_options` of OpenAI, one per chunk counting
until it does; an endpoint that tells when its model begins, `messages` or `responses`, streams
chunks that are no tokens, so its line shows its clock alone, `Writing - 3,518 ms`, until it
counts them. Once the turn ends, what it spent stays with its answer, beside its time:
`1,204 tokens - 51.3 t/s - 23,512 ms`, the rate over the generation alone, the last figure the whole
time of the system. The generation of a round runs from when its endpoint tells that the model
begins, as `messages` and `responses` do, so the tokens a model thinks unseen are timed too; an
endpoint that tells nothing is timed from its first chunk, counted as long as each of the others,
since it holds tokens written before it came, and a round of one chunk is timed by nothing.

## MCP servers

KiSS calls the tools of any MCP server over Streamable HTTP, by the client of the server, which the
page runs too. A server speaking the 2026 protocol is talked to in it, an older one through the
`initialize` handshake. One session per server stands while its url, key and headers stay, with the
tool list it serves, listed once a session as the server does, so the tools stay the same from turn
to turn; a request that fails closes the session, and the next use opens one again, listing anew. A
server is asked its tools as soon as the configuration names it, at load or on a change, so the
first round that needs them finds them listed; a round asks the servers not listed yet one after
the other, each given the seconds of its `mcp timeout`. A server that fails serves the tools it
listed last for the rest of the turn, each call answering its error, and the next turn tries it
again: a server that never answers costs one wait a turn, the tools of a turn the same from round
to round.

A call shows the output of its tool as it comes when its server gives it: KiSS declares
`partialResults` and names a `partialResultToken` in the `_meta` of each call, and a server of the
2026-07-28 era that streams partial results
([SEP-2998](https://github.com/modelcontextprotocol/modelcontextprotocol/pull/2998)), a KiSS server
or mcp.js, sends each piece as it comes; the call shows their whole lines up to `tools max-shown`
bytes, its result takes their place, and only the result reaches the model, within
`tools max-output` bytes, its head and its tail. A call stopped once sent keeps what it showed
within them, then the line that says it stopped.

A server is reached directly at its url, or through the route of its name on a KiSS server: `set
mcp proxy exa backend` reaches `exa` at `proxy/exa` beside the url of `backend`, with the key and
headers of `backend`, the url and key of `exa` waiting unused, as for an endpoint; `no mcp proxy
exa` goes direct again. One item, one set of tools, either way. The proxy
names another server of the page that has no proxy itself, and the model sets it only once the user
agrees, as a url. The backend the page comes from is `backend` in the `client.conf` the project
ships, `set mcp url backend mcp`, wherever it runs.

A server may ask the user, the form mode of MCP elicitation, under its message: each text field of
its form asks in the masked field of the page, `Value of server key of backend`, and its yes or no
fields ask the user to confirm them together, by one answer; the call goes again with the answers,
which never reach the model. Leaving a field empty, or saying no, cancels the form; a form with no
field, or with a field of another kind, is refused. A KiSS server asks this way for `set server key`
written alone by the model, and to let a route take a url the model gives it.

```
set mcp url sandbox https://example.com/mcp
! a masked field asks for the token
set mcp key sandbox
! every tool, by who serves it
show tools
! the settings of the tools named bash
show tools | include bash
! the model never sees it
set tools use sandbox/str_replace never
! the argument every folded call shows, the default
set display preview-argument description
! the one of a tool over it; a call without it shows its first argument
set tools preview-argument sandbox/bash_tool command
! every setting of that tool, gone
no tools bash_tool
! the tool rounds a turn takes at most, 1000 by default
set tools max-rounds 2000
! the seconds a call may take, 310 by default
set mcp timeout sandbox 600
```

The key goes as `Authorization: Bearer <token>`. A browser cannot set that header on a WebSocket,
so WebSocket and stdio servers stay out of reach. A server must allow the origin of the page
(CORS). A call runs until it answers, within the timeout of its server, or until the turn is
stopped; connecting and listing the tools take five seconds at most.

`show version` names the system, the page, then every KiSS server the page reaches, by the line
each gives of itself in its `serverInfo`, as a router lists its components; another MCP server
gives none:

```
! KiSS Operating System
! page 8f7bdeb (2026-10-11)
! server forge c6a4f05 (2026-10-11) on linux
! server studio c6a4f05 (2026-10-11) on windows
! server nomad c6a4f05 (2026-10-11) on macos
```

A call waits 310 seconds by default, ten more than the 290 a shell of the KiSS server runs at most,
as BACKEND.md sets it: the server ends its own run first and the model reads why. The two figures
miss 300 by ten on purpose, so whoever wonders why they do not fall on it finds the gap is meant.

## Conversations

The page is attached to a KiSS server or detached from it, two worlds that never mix. Attached, to
the server the item `backend` of `mcp` names, the page shows the conversations of that server alone,
follows them by one stream of events, a WebSocket, the Conversations API of BACKEND.md, and never
writes one. A message goes to the server, which runs the turn, holds the conversation and writes it,
the browser closed or not, and a conversation whose file the server does not write reads so under
its thread, with why, until the server writes it; retry, edit, versions, pin, delete and Stop go to
the server, and every page following it sees them. Every CLI line runs on the server, its completion
coming from it as it is typed, except `attach` and `detach`, which the page runs itself. Detached,
the default, the page is that server to itself: its core holds the conversations of the browser,
answers them and runs every line, and the page follows them by the same events. `attach` and
`detach` swap the two, and the browser keeps which one they left, apart from the configuration:
`write` writes the configuration of where it runs. Until either runs, a page with a `backend`
attaches to it, as the page a KiSS server serves, which names that server `backend`. Every
conversation leaves the page as it attaches or detaches, those of the browser coming back once it
detaches. A page with a `backend` says which it is beside its name, over the conversations:
`Attached`, in the color of what went well, in the one of what failed while the stream of the server
does not come, the reason under the pointer, or `Detached`; a click on the word runs `attach` or
`detach`. The key of a server the page reaches is asked on the page, in no conversation, as the page
starts, the card telling why and where the key goes, `The server backend takes no request without
its key`, `It is sent to https://example.com/mcp`, then `The server backend refused that key` while
it is wrong; the browser keeps a server that serves its tools with the key typed, the item written
whole to the startup-config as `write mcp backend` writes it, its url and its key in one write,
whatever else runs unsaved, so a key is typed once; a server that fails otherwise took no key, and
none is kept for it. A question the user left comes back by a click on the word while the server refuses for
its key, where it would attach or detach. An attached page is a machine of KiSS beside its server:
the agent of the server calls the config tool of the pages, `client_config`, one for every page
attached, each page running the lines of such a call itself, with the rights of a model, the
questions they ask shown on that page, the first page to answer settling the call and the others
stopping their run. A call the server asks about shows on every page following the conversation as
the consent card, and a form a tool of the server asks the user to fill as the cards of its fields,
a secret in the masked field, a yes as a confirmation; the first page to answer sends it to the
server, which withdraws the question from every page. The line under an answer the server writes is
its pulse, read on the clock of the page. The stream is a WebSocket, which takes none of the six
connections a browser opens to a site for the requests of its tabs; one silent for 45 seconds opens
again, and a server that speaks another protocol of the events is followed no more, the console
telling why.

A conversation is a tree, kept flat: every entry holds its id, the entry it follows and the moment
it entered, and the conversation holds its leaf, the entry the thread ends on. The thread is the
path up from the leaf, and so is the history the model reads, so the server reuses its cache along
it.

Under every message, shown while it is hovered, always under the last message of the thread and
where nothing hovers, how long ago it entered, its first letter capital, its moment in full under
the pointer, in the language of the browser, and its copy button on the outer edge, the versions and
the time on the inner side: under a message of the user, retry, edit and copy, `Scheduled` before
the time of one that came due, its moment under the pointer; under an answer, copy and retry; under
a command, copy and the time, no versions. A command reads like a block of code, a head naming the
CLI, `CLI`, with its close button in the corner. Retry, from a message of the user or from an answer
to it, enters a new answer beside those it had, from the very prefix they were given. The model
never reads a command, so closing one clears the thread and leaves its history whole. What stops a
turn shows under it in a card marked by the danger color, like a question to the user. An edit
enters the new text as a version beside the message it edits, and the model answers it from the very
prefix the edited one had; the branch edited stays whole. Arrows under a message with versions go
from one to the next, each coming back as it was last written in. The configuration belongs to no
branch: a command of one branch stays applied when another shows.

Files go through the CLI, so the model handles them as well as the user. `show conversations` lists
them by id, the one the batch was sent in marked. `export` offers a file of this conversation, of
another by a prefix of its id, of the conversations, or of a configuration, in a card the user saves
from: a browser saves a file on a click only, so the model never puts one on the disk by itself. A
configuration, the running-config, the startup-config or a save, is its `set` lines with the values
of its secrets, the browser holding them in clear anyway, so a copy to another browser needs no key
typed again; they go to the disk of the user alone, the output naming the file only. A word naming a
configuration names no conversation. A file is named after what it holds, then the minute for a
configuration and the conversations, `running-config 2026-10-10 14-32.conf`, `conversations
2026-10-10 14-32.json`, and the title for one conversation, `conversation Two words.json`. `import`
asks for a file in a card the user picks from and reads it by what it holds: a JSON file adds its
conversations whose id is new, the others skipped and told; any other file runs its lines as more
lines of the batch, whole or not at all, with the rights of whoever asked, the firewall included,
the way lines pasted after a `/` run, its output opening with `! ran 5 lines of the file`; a file
that holds nothing fails. Neither changes a conversation, the one shown included: an export reads
the conversations as they settled, without the call that exports them, and an import only adds. To
keep an export out of the context, edit the message that asked for it.

```
show conversations
! this conversation
export
! another, by a prefix of its id
export 3f2a
! a configuration, secrets included
export running-config
! every conversation
export conversations
import
! once the user confirms it
erase 3f2a
! every one but the pinned ones
erase conversations
! a save
erase work
```

One file format holds one conversation or many, marked `kiss`, every branch, every id and every pin
in it, read whole or refused with where it goes wrong: every conversation once, every entry id once,
every parent before its child, a leaf that ends a branch. The sidebar lists New chat first, lit
while no conversation is open and staying at the top while the list scrolls, then the conversations,
the last answered first: the pinned ones under Pinned, the others under the day of their last
answer, today, yesterday, then their date, in the language of the browser. Beside each, a pin pins
it or puts it back under its day, and a cross deletes it once the user confirms, Enter or OK, Escape
or a click elsewhere cancelling; while the model answers in it or a question waits in it, a dot of
the accent stands at its right, blinking at 5 Hz for the question, still under
`prefers-reduced-motion`, giving way to the pin and the cross on hover. Every item runs from the
left edge of the page to the scrollbar, and a title too long fades out rather than losing letters to
an ellipsis. A conversation dates from its last answer: a command, a version shown, a pin or a title
dates nothing.

The browser keeps the conversations in IndexedDB, each as the file of a server holds one, as they
settled, a conversation it does not store reading so under its thread, and in `localStorage` the
startup-config and the saves, the width of the sidebar and whether the page is attached.
Each tab keeps its own drafts in `sessionStorage` across reloads, for the life of that tab.
Every store is named after the directory the page is served from, `kiss:/chat/:configs`, the library
`kiss:/chat/:library`, since one origin holds every page of a site: two pages of KiSS on one site
keep their configurations, their keys and their conversations apart. The page reads no store named
otherwise, so what an earlier page kept under another name stays in the browser, unread. The tabs of
a browser share that library: a tab tells the others which conversations it stored, and each takes
them as the browser holds them, so every tab shows what the last one did. A record counts how many
times it was stored, and a tab stores a conversation only on the count it last read, within one
transaction: a tab that missed what another stored neither brings back a conversation erased nor
drops what was added. It takes the conversation as the other left it and keeps what it holds that
the other could not know: the messages and replies that entered in it since the record both tabs
knew, each while the entry it follows still stands, and every reply a turn wrote in this tab, as it
grew here. A turn goes on through it, a pin or a title elsewhere taking nothing from it. Its next
message follows the reply it wrote even when another tab selected a different branch. Only a turn
whose reply is gone from what was stored, or whose conversation was erased, stops. The tab then
stores the conversation again, only when it holds more than the other stored. Two tabs that each
run a turn in one conversation settle on one record holding both, whenever their answers come.
A tab stores its changes before the turn runs its next call. A conversation another tab overtook
stays unwritten until it is stored, and no call runs in an unwritten conversation. One whose changes here were not kept, a pin under a pin, or that another tab stored
three times over, says so under its thread until this tab stores it again. A draft is what the field
of a conversation holds, kept as it is typed. A failed line sent outside a turn comes back while
its conversation still exists and the draft is empty. A steering message never writes the draft,
even if the page misses the answer to its send.

## Rendering

The thinking and the reply render as Markdown, each plain on demand, `set display rendering reply
plain`: a plain block reads as written, in monospace. The thinking keeps its small size and the font
of the page, its headings at its size. Markdown renders with remark and rehype: GitHub flavored
Markdown, LaTeX through KaTeX, code highlighted in every language lowlight knows, under a head
naming it with a copy button. Raw HTML shows as the text it is, a link to anything but a web page or
a mail address keeps its text only, and a wide table scrolls in its own box. While a reply streams,
every block but the last renders once and is kept, and the page renders at most once per frame.

## Style

The page style is plain CSS, its variables on `:root` in `variables.css`, one theme and no other:
three colors, `bg`, `fg` and `accent`, every other color derived from them, shades of the
background, shares of the text, the accent drawn toward the text, and hues at one lightness that
follows the text, with the most chroma the screen shows at any lightness without bending the hue, so
the three set a whole theme, dark or light alike; `radius`, `font`, `mono`, `size-primary` for the
chat and `size-secondary` for everything around it, the only two sizes of text but `size-title`, the
title of the page, each read floored, every icon at the primary size, `width`, `bubble-width`,
`sidebar-width` within `sidebar-min` and `sidebar-max`; every scrollbar thin, its thumb a line. The
module `style` sets it: a variable of a value of its own is a key, typed by its default, a color, a
length or a font, and `show style` lists them with their defaults, as set lines; a derived one
follows the variables it reads, and only a sheet sets it alone. `show css` lists the CSS of the page
by component, the rules of a component under its name, each with its scoping class,
`svelte-composer` for `Composer.svelte`, so a selector read there aims at that component alone, and
the rules of none under `page`; named sheets restyle anything over it. The sidebar follows its edge
for the whole drag, within those bounds, it closes once the pointer goes below half the least width,
and opens again once it reaches that width, from the left of the page too; the browser keeps both,
the width and whether it is closed.

```
! the variables and their defaults
show style
set style accent 'oklch(0.6 0.2 250)'
set style bg #faf9f5
! with bg, a light theme
set style fg #141413
set style width 64rem
! back to the background of the page
no style bg
! the rules of the composer
show css | include composer
! the composer alone
set style sheet input 'form.svelte-composer { max-width: 64rem }'
```

## Site defaults

An optional `client.conf` next to `index.html` gives a site its defaults, for instance the LLM a
fresh page talks to. It holds `set` and `no` lines, read at every page load, over the factory
configuration and below every save of the user, and shows as what the user set. The KiSS server
serves the one of the directory it runs in, else `server/client.conf` it embeds: its backend at the
relative URL `mcp`. Anyone who can load the page can read it, so a key set there is public.

```
set endpoints url prod https://example.com/v1
```

## Build

The WASI SDK, once, into `/opt/wasi-sdk`:

```
curl -LO https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-35/wasi-sdk-35.0-x86_64-linux.deb
sudo apt install ./wasi-sdk-35.0-x86_64-linux.deb
```

Then the page:

```
./buildwebui.sh
```

It compiles `core/` into `webui/shared/shared.wasm` with the WASI SDK, in `/opt/wasi-sdk` unless
`WASI_SDK_PATH` names it, installs, formats, type checks, runs the laws, then builds
`webui/dist/index.html` and its gzip `public/index.html.gz`, which the server embeds.
