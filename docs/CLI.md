<!-- written by the build from help all, never by hand -->

# The CLI of KiSS

What the server answers to `help all`. [CLI-PAGE.md](CLI-PAGE.md) tells what the page adds.

```
KiSS is configured by lines, the way Cisco IOS is.

A line applies at once. write keeps what runs for the next start.
A line that ends on ? tells what may follow: set endpoints ?
A word may be cut while only one starts so: sh run
A value with blanks takes quotes: set system-prompt "Be brief"
A key or a password is never written in a line: set endpoints key hugging-face, and KiSS asks the user for it.
KiSS asks the user by itself when a line needs their yes. A no stays a no.
Any output takes a filter: | include, exclude, begin or count <pattern>
```

## Commands

```
compact: summarize the history of this conversation
copy <config> <config>: copy a configuration over another
erase <id> | conversations | <config>: erase a conversation, all but the pinned ones, or a configuration
help [word] | all: this help, or the one of a word
no <key> [name] [value] | <module> <name>: take back a key, or an item whole
prune: delete the versions edits and retries left, all but the thread shown
set <key> [name] <value>: set a key
show <key> [name] | <module> [name]: what is set
show conversations: the conversations, by id
show diff <config> <config>: what two configurations have different
show logging: the last lines of the log
show running-config [all]: what differs from the defaults, or every key
show saves [name]: the saves, or the lines of one
show startup-config: what KiSS starts with
show version: the version of this server
write [<key> [name] | erase]: keep what runs for the next start, whole or one key
```

### copy

```
A configuration is running-config, startup-config or a save by its name.

Example:
! keep a save named lab, then go back to it
copy running-config lab
copy lab running-config
```

### erase

```
erase running-config goes back to the defaults, erase startup-config starts on them.
```

### no

```
The value below applies again: the one of the site, of the factory, or none.

Example:
no model
! the server exa, its url, its key, everything
no mcp exa
```

### set

```
Example:
set endpoints url hugging-face https://router.huggingface.co/v1
set endpoints key hugging-face
! KiSS then asks the user for the key, out of the chat
set model hugging-face/Qwen/Qwen4-35B-A3B
```

## Settings

### automation

```
automation <count> <text>: a message sent by itself after that many of the user, once a conversation

Example:
set automation 10 "Note what we decided in your memory"
```

### conversation: this conversation alone: its model, its title, messages sent later

```
model <endpoint/model>: the model that answers here, in place of model
title <text>: its title, 60 characters at most
at <moment> <message>: a message sent later, once: 09:00, 2026-12-31T09:00, +30m, +2h, +1d

It is kept at once, no write needed.

A message sent later wakes the model with nobody there, so it says all there is
to do, and a tool that asks the user is refused. A KiSS server alone sends one.

Example:
set conversation title "PR 391: 502 on login"
set conversation at +30m "Look whether the build is done"
set conversation at 09:00 "Tell me what is new"
show conversation
no conversation at 09:00
```

### endpoints: the LLM servers

```
url <name> <url>: its address, /v1 included
protocol <name> chat|messages|responses: the API it speaks [chat]
key <name>: its key, typed by the user
auth-header <name> <Header: Scheme>: the header that carries the key, the one of the protocol unless set
headers <name> <Name: value; ...>: more headers, split by ;
timeout <name> <seconds>: how long it may stay silent [120]
max-retries <name> <number>: how many times a busy endpoint is asked again [1800]
retry-pause <name> <seconds>: the wait between two of them [2]

Example:
set endpoints url hugging-face https://router.huggingface.co/v1
set endpoints key hugging-face
! KiSS then asks the user for the key, out of the chat
show models
set model hugging-face/Qwen/Qwen4-35B-A3B
! one of this machine
set endpoints url local http://127.0.0.1:8080/v1
```

### files: the tools on files and their limits

