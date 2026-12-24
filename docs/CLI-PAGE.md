<!-- written by the build from help, never by hand -->

# The CLI of the page

What the page adds to [CLI.md](CLI.md), `help <word>` for each.

## attach

```
attach: show the conversations of the KiSS server, the user only
```

## detach

```
detach: leave it for the conversations of this browser, the user only
```

## export

```
export [<id> | conversations | <config>]: offer the user a file: this conversation, another, all, or a configuration with its keys
```

## import

```
import: ask the user for a file, conversations or lines
```

## show css

```
show css: the CSS of the page by component, to aim a style sheet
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
