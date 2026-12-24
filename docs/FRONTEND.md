# KiSS page

The reference of `webui/`: the page, which hosts the core in a browser, compiled to WebAssembly.
[CORE.md](CORE.md) holds what every host shares: the CLI, the configuration, the firewall, the
conversations, the turn of the agent.

## Commands

What the page adds to the tree of CORE.md, the keys at their factory value.

```
commands
  show css                          the rules of the page, by component
  export [<id>|conversations|<config>]
                                    this conversation, or what the word names, as a file
  import                            the conversations or the lines of a file
  attach                            the user only: the page follows its KiSS server
  detach                            the user only: the page leaves it

modules
  display
    thinking closed|open|inference  inference
    tool-calls closed|open|inference
                                    inference
    rendering thinking|reply markdown|plain
                                    markdown
    preview-argument <argument>     description, the argument every folded call shows
  endpoints
    proxy <name> <server>           guarded, the KiSS server whose route holds it
  mcp
    proxy <name> <server>           guarded, the KiSS server whose route holds it
  style
    <variable> <value>              show style lists them; bg, fg, accent set a theme
    sheet <name> <css>
  tools
    preview-argument <tool> <argument>
                                    display preview-argument, the argument of this tool over it

tools
  config                            always, the one tool of the page
```

## The page

The whole app is one file, `webui/dist/index.html`, built by Vite with every script, style and font
inlined, and the WebAssembly of the core. It talks to the endpoints and to MCP servers straight from
the browser; the KiSS server of [BACKEND.md](BACKEND.md) is one MCP server among others.

```
webui/client.conf       the factory configuration the page bundles
webui/src/main.ts       the start: site configuration, startup-config, conversations, page
webui/src/prompts.json  what a model reads of the page: its tools, its notes
webui/src/engine/       host.ts, the page as it hosts the engine of the core; the registry of
                        what the page declares, its words, and the keychain with its seal
webui/src/commands/     one file per command the page runs itself, registered by existing
webui/src/modules/      one file per module: its keys, its checks, how it applies to the page
webui/src/lib/          the page side: sync, the conversations followed as a KiSS server tells
                        them; local, the page as the server of its own; servers, form, state,
                        conversation, db, and shared.ts, the calls of the C++ the page shares
                        with the server
webui/shared/           shared.cpp, the core as the page calls it, compiled into shared.wasm, which
                        the page inlines; host.cpp, what the engine reaches of a server through
                        files, given by the page instead
webui/src/rendering/    how the page shows what it holds: App.svelte, components/, thread,
                        message, round, ask, dialog, composer, sidebar, fit.ts, a field as tall
                        as its lines, markdown/, the remark and rehype stack and its incremental
                        renderer, variables.css, the variables of the page, read as the keys of
                        style, and modules/ and commands/ of the configuration that drive it:
                        display, style, show css
webui/tests/            the laws, under vitest and happy-dom
```

A file in `commands/` or `modules/` registers itself by existing, as one in `rendering/commands/` or
`rendering/modules/` does, in the same configuration. A command of the page or a module is where the
CLI meets the page: it imports what it drives in `lib/`, the link to a server, a file, and reaches
the batch it runs in through its `Context`. A plugin declared wrong or twice stops the page at load,
never later.

## The host of the core

As the page loads, `engine/host.ts` declares to the engine what the page alone has, as data: its
modules, the keys it adds to those of the core, and the commands it runs itself. The user is the
administrator of the page, the model its MCP client.

A batch stops for the page, applying nothing, when it needs one of four things: the items a module
serves, asked of the network; what a command of the page says; the routes of a proxy, verified
before a change applies; and what the user answers. Once it holds, the page stores the
configurations it wrote, which change only once the browser took them, and applies the modules whose
keys changed.

A detached page is its own KiSS server: `lib/sync.ts` follows the conversations by the very events a
server sends and changes them by the very actions, answered by the core, and `lib/local.ts` does for
each turn the one thing it awaits: it sends the request the core wrote, resolved against the page,
following no redirect, and hands back the answer as it comes; it waits a pause; it stores the
conversations in the browser; it runs the lines of `config`.