```
shell <shell>: the shell whose machine view, str_replace and create_file act on, this one unless set, in the startup-config or on the console only
max-load <bytes>: a file loaded whole at most [52428800]
max-megapixels <number>: an image read at most [100]
max-dimension <pixels>: the longest side of an image sent at most [1920]
jpeg-quality <1..100>: the quality of an image made again [85]
```

### mcp: the MCP servers, whose tools the model gets

```
url <name> <url>: its address
key <name>: its key, typed by the user
auth-header <name> <Header: Scheme>: the header that carries the key [Authorization: Bearer]
headers <name> <Name: value; ...>: more headers, split by ;
timeout <name> <seconds>: how long a call may take [310]

Example:
set mcp url exa https://mcp.exa.ai/mcp
set mcp key exa
! only for a server with a key: KiSS then asks the user for it
show tools
set tools use exa/web_search_exa always
```

### model

```
model <endpoint/model>: the model that answers, in every conversation without its own

Example:
show models
set model hugging-face/Qwen/Qwen4-35B-A3B
```

### models: the settings of each model, sent only when set

```
temperature <endpoint/model> <number>: how much it varies
top_p <endpoint/model> <0..1>: the likeliest tokens up to that share
top_k <endpoint/model> <number>: that many of the likeliest tokens
min_p <endpoint/model> <0..1>: the tokens at least that likely beside the best
max_tokens <endpoint/model> <number>: the length of a reply at most
presence_penalty <endpoint/model> <-2..2>: less of what was said
frequency_penalty <endpoint/model> <-2..2>: less of what was said often
seed <endpoint/model> <number>: the same seed, the same reply
reasoning_effort <endpoint/model> <word>: how much it thinks, low, medium, high or its own
compaction-trigger-tokens <endpoint/model> <number>: summarize the history once a request holds that many tokens
compaction-preserve-steps <endpoint/model> <number>: the last steps a summary leaves as written

Example:
show models
set models temperature hugging-face/Qwen/Qwen4-35B-A3B 0.7
set models compaction-trigger-tokens hugging-face/Qwen/Qwen4-35B-A3B 200000
```

### proxies: the servers a page reaches through this one, at proxy/<name>

```
url <name> <url>: the address it leads to
key <name>: the key sent there, which no page sees, typed by the user
auth-header <name> <Header: Scheme>: the header that carries the key [Authorization: Bearer]
headers <name> <Name: value; ...>: more headers, split by ;
timeout <name> <seconds>: how long the other side may stay silent [300]

A page takes the route of the same name: set endpoints proxy <name> <backend>
there, <backend> the name of this server among its mcp.

Example:
set proxies url hugging-face https://router.huggingface.co/v1
set proxies key hugging-face
```

### server: this server: where it listens, its name, its log

```
listen-address <address>: where it listens, 0.0.0.0 for every network [127.0.0.1]
listen-port <1..65535>: the port it listens on [8089]
hostname <word>: its name, which its prompt and its tools carry
key: the key its clients send, needed past 127.0.0.1, typed by the user
working-directory <path>: the directory its tools start in, in the startup-config or on the console only
log-level error|info|debug: how much the log says [debug]
log-buffer <bytes>: what show logging keeps [65536]
log-proxy <ip>: the reverse proxy whose X-Real-IP the log trusts, in the startup-config or on the console only
```

### shells: the shells of the model, a tool each

```
command <shell> <command line>: the program that runs a script read on its input, in the startup-config or on the console only
timeout <shell> <seconds>: how long a run may take [290]

Example:
set shells command box "ssh box bash -s"
```

### system-prompt

```
system-prompt <text>: what the model reads first
```

### tools: what the model may use

```
max-rounds <number>: the rounds of tool calls in a reply at most [1000]
max-output <bytes>: the text of a call the model reads at most [65536]
max-shown <bytes>: the text a call shows while it runs at most [4194304]
use <tool> never|ask|always: never hides it, ask asks the user at each call, always runs it, the user agreeing [ask]

A tool of an MCP server is named by both, exa/web_search_exa.

Example:
show tools
set tools use bash ask
```
