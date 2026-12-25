<!-- written by the build from help all, never by hand -->

# The CLI of KiSS

What the server answers to `help all`. [CLI-PAGE.md](CLI-PAGE.md) tells what the page adds.

```
KiSS is configured with command lines, like a Cisco IOS router.

A setting applies as soon as it is set. write saves it for the next start.
End a line with ? to see what can follow: set endpoints ?
A word can be shortened as long as only one matches: sh run
Put a text between quotes: set system-prompt "Be brief"
Never write a key or a password in a line. Leave it out and KiSS asks the user for it: set endpoints key hugging-face
When a line needs the approval of the user, KiSS asks for it. If they refuse, do not try again.
To keep only some lines of an output: show running-config | include endpoints

In this help, <word> is to be replaced, [word] is optional, a | b is a choice, and [120] at the end of a line is the default value.
```

## Commands

```
compact: replace the old messages with a summary, to free room for the model
copy <from> <to>: replace a configuration with a copy of another
erase <id> [<id> ...] | conversations | <config>: delete conversations, a save or settings
help [word] | all: show the help: a summary, a command or a setting, or everything
no <key> [name] [value] | <module> <name>: remove a setting, or a whole item
prune: delete the old versions of edited messages and retried answers
scan: ask all the servers for their models and their tools
send new [on <model>] <message> | copy [on <model>] <message> | <id> <message>: send a message to another conversation, where a model answers it
set <key> [name] <value>: change a setting
show <key> [name] | <module> [name]: show settings
show conversations: list the conversations
show diff <config> <config>: compare two configurations
show logging: show the log of the server
show messages <id> [last|<number>]: list the messages of a conversation, or read one
show running-config [all]: show the settings in use now
show saves [name]: list the saves, or show the settings in one
show startup-config: show the settings saved for the next start
show version: show the version of this server
stop <id>: stop the answer being written in another conversation
write [<key> [name] | <module> <name> | erase]: save the settings for the next start
```

### compact

```
The model then reads the summary and the last messages instead of the whole conversation. The user still sees every message.
To do it automatically past a certain size: set models compaction-trigger-tokens
```

### copy

```
running-config: the settings in use now
startup-config: the settings saved for the next start
any other name: a save

Example:
! save the settings under the name lab
copy running-config lab
! go back to them later
copy lab running-config
```

### erase

```
erase <id>: delete a conversation. The first characters of its id are enough
erase <id> <id>: delete several conversations
erase conversations: delete all the conversations, except the pinned ones
erase running-config: go back to the default settings now
erase startup-config: go back to the default settings at the next start
erase <save>: delete a save

KiSS asks for confirmation first. What is deleted cannot be recovered.

Example:
! find the id of a conversation, then delete it
show conversations
erase 4f2a
! delete the save named lab
erase lab
```

### help

```
Example:
! a command
help erase
! a group of settings, then one of them
help endpoints
help endpoints timeout
! the same thing while typing a line
set endpoints ?
```

### no

```
The default value applies again, if there is one.
If a value is given, it must be the current one, otherwise nothing is removed.
Removing the last setting of an endpoint removes its model settings too.
Removing the last setting of an MCP server removes its tool permissions too.

Example:
! remove the model
no model
! remove the MCP server exa, with its url, its key and the rest
no mcp exa
```

### prune

```
When a message is edited or an answer retried, the old version is kept, with everything that followed it. prune deletes these old versions. The conversation stays as it is displayed now.

KiSS asks for confirmation first. What is deleted cannot be recovered.
```

### scan

```
KiSS already scans each server when KiSS starts, when you add it, and every scan-pause seconds if it did not answer.
Use scan when the models or the tools of a server have changed: it asks all the servers now.

Example:
scan
show models
show tools
```

### send

```
send new: open a new conversation, with the default model, or with the one named after on
send copy: open a copy of this conversation, with the messages of its current branch and its model, or the one named after on
send <id>: write to an existing conversation, even while its model is answering

The other conversation receives the message as one from its user, and its model answers there. Nothing comes back by itself: read the answer with show messages <id> last, which says still writing until it is over. To end an answer that goes on for too long: stop <id>

Worth it for independent tasks that are long to do and short to report. Say what to reach and how to measure it, not how to do it: each model finds its own way.
For a message of several lines, write \n inside quotes.

Example:
! give the same open task to three models, each in its own conversation, then keep the best
send new on local/qwen "Copy /srv/app to /tmp/try-1, make its JSON parser as fast as you can. Log each timing in /tmp/bench-1.log"
send new on local/gemma "Copy /srv/app to /tmp/try-2, make its JSON parser as fast as you can. Log each timing in /tmp/bench-2.log"
send new on local/phi "Copy /srv/app to /tmp/try-3, make its JSON parser as fast as you can. Log each timing in /tmp/bench-3.log"
! later, in another call, read each answer: still writing means wait and read again
show messages 4f2a last
```

### set

```
To list the settings of a group: help endpoints

Example:
set endpoints url hugging-face https://router.huggingface.co/v1
set endpoints key hugging-face
! KiSS then asks the user for the key, out of the chat
set model hugging-face/Qwen/Qwen4-35B-A3B
```

