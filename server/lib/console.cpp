// console.cpp: the console of the interactive mode, as on a Cisco router: a
// line editor with its history, Tab to complete a word and ? to list what may
// follow, the log passing above the line being typed; exit, quit, Ctrl-C and
// Ctrl-D on an empty line stop the server

#include "lib/console.h"

#include "engine/complete.h"
#include "engine/engine.h"
#include "engine/text.h"
#include "lib/log-server.h"
#include "lib/quit.h"
#include "lib/term.h"

#include <algorithm>
#include <csignal>
#include <iterator>
#include <string>
#include <vector>

// the line being edited, written under the lock of the log since every log
// line draws it again: whether it shows, its prompt and its text, the byte
// the cursor stands at, and the row of the cursor below the first one
static bool        g_shown = false;
static std::string g_prompt;
static std::string g_text;
static size_t      g_cursor = 0;
static size_t      g_row    = 0;

// the keys an escape sequence names
enum {
    KEY_UP = 256,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_DELETE,
};

static const int CTRL_A    = 1;
static const int CTRL_C    = 3;
static const int CTRL_D    = 4;
static const int CTRL_E    = 5;
static const int CTRL_H    = 8;
static const int TAB       = 9;
static const int CTRL_K    = 11;
static const int ENTER     = 13;
static const int CTRL_U    = 21;
static const int CTRL_V    = 22;
static const int ESCAPE    = 27;
static const int BACKSPACE = 127;

// the milliseconds between two looks at whether the process ends
static const int TICK_MS = 100;

// the words that stop the server, the console's own: the engine never reads
// them, so no MCP client stops it
static const words_t QUIT = { "exit", "quit" };

// the prompt names the server, as a router names its host: forge#
static std::string prompt() {
    return engine_get("server hostname").value_or("") + "# ";
}

// the columns of UTF-8 text, one per character
static size_t columns(const std::string & s) {
    size_t n = 0;
    for (unsigned char c : s) {
        n += (c & 0xC0) != 0x80;
    }
    return n;
}

static bool continuation(size_t i) {
    return i < g_text.size() && ((unsigned char) g_text[i] & 0xC0) == 0x80;
}

// the byte of the character before i, and of the one after
static size_t before(size_t i) {
    do {
        i--;
    } while (i > 0 && continuation(i));
    return i;
}

static size_t after(size_t i) {
    do {
        i++;
    } while (continuation(i));
    return i;
}

// from the row of the cursor back to the start of the line, then down to the
// end of the screen
static void clear() {
    if (!g_shown) {
        return;
    }
    std::string out = "\r";
    if (g_row > 0) {
        out += "\x1b[" + std::to_string(g_row) + "A";
    }
    out += "\x1b[J";
    fputs(out.c_str(), stdout);
    fflush(stdout);
}

// the line, then the cursor back to its row and column; a line that fills
// its last row leaves the cursor at the start of the next one
static void draw() {
    if (!g_shown) {
        return;
    }
    const size_t width = (size_t) term_width();
    const size_t total = columns(g_prompt) + columns(g_text);
    const size_t at    = columns(g_prompt) + columns(g_text.substr(0, g_cursor));
    std::string  out   = g_prompt + g_text;
    if (total % width == 0) {
        out += "\n";
    }
    g_row = at / width;
    if (total / width > g_row) {
        out += "\x1b[" + std::to_string(total / width - g_row) + "A";
    }
    out += "\r";
    if (at % width > 0) {
        out += "\x1b[" + std::to_string(at % width) + "C";
    }
    fputs(out.c_str(), stdout);
    fflush(stdout);
}

// a change of the line, drawn again once made
template <typename F> static void edit(F change) {
    log_with([&]() {
        clear();
        change();
        draw();
    });
}

// the line as it stands, then the text below it, the line drawn again under
static void below(const std::string & text) {
    log_with([&]() {
        clear();
        fputs((g_prompt + g_text + "\n" + text + "\n").c_str(), stdout);
        draw();
    });
}