Below the running configuration stand two layers: `client.conf` of the site, then the factory
configuration `webui/client.conf` the page bundles, `set tools use config always`. One kind of value
is of the page alone, `css`, a value of the CSS property it names, which the engine asks the browser
to check as the line reads. A url may be relative to the page.

A copy from `running-config` warns of what would not work: no model answering the chat, `model`
empty with more than one endpoint or naming a model its endpoint does not serve, an endpoint or an
MCP server that fails, once each by its name, a tool left out.

`show version` names the system, the page, then every KiSS server the page reaches, by the line each
gives of itself in its `serverInfo`, as a router lists its components; another MCP server gives
none:

```
! KiSS Operating System
! page 8f7bdeb (2026-10-11)
! server forge c6a4f05 (2026-10-11) on linux
! server studio c6a4f05 (2026-10-11) on windows
```

The core logs to the browser console with the source `local` and a request number for each action,
its phase transitions at the verbose level. What fails in the page outside the core goes there as
the page tells it, and nothing of it to a server; an attached turn runs on the server, and logs
there.

### What the browser reaches

The page loads its images, fonts, media and styles from itself only, a Content-Security-Policy in
`index.html` saying so, which lets it compile the WebAssembly it carries; requests go anywhere, to
the endpoints and the MCP servers the configuration names. So neither an image in a reply nor a
`url()` in a style sheet ever carries anything out of the page.

A server must allow the origin of the page (CORS). A browser sets no header on a WebSocket, so
WebSocket and stdio MCP servers stay out of reach. The Claude API speaks `chat` to a page too, once
the headers of its endpoint name it, `anthropic-dangerous-direct-browser-access: true`, and give
`anthropic-version: 2023-06-01`, which its list needs.

### Through a KiSS server

An endpoint or an MCP server is reached directly at its url, or through the route of its name on a
KiSS server: `set endpoints proxy hf backend` reaches `hf` at `proxy/hf` beside the url of
`backend`, an item of `mcp`, with the key, auth-header and headers of `backend` beside the fixed
headers of the protocol. The route holds the url and the key it sends, so a key of a cloud API never
reaches the browser, and the url and key of `hf` here wait unused until `no endpoints proxy hf`
sends it direct again. `set mcp proxy exa backend` does the same for an MCP server: one item, one
set of tools, either way.

The batch that sets a proxy asks the server for its routes, which it publishes as MCP resources: one
without a route of that name, or without a key when the item holds one, stops the batch with the
fix, `set proxies key hf on mcp backend`, so the model never cuts itself off its own endpoint. The
proxy names a KiSS server of the page that has a url and no proxy itself, the refusal of any other
listing those, and the model sets it only once the user agrees, as a url. The server the page comes
from is `backend` in the `client.conf` it serves, `set mcp url backend mcp`.

## Consent

The question shows in the conversation, in a card marked by the accent: the change the model asks
for, with Once and Refuse, or the call with its real arguments, with Once, Always and Refuse, and
what Always does, a sentence under the answers, `Always lets the model call echo without asking
again.` A secret takes a masked field with OK and Cancel, an export Save or Cancel, an import Choose
file or Cancel, an erase or a copy OK or Cancel; Enter and Escape answer too, never alone. A
question shows in the conversation that asks it, one at a time in the order they come there, and the
dot of that conversation in the sidebar blinks while it waits. The Stop of a conversation answers no
to its own questions. While a question stands the named sheets hold off, since a sheet may hide the
lines of a card or write words into it; the variables of the page stay, so the page does not flash
from its theme to the factory and back each time a card opens or closes, and the card reads in the
theme of the page, its answers wrapping when they do not fit in one row. Monospace is for what a
machine wrote: the calls of tools and their outputs, the commands of the CLI and their outputs, the
lines and the arguments a card shows, code, and a block rendered plain, so a `-` and a `+` line up;
the heads of the cards and of the commands, the answers and the error of a turn read in the font of
the page.

A form an MCP server asks the user to fill shows under its message: each text field asks in the
masked field of the page, `Value of server key of backend`, and its yes or no fields ask the user to
confirm them together, by one answer. Leaving a field empty, or saying no, cancels the form.