### show

```
show models and show tools also list what the servers offer, as KiSS remembers it. scan asks them again.

Example:
! all the endpoints, then their urls only
show endpoints
show endpoints url
! the models of one endpoint
show models | include hugging-face/
```

### show conversations

```
Each line gives the id, the date and the title, then the model if the conversation has its own, and the moment of the next scheduled message, in UTC, if there is one. * marks the current conversation.
```

### show diff

```
running-config: the settings in use now
startup-config: the settings saved for the next start
any other name: a save

Example:
! what has changed since the last write
show diff startup-config running-config
```

### show logging

```
set server log-level chooses how detailed it is.
set server log-buffer chooses how much is kept.

Example:
! the errors only
show logging | include error
```

### show messages

```
Without a number, each message is listed with its number and its first words. With a number, or last, the full text of that message is shown. A finished reply with no text is not listed, one being written is: last is the last message listed.

Example:
! find the id, list the messages, then read the last one
show conversations
show messages 4f2a
show messages 4f2a last
```

### show running-config

```
Only the settings that differ from the defaults are listed. With all, every setting is.

Example:
show running-config
! every setting about endpoints, defaults included
show running-config all | include endpoints
```

### show saves

```
A save is made with copy.

Example:
copy running-config lab
show saves
show saves lab
```

### show startup-config

```
They are saved with write. Until then, KiSS starts with its defaults.
```

### show version

```
Its name is chosen with set server hostname.
```

### stop

```
The conversation stays, with what its model wrote so far. Write to it again with send <id>, in a later call: a turn takes a moment to end.

Example:
! a conversation that goes on for too long
show conversations
stop 4f2a
```

### write

```
A setting applies as soon as it is set, but it is lost at the next start if it is not saved.

write: save all the settings
write <key> [name]: save one setting only
write <module> <name>: save one item only, with all its settings
write erase: delete what was saved, so the next start uses the defaults

Removing a server from startup-config removes its model settings or tool permissions too.
Saving a server or its URL also drops settings for models and tools that no longer have any in running-config.

Example:
set model hugging-face/Qwen/Qwen4-35B-A3B
! save the model only
write model
! save one endpoint only, with its url, its key and the rest
write endpoints hugging-face
! save everything
write
```

### filter

```
| include <pattern>: keep the lines that match
| exclude <pattern>: remove the lines that match
| begin <pattern>: start at the first line that matches
| count <pattern>: count the lines that match

Add a filter at the end of any line. The pattern is a regular expression, and case matters.

Example:
show running-config | include endpoints
show running-config | exclude ^set (tools|style)
```

## Settings

### automation

```
automation <number> <message>: send this message automatically after that number of user messages, once per conversation

Example:
! after the 10th message of the user
set automation 10 "Note what we decided in your memory"
```

### conversation: the settings of this conversation only

```
model <endpoint[/model]>: the model of this conversation, instead of the one set with set model
title <text>: its title, up to 60 characters
at <delay> <message>: send a message later, once, after a delay: +30m, +2h, +1d, +1h30m. To cancel it, name its moment as show conversation gives it, in UTC

They are saved with the conversation: write is not needed.

A scheduled message wakes the model up, and the user may not be there. So write in it everything the model needs to know. Tools that need the approval of the user are refused in that answer.
Scheduling needs a KiSS server: a page alone cannot do it.

Example:
set conversation title "PR 391: 502 on login"
set conversation at +30m "Check whether the build is done"
set conversation at +1d "Tell me what is new"
! see them, then cancel one by its moment
show conversation
no conversation at 2026-12-26T09:30Z
```

### endpoints: the servers that run the models

```
url <name> <url>: its address, usually ending in /v1
protocol <name> chat|messages|responses: the API it uses: messages for Anthropic, responses or chat for OpenAI, chat for almost all the others [chat]
key <name>: its API key. KiSS asks the user for it
auth-header <name> <Header: Scheme>: the HTTP header that carries the key, when the server expects an unusual one
headers <name> <Name: value; ...>: extra HTTP headers, separated by ;
timeout <name> <seconds>: how long to wait when the server sends nothing [120]
max-retries <name> <number>: how many times to try again when the server is busy [1800]
retry-pause <name> <seconds>: how long to wait between two tries [2]

Example:
set endpoints url hugging-face https://router.huggingface.co/v1
set endpoints key hugging-face
! KiSS now asks the user for the key
! list the models, then choose one
show models
set model hugging-face/Qwen/Qwen4-35B-A3B
! a server on this machine, without a key
set endpoints url local http://127.0.0.1:8080/v1
```

### files: the limits of the tools that read and write files

```
shell <shell>: the shell used to reach the files, when they are on another machine: a name from the shells settings. Only in the startup-config or on the console
max-load <bytes>: the largest file that can be opened [52428800]
max-megapixels <number>: the largest image that can be opened, in megapixels [100]
max-dimension <pixels>: larger images are reduced to this size, on their longest side, before the model sees them [1920]
jpeg-quality <1..100>: the JPEG quality of reduced images [85]

Example:
! smaller images, so the model spends fewer tokens on them
set files max-dimension 1280
set files jpeg-quality 70
```