// the line left as typed, the console moving to the next one
static void leave(const std::string & mark) {
    log_with([&]() {
        clear();
        fputs((g_prompt + g_text + mark + "\n").c_str(), stdout);
        fflush(stdout);
        g_shown = false;
    });
}

static void show(const std::string & text) {
    const std::string p = prompt();
    log_with([&]() {
        g_prompt = p;
        g_text   = text;
        g_cursor = text.size();
        g_shown  = true;
        draw();
    });
}

// the next byte typed, -1 once stdin ends or the process does, each wait
// short so that no byte awaited holds the process
static int typed() {
    while (!term_wait(TICK_MS)) {
        if (quit_ending()) {
            return -1;
        }
    }
    return term_read();
}

// the next key, its bytes read one at a time: an escape sequence names a key,
// a UTF-8 sequence comes whole
static int key(std::string & bytes) {
    const int c = typed();
    bytes       = c < 0 ? "" : std::string(1, (char) c);
    if (c == ESCAPE) {
        const int open = typed();
        if (open != '[' && open != 'O') {
            return ESCAPE;
        }
        std::string params;
        int         last = typed();
        while (last >= '0' && last <= '9') {
            params += (char) last;
            last = typed();
        }
        switch (last) {
            case 'A':
                return KEY_UP;
            case 'B':
                return KEY_DOWN;
            case 'C':
                return KEY_RIGHT;
            case 'D':
                return KEY_LEFT;
            case 'H':
                return KEY_HOME;
            case 'F':
                return KEY_END;
            case '~':
                return params == "1" || params == "7" ? KEY_HOME :
                       params == "4" || params == "8" ? KEY_END :
                       params == "3"                  ? KEY_DELETE :
                                                        ESCAPE;
            default:
                return ESCAPE;
        }
    }
    if (c >= 0xC0) {
        const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        for (int i = 0; i < more; i++) {
            const int d = typed();
            if (d < 0) {
                return -1;
            }
            bytes += (char) d;
        }
    }
    return c;
}

// what may complete the line before the cursor: the words of the engine, and
// at the start of the line the words that stop the server
static words_t suggest(const std::string & typed) {
    words_t           next    = engine_suggest(typed);
    const std::string partial = partial_word(typed);
    if (trim(typed.substr(0, typed.size() - partial.size())).empty()) {
        for (const std::string & q : QUIT) {
            if (starts_with(q, lower(partial))) {
                next.push_back(q);
            }
        }
    }
    return next;
}

// the words of the candidates, no <hint>
static words_t words(const words_t & found) {
    words_t out;
    std::copy_if(found.begin(), found.end(), std::back_inserter(out), [](const std::string & f) { return !hinted(f); });
    return out;
}

// Tab: the line completed as far as the candidates agree, else the
// candidates listed
static void complete() {
    const std::string typed = g_text.substr(0, g_cursor);
    const words_t     hits  = words(suggest(typed));
    if (hits.empty()) {
        return;
    }
    const std::string line = extend_line(typed, hits);
    if (line == typed) {
        below(join(hits, " "));
        return;
    }
    edit([&]() {
        g_text   = line + g_text.substr(g_cursor);
        g_cursor = line.size();
    });
}

// ?: what may follow the line, or the words the word typed starts
static void help() {
    const words_t next = suggest(g_text.substr(0, g_cursor));
    below(next.empty() ? std::string(ERROR_PREFIX) + "nothing may follow" : join(next, " "));
}