An MCP server that takes no request without its key has it asked as the page starts, in no
conversation, the card telling why and where the key goes, `The server backend takes no request
without its key`, `It is sent to https://example.com/mcp`, then `The server backend refused that
key` while it is wrong, until the user gives none. The browser keeps a server that serves its tools
with the key typed, its url and its key in one write, as `write mcp backend` writes them, whatever
else runs unsaved, so a key is typed once; a server that fails otherwise took no key, and none is
kept for it.

## The line under a turn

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

It hides while a question of the turn stands. It reads the pulse of the turn, that of a server on
the clock of the page, from the moment the first event gives; while an endpoint counts its tokens
itself its clock shows alone, `Writing - 3,518 ms`. The rate starts from the second token. Once the
turn ends, what it spent stays with its answer, beside its time: `1,204 tokens - 51.3 t/s - 23,512
ms`, the rate over the generation alone, the last figure the whole time of the system.

## Attached or detached

The page is attached to a KiSS server or detached from it, two worlds that never mix.

- Attached, to the server the item `backend` of `mcp` names, the page shows the conversations of
  that server alone, follows them and never writes one. Every message, every action and every CLI
  line go to the server, its completion coming from it as the line is typed, except `attach` and
  `detach`, which the page runs itself. The server goes on, the browser closed or not, and every
  page following it sees the same.
- Detached, the page is that server to itself, its conversations those of the browser.

`attach` and `detach` swap the two, every conversation of one leaving the page as those of the other
come, and the browser keeps which one they left, apart from the configuration: `write` writes the
configuration of where it runs. Until either runs, a page with a `backend` attaches to it, as the
page a KiSS server serves, which names that server `backend`. Such a page says which it is beside
its name: `Attached`, in the color of what went well, in the one of what failed while the stream of
the server does not come, the reason under the pointer, or `Detached`; a click on the word runs
`attach` or `detach`, or brings back the question of a key the user left while the server refuses
for it.

An attached page is a machine of KiSS beside its server: it runs the lines of a call of
`client_config` itself, with the rights of a model, the questions they ask shown on it, the lines
the server takes back answering no to theirs. Those lines reach no conversation, which the server
holds: its own `config` tool takes them. A call or a form the server asks about shows as the cards
of the page, the first page to answer settling it for all.

A stream silent for 45 seconds opens again; a server that speaks another protocol of the events is
followed no more, the console telling why. A conversation its host does not store reads so under its
thread, with why, until it is stored.

## The thread

Under every message, shown while it is hovered, always under the last message of the thread and
where nothing hovers, how long ago it entered, its first letter capital, its moment in full under
the pointer, in the language of the browser, and its copy button on the outer edge, the versions and
the time on the inner side: under a message of the user, retry, edit and copy, `Scheduled` before
the time of one that came due, its moment under the pointer, `Automation` before the time of one an
automation wrote; under an answer, copy and retry; under a command, copy and the time, no versions.
A command reads like a block of code, a head naming the CLI, `CLI`, with its close button in the
corner. Closing it clears the thread and leaves the history the model reads whole. What stops a turn
shows under it in a card marked by the danger color, like a question to the user. Arrows under a
message with versions go from one to the next. Under a message of the user a cross, the last on the
right, deletes it with all that follows once they confirm: another version of it shows in its place,
else the thread ends on what stood before, and a conversation goes with its first message. How long
ago a message entered reads in days of the calendar past a day, so yesterday is the day the sidebar
names so. A message copied gives its source: the text typed, the answer without its thinking or
calls, the output of a command.

A message that waits for the turn stands dim under the thread, its pencil editing it in place and
its cross taking it back. A line of the CLI waits in the field until the turn ends. A summary folds
under Summary.

## The sidebar

