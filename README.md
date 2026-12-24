# KiSS

**A web harness with no settings panel. You talk; the model sets up the page.**

One HTML file, no account, plus an optional C++ server per machine. Give it one endpoint, yourself
or through the `client.conf` of the site, and the model bootstraps the rest: other endpoints, MCP
servers, tools, style, typed by the model itself in a CLI modeled on Cisco IOS. Anything that opens
a way out of the page waits for your yes, and a key goes from your keyboard to the page, never
through the model.

```
you     add Hugging Face, I have a token, and go light

KiSS    set endpoints url hf https://router.huggingface.co/v1
        set endpoints key hf
        set style bg #faf9f5
        set style fg #141413

        Value of endpoints key hf
        [ ************ ]  [ OK ]  [ Cancel ]

        Allow this change?
        + set endpoints url hf https://router.huggingface.co/v1
        [ Once ]  [ Refuse ]

        ! the user typed endpoints key hf
        + ! endpoints key hf is set
        + set endpoints url hf https://router.huggingface.co/v1
        - set style bg "oklch(0.17 0.005 260)"
        + set style bg #faf9f5
        - set style fg #f2f1ef
        + set style fg #141413
```

## Architecture

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://github.com/user-attachments/assets/700127b7-bff9-4b69-9528-b29082e8114c">
  <source media="(prefers-color-scheme: light)" srcset="https://github.com/user-attachments/assets/1601b9f4-138e-423e-9a7e-1b454e87c43b">
  <img alt="KiSS: one core, thin hosts" src="https://github.com/user-attachments/assets/1601b9f4-138e-423e-9a7e-1b454e87c43b">
</picture>

KiSS is also a research project in agentic architecture: what an agent harness becomes when every
rule of it is written once, as a machine that starts no thread and reaches no socket, clock or file.

- **One core.** `core/` holds what KiSS does: the CLI and its engine, the protocols of the
  endpoints, the MCP client, the conversations, the turn of the agent and the compaction of its
  history. A turn is a state machine: it takes what happened and names the one thing it awaits
  next, a request sent, a pause, a file written, a tool run, an answer of the user.
- **Thin hosts.** A host does that one thing and hands the result back, holding no rule of its
  own. The server links the core natively and does it with threads, sockets and files; the page
  runs the same core compiled to WebAssembly and does it with `fetch` and IndexedDB. A page
  detached from its server is a server of its own.
- **The build holds the line.** `core/` builds on its own directory alone: a file of it that
  reaches for a socket or a thread fails the build of the server and of the page alike.

```
core/      the core, written once, with its laws
server/    its host on a machine: the agent, HTTP, the tools, the console
webui/     its host in a browser, and the page
```

### Where it goes

A goal to explore: a core that waits on nothing should run wherever a host can send a request and
keep a file, down to a microcontroller. The board in view is an ESP32-P4, two RISC-V cores at
400 MHz and 32 MB of PSRAM on 5 x 5 cm, holding the whole harness, its CLI, its MCP client, its
conversations and its page, the model answering over the network.

Such a target is a measure as much as a host: every byte the core holds shows there. What it
frees there, it frees on the server and in the page too, with the same features and code as simple
as before.

## Endpoints

KiSS speaks the OpenAI compatible chat completions for now, plus the Anthropic Messages API and the
OpenAI Responses API in their own protocols. Type these lines after a `/`, or just ask the model. A
key left out opens a masked field: it never enters the conversation.

**llama-server**, or any OpenAI compatible server:

```
set endpoints url local http://localhost:9931/v1
```

**Hugging Face**:

```
set endpoints url hf https://router.huggingface.co/v1
set endpoints key hf
```

**Claude**:

```
set endpoints url claude https://api.anthropic.com/v1
set endpoints protocol claude messages
set endpoints key claude
```

**ChatGPT**:

```
set endpoints url gpt https://api.openai.com/v1
set endpoints protocol gpt responses
set endpoints key gpt
```

Then `refresh`, `show models`, `set model claude/<model>`, and `copy run start` to keep it.

## A real CLI, the Cisco IOS way

```
sh run | include ^set endpoints
show running-config all | count ^set tools
show diff work running-config
copy running-config work
copy run start
```

`help` tells everything, `help endpoints` one thing, and `set endpoints ?` what may follow, the same
words for you and for the model: [docs/CLI.md](docs/CLI.md).

Any unambiguous prefix works. A batch applies whole or not at all and answers with the exact
change, `-` then `+`. Endpoints, models, sampling, system prompt, MCP servers, tools, display and
style all go through it, for the model as for you.

## Secure by design

- **A way out asks every time**: a new endpoint or MCP address, a tool opened. No answer turns the
  question off, and a key follows a URL the model wrote only once the user said yes to the question
  that names it.
- **The firewall reads the effect**, not the command: whatever spells a change, the diff decides.
- **Every MCP tool starts on `ask`**, each call shown with its real arguments.

What the model reaches on your computer is yours to watch: a command runs with the rights of the
user who starts the server.

## Quick start

```
./build.sh
build/server
```

The server serves the page on http://127.0.0.1:8089/ and the MCP of the machine beside it, as
`docs/BACKEND.md` describes. `./buildwebui.sh` rebuilds the page first, when it changes, compiling
`core/` to WebAssembly with the WASI SDK.

It starts on `configs/startup-config.conf` of the directory it starts in, keeps its conversations in
`conversations/` there, and serves `client.conf` of that directory to the page when there is one;
`--configs`, `--client-conf` and `--conversations` give each a path of its own. To host the page
alone, copy `webui/dist/index.html` to any static web server, with an optional `client.conf` beside
it: `set` lines that give a fresh page its endpoints.

## Built with itself

KiSS is developed with KiSS, by a variety of models, Claude, GPT, Qwen, GLM and more, working in a
rootless container they reach through MCP.

## Documentation

- [docs/CORE.md](docs/CORE.md): the commands, the configuration, the firewall, the conversations and
  the agent, the same on every host.
- [docs/BACKEND.md](docs/BACKEND.md): the server, its tools, its MCP, its proxy and its security.
- [docs/FRONTEND.md](docs/FRONTEND.md): the page, its cards, its style and what the browser keeps.

## License

MIT
