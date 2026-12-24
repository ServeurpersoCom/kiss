<!-- written by the build from help, never by hand -->

# The CLI of the page

What the page adds to [CLI.md](CLI.md), `help <word>` for each.

## attach

```
attach: show the conversations of the KiSS server, the user only

That server is the one mcp url backend names. It keeps them, and answers even with
the page closed.

Example:
set mcp url backend http://127.0.0.1:8089/mcp
attach
```

## detach

```
detach: leave the KiSS server for the conversations of this browser, the user only

Each keeps its own: none is copied nor deleted.
```

## export

```
export [<id> | conversations | <config>]: offer the user a file: conversations, or a configuration

The file of a configuration holds its keys in clear. import reads both back.

Example:
! this conversation, then all, then the settings
export
export conversations
export running-config
```

## import

```
import: ask the user for a file, conversations or lines

Conversations join the others, those already here skipped. Lines run as if typed.
```

## show css

```
show css: the CSS of the page by component, to aim a style sheet

A selector copied from it aims at that component alone: help style.

Example:
show css | include composer
```

## show version

```
show version: the version of the page and of its KiSS servers

A line each. A server that does not answer is left out.
```

## display

```
display: how the thread shows a turn

thinking closed|open|inference: the thinking, folded or not [inference]
tool-calls closed|open|inference: the tool calls, folded or not [inference]
rendering <thinking|reply> markdown|plain: how thinking, or reply, is written [markdown]
preview-argument <argument>: what a folded call shows [description]

inference opens it while the model writes, then folds it.

Example:
set display thinking closed
set display rendering reply plain
```

## style

```
style: the look of the page

sheet <name> <css>: CSS over the one of the page

bg, fg and accent make a whole theme, every other color follows.

Example:
set style accent purple
show css
set style sheet big ".svelte-composer { font-size: 2rem }"
```

## endpoints proxy

```
endpoints proxy <name> <server>: go through the route of the same name of that KiSS server, the user agreeing
```

## mcp proxy

```
mcp proxy <name> <server>: go through the route of the same name of that KiSS server, the user agreeing
```

## tools preview-argument

```
tools preview-argument <tool> <argument>: what a folded call of it shows
```