The sidebar lists New chat first, lit while no conversation is open and staying at the top while the
list scrolls, then the conversations, the last answered first: the pinned ones under Pinned, the
others under the day of their last answer, today, yesterday, then their date, in the language of the
browser. Beside each, a pin pins it or puts it back under its day, and a cross deletes it once the
user confirms, Enter or OK, Escape or a click elsewhere cancelling; while the model answers in it or
a question waits in it, a dot of the accent stands at its right, blinking at 5 Hz for the question,
still under `prefers-reduced-motion`, giving way to the pin and the cross on hover. Every item runs
from the left edge of the page to the scrollbar, and a title too long fades out rather than losing
letters to an ellipsis. A conversation the CLI opened reads `CLI` until it has a title.

## Files

Files go through the CLI, so the model handles them as well as the user. `export` offers a file of
this conversation, of another by a prefix of its id, of the conversations, or of a configuration, in
a card the user saves from: a browser saves a file on a click only, so the model never puts one on
the disk by itself. A configuration, the running-config, the startup-config or a save, is its `set`
lines with the values of its secrets, the browser holding them in clear anyway, so a copy to another
browser needs no key typed again; they go to the disk of the user alone, the output naming the file
only. A file is named after what it holds, then the minute for a configuration and the
conversations, `running-config 2026-10-10 14-32.conf`, `conversations 2026-10-10 14-32.json`, and
the title for one conversation, `conversation Two words.json`. `import` asks for a file in a card
the user picks from and reads it by what it holds: a JSON file adds its conversations whose id is
new, the others skipped and told; any other file runs its lines as more lines of the batch, whole or
not at all, with the rights of whoever asked, the firewall included, the way lines pasted after a
`/` run, its output opening with `! ran 5 lines of the file`; a file that holds nothing fails.
Neither changes a conversation, the one shown included: an export reads the conversations as they
settled, without the call that exports them, and an import only adds. To keep an export out of the
context, edit the message that asked for it.

```
! this conversation
export
! another, by a prefix of its id
export 3f2a
! a configuration, secrets included
export running-config
! every conversation
export conversations
import
```

## What the browser keeps

The browser keeps the conversations in IndexedDB, each as the file of a server holds one, as they
settled, and in `localStorage` the startup-config and the saves, their lines under one key,
`configs`, the width of the sidebar and whether the page is attached. Every store is named after the
directory the page is served from, `kiss:/chat/:configs`, the library `kiss:/chat/:library`, since
one origin holds every page of a site: two pages of KiSS on one site keep their configurations,
their keys and their conversations apart. The page reads no store named otherwise, so what an
earlier page kept under another name stays in the browser, unread.

The tabs of a browser share that library: a tab tells the others which conversations it stored, and
each takes them as the browser holds them, so every tab shows what the last one did. A record counts
how many times it was stored, and a tab stores a conversation only on the count it last read, within
one transaction: a tab that missed what another stored neither brings back a conversation erased nor
drops what was added. It takes the conversation as the other left it and keeps what it holds that
the other could not know: the messages and replies that entered in it since the record both tabs
knew, each while the entry it follows still stands, and every reply a turn wrote in this tab, as it
grew here. A turn goes on through it, a pin or a title elsewhere taking nothing from it. Its next
message follows the reply it wrote even when another tab selected a different branch. Only a turn
whose reply is gone from what was stored, or whose conversation was erased, stops. The tab then
stores the conversation again, only when it holds more than the other stored. Two tabs that each run
a turn in one conversation settle on one record holding both, whenever their answers come. A tab
stores its changes before the turn runs its next call. A conversation another tab overtook stays
unwritten until it is stored, and no call runs in an unwritten conversation. One whose changes here
were not kept, a pin under a pin, or that another tab stored three times over, says so under its
thread until this tab stores it again.

A draft is what the field of a conversation holds, kept as it is typed in `sessionStorage`, across
reloads, for the life of that tab. A failed line sent outside a turn comes back while its
conversation still exists and the draft is empty. A steering message never writes the draft, even if
the page misses the answer to its send.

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

The sheets apply by name over every style and every variable of the page, whatever their selectors,
and hold off while a question stands, as Consent tells.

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

## Laws

`webui/tests/` holds, under vitest and happy-dom, the laws of the page: how it hosts the core,
answers a batch, keeps the conversations and follows a server; those of the core are in
`core/tests/`. That no reply and no sheet makes the page load from elsewhere is checked in Chromium.
The page build runs them, and a broken one builds no page.
