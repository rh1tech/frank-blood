/*
 * frank-blood — the boot shell's own screen: the boot log, or an error (no
 * SD card, missing game data, a fatal game error) in a red bar over it, its
 * hint at the bottom. Nothing else: the welcome is the game's, in its own
 * art (frwelcome.cpp), from when the game has loaded it; this screen shows
 * until then and on the errors. Drawn into the frame on screen with its own
 * palette until the game shows its first frame.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "shell.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "display.h"
#include "font6x8.h"

#define W DISPLAY_W
#define H DISPLAY_H

enum {
    C_BG = 0,
    C_TEXT,      /* bone */
    C_HI,        /* bright red */
    C_ERR,       /* hot red */
    C_DIM,
    C_PANEL,
    C_ERRBAR,
    C_WHITE,
    C_N
};

/* layout (320x200) */
#define TX0 8
#define TX1 (W - 8)
#define LOG_Y0 6
#define LOG_Y1 (H - 4)
#define LOG_COLS ((TX1 - TX0) / 6)

static uint8_t *scr;
static int log_y0, log_rows, log_col, log_row;
static uint32_t shown_us;
bool shell_active;
bool shell_art;
static void (*art_redraw)(void);
#define ART_LINES 8
#define ART_COLS 52
static char art_lines[ART_LINES][ART_COLS + 1];
static int art_n;   /* lines so far, ever */

/* ---- Drawing ---- */

static void fill(int x0, int y0, int x1, int y1, uint8_t c) {
    for (int y = y0; y < y1; y++) memset(scr + y * W + x0, c, (size_t)(x1 - x0));
}

static uint8_t pal_rgb[256 * 3];

static void palette(void) {
    static const uint8_t base[C_N * 3] = {
        0, 0, 0,        /* bg */
        214, 200, 176,  /* text */
        255, 64, 40,    /* highlight */
        255, 40, 24,    /* error */
        140, 118, 104,  /* dim */
        0, 0, 0,        /* panel: the background */
        140, 10, 6,     /* error bar */
        255, 255, 255,  /* white */
    };
    memset(pal_rgb, 0, sizeof(pal_rgb));
    memcpy(pal_rgb, base, sizeof(base));
    display_set_palette(pal_rgb, 0, 256);
    display_palette_sync();   /* the screen is drawn without a present */
}

static void glyph(int x, int y, char ch, uint8_t c) {
    if (x < 0 || x + 6 > W || y < 0 || y + 8 > H) return;   /* off the screen: not drawn */
    unsigned u = (unsigned char)ch;
    const uint8_t *g = font6x8[(u >= 32 && u < 127) ? u - 32 : '?' - 32];
    for (int r = 0; r < 8; r++)
        for (int k = 0; k < 6; k++)
            if (g[r] & (0x80 >> k)) scr[(y + r) * W + x + k] = c;
}

static void text(int x, int y, const char *s, uint8_t c) {
    for (; *s; s++, x += 6) glyph(x, y, *s, c);
}

static void text_center(int y, const char *s, uint8_t c) {
    text((W - 6 * (int)strlen(s)) / 2, y, s, c);
}

/* The whole screen: the log; with an error, a red bar over it and its hint
 * at the bottom. */
static void screen(const char *error, const char *hint) {
    art_redraw = NULL;   /* the shell's own screen again (an error screen) */
    shell_art = false;
    scr = display_front();
    memset(scr, C_BG, W * H);
    palette();
    log_y0 = LOG_Y0;
    int bottom = LOG_Y1;
    if (error) {
        fill(TX0, log_y0, TX1, log_y0 + 12, C_ERRBAR);
        fill(TX0, log_y0, TX1, log_y0 + 1, C_ERR);
        text_center(log_y0 + 2, error, C_WHITE);
        log_y0 += 17;
    }
    if (hint) {
        text_center(H - 12, hint, C_HI);
        bottom = H - 16;
    }
    log_rows = (bottom - log_y0) / 9;
    log_col = log_row = 0;
    shell_active = true;
}

void shell_welcome(void) {
    screen(NULL, NULL);
    shown_us = time_us_32();
}