### mcp: the MCP servers, which give tools to the model

```
url <name> <url>: its address
key <name>: its key, if it needs one. KiSS asks the user for it
auth-header <name> <Header: Scheme>: the HTTP header that carries the key [Authorization: Bearer]
headers <name> <Name: value; ...>: extra HTTP headers, separated by ;
timeout <name> <seconds>: how long a tool call can last [310]

Example:
set mcp url exa https://mcp.exa.ai/mcp
! only if the server needs a key: KiSS then asks the user for it
set mcp key exa
! list the tools, then let the model use one without asking
show tools
set tools use exa/web_search_exa always
```

### model

```
model <endpoint[/model]>: the model that answers, except in conversations that have their own

An endpoint alone, without a model, answers with the only model it has.

Example:
show models
set model hugging-face/Qwen/Qwen4-35B-A3B
! a server that runs one model, whatever its name
set model llama-server
```

### models: the parameters of each model

```
temperature <endpoint/model> <number>: how random the answers are, 0 being the most predictable
top_p <endpoint/model> <0..1>: choose only among the most likely tokens, up to this total probability
top_k <endpoint/model> <number>: choose only among this number of the most likely tokens
min_p <endpoint/model> <0..1>: ignore the tokens less likely than this fraction of the most likely one
max_tokens <endpoint/model> <number>: the maximum length of an answer, in tokens
presence_penalty <endpoint/model> <-2..2>: above 0, avoid the words already used
frequency_penalty <endpoint/model> <-2..2>: above 0, avoid the words already used often
seed <endpoint/model> <number>: with the same seed, the same question gets the same answer, if the server supports it
reasoning_effort <endpoint/model> <word>: how much the model thinks: low, medium, high, or another level it accepts
compaction-trigger-tokens <endpoint/model> <number>: summarize the old messages automatically when the conversation reaches this number of tokens
compaction-preserve-steps <endpoint/model> <number>: how many of the last steps the summary leaves as they are, a step being a message or one round of an answer

A parameter that is not set is not sent, and the server uses its own value.

Example:
set models temperature hugging-face/Qwen/Qwen4-35B-A3B 0.7
! summarize automatically from 200,000 tokens
set models compaction-trigger-tokens hugging-face/Qwen/Qwen4-35B-A3B 200000
```

### proxies: servers that pages reach through this one, without knowing their keys

```
url <name> <url>: the address of the server to reach
key <name>: its key, which stays here and is not given to the pages. KiSS asks the user for it
auth-header <name> <Header: Scheme>: the HTTP header that carries the key [Authorization: Bearer]
headers <name> <Name: value; ...>: extra HTTP headers, separated by ;
timeout <name> <seconds>: how long to wait when the server sends nothing [300]

The page then uses the same name, with this server as the way to it. If this server is called backend in the mcp settings of the page, type there:
set endpoints proxy hugging-face backend

Example:
set proxies url hugging-face https://router.huggingface.co/v1
set proxies key hugging-face
```

### scan-pause

```
scan-pause <seconds>: how long to wait before scanning again a server that did not answer [300]

KiSS scans each server for its models or its tools when it starts and when you add one. With 0, a server that did not answer is scanned again only by scan.

Example:
set scan-pause 60
```

### server: the settings of this server

```
listen-address <address>: the address it listens on: 127.0.0.1 for this machine only, 0.0.0.0 for the whole network [127.0.0.1]
listen-port <1..65535>: the port it listens on [8089]
hostname <word>: its name, which the model sees in the description of its tools
key: the key clients must send, required to listen on the network. KiSS asks the user for it
working-directory <path>: the folder its tools start in. Only in the startup-config or on the console
log-level error|info|debug: how detailed the log is [debug]
log-buffer <bytes>: how much of the log show logging keeps [65536]

To stop the server, type exit or quit on its console.

Example:
set server hostname lab
! open it to the network: set a key first, KiSS asks the user for it
set server key
set server listen-address 0.0.0.0
```

### shells: the shells the model can use, each one a tool

```
command <shell> <command line>: the program to start, which reads the commands on its standard input. Only in the startup-config or on the console
timeout <shell> <seconds>: how long a command can run [290]

Example:
! a shell on another machine, through ssh
set shells command box "ssh box bash -s"
```

### system-prompt

```
system-prompt <text>: the instructions the model reads before every conversation

Example:
set system-prompt "Answer in French, in a few words"
! remove it
no system-prompt
```

### tools: which tools the model can use, and their limits

```
max-rounds <number>: how many times in a row the model can call tools in one answer [1000]
max-output <bytes>: how much of the output of a tool the model reads [65536]
max-shown <bytes>: how much of the output of a tool is displayed while it runs [4194304]
use <tool> never|ask|always: with never, the model does not see the tool; with ask, the user approves each call; with always, it runs without asking. A model needs the approval of the user to set it [ask]

The tool of an MCP server is written <server>/<tool>, as in exa/web_search_exa.

Example:
! list the tools, then have the user approve each command of bash
show tools
set tools use bash ask
```
