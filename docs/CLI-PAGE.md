<!-- written by the build from help, never by hand -->

# The CLI of the page

What the page adds to [CLI.md](CLI.md), `help <word>` for each.

## attach

```
attach: switch to the conversations kept on the KiSS server. Only the user can run it

The server keeps them and goes on answering when the page is closed. It is the one set with set mcp url backend.

Example:
set mcp url backend http://127.0.0.1:8089/mcp
attach
```

## detach

```
detach: switch back to the conversations kept in this browser. Only the user can run it

The server and the browser each keep their own conversations: nothing is copied or deleted.
```

## export

```
export [<id> | conversations | <config>]: save conversations or settings to a file on the computer of the user

Alone, it saves this conversation. import loads the file back.
A file of settings contains the keys, readable by anyone who has it.

Example:
! this conversation
export
! all the conversations
export conversations
! the settings
export running-config
```

## import

```
import: load a file made by export, or a file of command lines

Conversations are added to those already here. Command lines run as if they were typed.
```

## show css

```
show css: show the CSS of the page, to write a style sheet

Each part of the page has its own class, such as svelte-composer for the input field. To change one: help style

Example:
! the CSS of the input field only
show css | include composer
```

## show version

```
show version: show the version of the page and of its KiSS servers

A server is listed once the page reached it, which refresh does.
```

## display

```
display: how the messages are displayed

thinking closed|open|inference: the thinking of the model: folded, open, or open while it writes [inference]
tool-calls closed|open|inference: the tool calls: folded, open, or open while they run [inference]
rendering <thinking|reply> markdown|plain: show the text formatted, or as the model wrote it [markdown]
preview-argument <argument>: the argument displayed on a folded tool call [description]

With inference, it is open while the model writes, then folded.

Example:
! always fold the thinking
set display thinking closed
! show answers as plain text
set display rendering reply plain
```

## style

```
style: the look of the page

sheet <name> <css>: extra CSS for the page, under a name of your choice

bg, fg and accent are enough for a whole theme: the other colors follow them.

Example:
! change the main color
set style accent purple
! a bigger input field
set style sheet big ".svelte-composer { font-size: 2rem }"
```

## endpoints proxy

```
endpoints proxy <name> <mcp name of that server>: reach this endpoint through a KiSS server, where it is set in proxies under the same name. A model needs the approval of the user to set it
```

## mcp proxy

```
mcp proxy <name> <mcp name of that server>: reach this MCP server through a KiSS server, where it is set in proxies under the same name. A model needs the approval of the user to set it
```

## tools preview-argument

```
tools preview-argument <tool> <argument>: the argument displayed when a call of this tool is folded
```