void shell_error(const char *title_text, const char *hint) {
    screen(title_text, hint);
}

void shell_end(unsigned min_ms) {
    while (time_us_32() - shown_us < min_ms * 1000u) tight_loop_contents();
}

/* The game's first frame: hand the screen and the palette over. */
void shell_release(const uint8_t *game_rgb) {
    if (!shell_active) return;
    scr = NULL;
    art_redraw = NULL;
    shell_art = false;
    shell_active = false;
    if (game_rgb) display_set_palette(game_rgb, 0, 256);
}

/* ---- The log ---- */

static void log_scroll(void) {
    const int top = log_y0 * W;
    memmove(scr + top, scr + top + 9 * W, (size_t)(9 * W * (log_rows - 1)));
    fill(TX0, log_y0 + 9 * (log_rows - 1), TX1, log_y0 + 9 * log_rows, C_PANEL);
    log_row = log_rows - 1;
}

static void log_newline(void) {
    log_col = 0;
    if (++log_row >= log_rows) log_scroll();
}

static void log_putc(char ch, uint8_t c) {
    if (ch == '\n') { log_newline(); return; }
    if (ch == '\r') {
        log_col = 0;
        fill(TX0, log_y0 + log_row * 9, TX1, log_y0 + log_row * 9 + 9, C_PANEL);
        return;
    }
    if (log_col >= LOG_COLS) log_newline();
    const int x = TX0 + log_col * 6, y = log_y0 + log_row * 9;
    fill(x, y, x + 6, y + 9, C_PANEL);
    glyph(x, y, ch, c);
    log_col++;
}

/* the game-art welcome's log: whole lines, wrapped at ART_COLS */
static void art_text(const char *buf) {
    static int col;
    for (const char *p = buf; *p; p++) {
        char *l = art_lines[art_n % ART_LINES];
        if (*p == '\n' || col >= ART_COLS) {
            art_n++;
            col = 0;
            art_lines[art_n % ART_LINES][0] = 0;
            if (*p == '\n') continue;
            l = art_lines[art_n % ART_LINES];
        }
        if (*p == '\r') continue;
        l[col++] = *p;
        l[col] = 0;
    }
    art_redraw();
}

int shell_art_lines(const char **out, int max) {
    const int last = art_lines[art_n % ART_LINES][0] ? art_n : art_n - 1;   /* the line being written counts */
    int n = 0;
    for (int i = last - max + 1; i <= last; i++)
        if (i >= 0 && i > art_n - ART_LINES) out[n++] = art_lines[i % ART_LINES];
    return n;
}

void shell_game_art_end(void) {
    art_redraw = NULL;
    shell_art = false;   /* the game's next frame releases the shell (shell_release) */
}

void shell_game_art(void (*redraw)(void)) {
    if (!shell_active) return;
    art_n = 0;
    memset(art_lines, 0, sizeof(art_lines));
    art_redraw = redraw;
    shell_art = true;
    redraw();
}

static void log_text(uint8_t c, const char *buf) {
    if (art_redraw) { art_text(buf); return; }
    if (!scr) return;
    for (const char *s = buf; *s;) {     /* word wrap */
        if (*s != ' ' && *s != '\n' && *s != '\r') {
            int n = 0;
            while (s[n] && s[n] != ' ' && s[n] != '\n' && s[n] != '\r') n++;
            if (log_col > 0 && log_col + n > LOG_COLS) log_newline();
            while (n--) log_putc(*s++, c);
        } else {
            if (*s == ' ' && log_col >= LOG_COLS) log_newline();
            else log_putc(*s, c);
            s++;
        }
    }
}

static void log_vprint(uint8_t c, const char *fmt, va_list ap) {
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    fputs(buf, stdout);
    log_text(c, buf);
}

void shell_puts_quiet(const char *s) {
    log_text(C_DIM, s);
}

void shell_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprint(C_TEXT, fmt, ap);
    va_end(ap);
}

void shell_highlight(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprint(C_HI, fmt, ap);
    va_end(ap);
}

void shell_errorf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprint(C_ERR, fmt, ap);
    va_end(ap);
}
