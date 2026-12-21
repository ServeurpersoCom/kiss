// term-posix.cpp: the terminal of the console on Linux and macOS, termios

#if !defined(_WIN32)

#    include "lib/term.h"

#    include <poll.h>
#    include <sys/ioctl.h>
#    include <termios.h>
#    include <unistd.h>

static termios g_saved;
static bool    g_raw = false;

void term_restore() {
    if (g_raw) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_saved);
        g_raw = false;
    }
}

// bytes as typed, no echo and no line discipline; Ctrl-C reaches the console
// as a byte, output keeps its newline translation; a process in the
// background of its terminal leaves it alone, which would stop it
bool term_raw() {
    if (!isatty(STDIN_FILENO) || tcgetpgrp(STDIN_FILENO) != getpgrp() || tcgetattr(STDIN_FILENO, &g_saved) != 0) {
        return false;
    }
    termios raw = g_saved;
    raw.c_iflag &= ~(tcflag_t) (BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_lflag &= ~(tcflag_t) (ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cflag |= CS8;
    raw.c_cc[VMIN]  = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
        return false;
    }
    g_raw = true;
    return true;
}

bool term_wait(int ms) {
    pollfd in = { STDIN_FILENO, POLLIN, 0 };
    return poll(&in, 1, ms) != 0;
}

int term_read() {
    unsigned char c;
    return read(STDIN_FILENO, &c, 1) == 1 ? c : -1;
}

// 80 columns, the width of a terminal by default, when it tells none
int term_width() {
    winsize ws;
    return ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 ? ws.ws_col : TERM_WIDTH;
}

#endif