// a line of the console as a batch: what it asks, an erase, the administrator
// confirms by Enter, as IOS takes [confirm], any other key leaving it undone
static std::string ran(const std::string & line) {
    const log_scope scope({
        { "console", 0 }
    });
    log_info("Console", "Command received");
    engine_typed typed;
    for (;;) {
        const engine_result r = engine_run(line, ENGINE_ADMIN, typed);
        if (r.asks.empty()) {
            log_info("Console", "Command %s", r.ok ? "done" : "failed");
            return r.text;
        }
        for (const engine_ask & a : r.asks) {
            // a secret is typed with its line, the console masking nothing
            if (a.kind == ENGINE_ASK_SECRET) {
                return std::string(ERROR_PREFIX) + a.key + " misses its value";
            }
            log_console(capital(a.question) + "? [confirm]\n");
            std::string bytes;
            const int   c = key(bytes);
            if (c != ENTER && c != '\n') {
                return std::string(ERROR_PREFIX) + "nothing done";
            }
            typed[a.key] = ENGINE_YES;
        }
    }
}

// the lines typed until a line or a key stops the server, or stdin or the
// process ends, which clears the line typed
static void edited() {
    std::vector<std::string> history;
    size_t                   at = 0;
    std::string              draft;
    show("");
    for (;;) {
        std::string bytes;
        const int   c = key(bytes);
        if (c < 0) {
            edit([]() { g_shown = false; });
            return;
        }
        if (c == ENTER || c == '\n') {
            const std::string line = g_text;
            leave("");
            if (std::find(QUIT.begin(), QUIT.end(), lower(trim(line))) != QUIT.end()) {
                raise(SIGTERM);
                return;
            }
            if (!trim(line).empty()) {
                if (history.empty() || history.back() != line) {
                    history.push_back(line);
                }
                log_console(ran(line) + "\n");
            }
            at = history.size();
            show("");
        } else if (c == TAB) {
            complete();
        } else if (c == '?') {
            help();
        } else if (c == CTRL_C || (c == CTRL_D && g_text.empty())) {
            leave(c == CTRL_C ? "^C" : "");
            raise(SIGTERM);
            return;
        } else if (c == KEY_UP && at > 0) {
            if (at == history.size()) {
                draft = g_text;
            }
            at--;
            edit([&]() {
                g_text   = history[at];
                g_cursor = g_text.size();
            });
        } else if (c == KEY_DOWN && at < history.size()) {
            at++;
            edit([&]() {
                g_text   = at == history.size() ? draft : history[at];
                g_cursor = g_text.size();
            });
        } else if (c == KEY_LEFT && g_cursor > 0) {
            edit([]() { g_cursor = before(g_cursor); });
        } else if (c == KEY_RIGHT && g_cursor < g_text.size()) {
            edit([]() { g_cursor = after(g_cursor); });
        } else if (c == KEY_HOME || c == CTRL_A) {
            edit([]() { g_cursor = 0; });
        } else if (c == KEY_END || c == CTRL_E) {
            edit([]() { g_cursor = g_text.size(); });
        } else if ((c == BACKSPACE || c == CTRL_H) && g_cursor > 0) {
            edit([]() {
                const size_t from = before(g_cursor);
                g_text.erase(from, g_cursor - from);
                g_cursor = from;
            });
        } else if ((c == KEY_DELETE || c == CTRL_D) && g_cursor < g_text.size()) {
            edit([]() { g_text.erase(g_cursor, after(g_cursor) - g_cursor); });
        } else if (c == CTRL_U) {
            edit([]() {
                g_text.erase(0, g_cursor);
                g_cursor = 0;
            });
        } else if (c == CTRL_K) {
            edit([]() { g_text.erase(g_cursor); });
        } else if (c == CTRL_V || (c >= ' ' && c != BACKSPACE && c < KEY_UP)) {
            // Ctrl-V types the next key as it is, a ? among them
            if (c == CTRL_V && key(bytes) < 0) {
                edit([]() { g_shown = false; });
                return;
            }
            edit([&]() {
                g_text.insert(g_cursor, bytes);
                g_cursor += bytes.size();
            });
        }
    }
}

// the console on its terminal, given back as it was found once done
static void editor() {
    log_attach({ clear, draw });
    edited();
    term_restore();
}

void console_start() {
    if (term_raw()) {
        quit_thread(editor);
    }
}
