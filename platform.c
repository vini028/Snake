#include "platform.h"

#ifdef _WIN32

#include <conio.h>
#include <windows.h>

bool platform_init(void) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode)) {
            SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
    return true;
}

void platform_shutdown(void) {
    /* Nada a restaurar no console Windows */
}

int platform_poll_key(void) {
    if (!_kbhit()) {
        return -1;
    }
    int ch = _getch();
    /* Teclas especiais/setas retornam prefixo 0 ou 224 no Windows */
    if (ch == 0 || ch == 224) {
        int ext = _getch();
        switch (ext) {
            case 72: return 'w'; /* Seta cima */
            case 80: return 's'; /* Seta baixo */
            case 75: return 'a'; /* Seta esquerda */
            case 77: return 'd'; /* Seta direita */
            default: return -1;
        }
    }
    return ch;
}

void platform_sleep_ms(int ms) {
    if (ms > 0) {
        Sleep((DWORD)ms);
    }
}

bool platform_get_terminal_size(int *cols, int *rows) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (out == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(out, &info)) {
        return false;
    }
    /* srWindow e a janela visivel, nao o buffer de rolagem inteiro */
    *cols = info.srWindow.Right - info.srWindow.Left + 1;
    *rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    return true;
}

#else

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static struct termios orig_termios;
static bool termios_saved = false;

void platform_shutdown(void) {
    if (termios_saved) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        termios_saved = false;
    }
}

bool platform_init(void) {
    if (!isatty(STDIN_FILENO)) {
        return false;
    }
    if (tcgetattr(STDIN_FILENO, &orig_termios) == -1) {
        return false;
    }
    termios_saved = true;
    atexit(platform_shutdown);

    struct termios raw = orig_termios;
    raw.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    return tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == 0;
}

int platform_poll_key(void) {
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(STDIN_FILENO, &readfds);

    struct timeval tv = {0, 0};
    int ready = select(STDIN_FILENO + 1, &readfds, NULL, NULL, &tv);
    if (ready <= 0) {
        return -1;
    }

    unsigned char ch = 0;
    if (read(STDIN_FILENO, &ch, 1) != 1) {
        return -1;
    }

    /* Suporte basico a setas ANSI: ESC [ A/B/C/D */
    if (ch == 27) {
        unsigned char seq[2];
        if (read(STDIN_FILENO, &seq[0], 1) == 1 && seq[0] == '[' &&
            read(STDIN_FILENO, &seq[1], 1) == 1) {
            switch (seq[1]) {
                case 'A': return 'w';
                case 'B': return 's';
                case 'C': return 'd';
                case 'D': return 'a';
                default: return -1;
            }
        }
        return -1;
    }

    return (int)ch;
}

void platform_sleep_ms(int ms) {
    if (ms <= 0) {
        return;
    }
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

bool platform_get_terminal_size(int *cols, int *rows) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0 || ws.ws_row == 0) {
        return false;
    }
    *cols = (int)ws.ws_col;
    *rows = (int)ws.ws_row;
    return true;
}

#endif