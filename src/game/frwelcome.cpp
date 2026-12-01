/*
 * frank-blood — the welcome screen in the game's own art, from when the game
 * has loaded its palette, its tiles and its fonts (blood.cpp, after
 * viewInit) to its first frame: the game's loading screen (kLoadScreen),
 * BLOOD on the title plate every menu of the game has (tile 2038, the big
 * font), the version, the boot log and the board in the game's small menu
 * font over a band of the picture darkened with the game's shade table.
 * Before that, and on the error screens, the shell shows only its log
 * (shell.c): the game's art is on the card and not read yet.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "build.h"
#include "compat.h"
#include "common_game.h"
#include "gamemenu.h"
#include "globals.h"
#include "screen.h"
#include "view.h"

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "frank/platform.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"

extern "C" {
#include "display.h"
#include "shell.h"
}

#ifndef FRANK_BLOOD_VERSION
#define FRANK_BLOOD_VERSION "?"
#endif
#ifndef FRANK_BOARD_ID
#define FRANK_BOARD_ID "?"
#endif

#define W 320
#define H 200
#define F_SMALL 3            /* the game's options menus' font */
#define F_BIG 1              /* its titles' */
#define LOG_Y0 112           /* the log's band */
#define LOG_ROWS 6
#define FOOT_Y 170

#define WELCOME_MS 6000
static uint32_t shown_us;

static void shade_rect(uint8_t *fb, int x0, int y0, int x1, int y1, int shade) {
    const uint8_t *t = palookup[0] + (shade << 8);
    for (int y = y0; y < y1; y++)
        for (uint8_t *p = fb + y * W + x0, *e = p + (x1 - x0); p < e; p++) *p = t[*p];
}

static void small(const char *s, int x, int y, int shade, int position, bool shadow = false) {
    viewDrawText(F_SMALL, s, x, y, shade, 0, position, shadow);
}

static void redraw(void) {
    uint8_t *fb = display_front();
    const intptr_t saved = frameplace;
    frameplace = (intptr_t)fb;

    /* the game's loading screen, the title on its plate */
    rotatesprite(160 << 16, 100 << 16, 65536, 0, kLoadScreen, 0, 0, 64 + 8 + 2, 0, 0, xdim - 1, ydim - 1);
    int th = 0;
    gMenuTextMgr.GetFontInfo(F_BIG, NULL, NULL, &th);
    rotatesprite(160 << 16, 20 << 16, 65536, 0, 2038, -128, 0, 78, 0, 0, xdim - 1, ydim - 1);
    viewDrawText(F_BIG, "BLOOD", 160, 20 - th / 2, -128, 0, 1, true);
    small("for RP2350  -  frank-blood " FRANK_BLOOD_VERSION, 160, 41, 0, 1, true);
    small("Blood (c) 1997 Monolith Productions", 160, 50, 16, 1, true);

    /* the boot log: its last lines */
    shade_rect(fb, 12, LOG_Y0, W - 12, H - 4, 48);
    const char *lines[LOG_ROWS];
    const int n = shell_art_lines(lines, LOG_ROWS);
    for (int i = 0; i < n; i++) small(lines[i], 18, LOG_Y0 + 3 + i * 9, 8, 0);

    /* the board */
    char line[64];
    const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
    const unsigned psram = sys / ((qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB);
    const unsigned flash = sys / ((qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB);
    snprintf(line, sizeof(line), "%s   CPU %u   PSRAM %u   FLASH %u MHz", FRANK_BOARD_ID, sys, psram, flash);
    small(line, 160, FOOT_Y, 24, 1);
    small("Port (c) 2026 Mikhail Matveev", 160, FOOT_Y + 9, 0, 1);
    small("github.com/rh1tech/frank-blood", 160, FOOT_Y + 18, 16, 1);

    frameplace = saved;
}

/* blood.cpp, after viewInit: the palette, the tiles and the fonts are in */
extern "C" void frank_welcome_game(void) {
    if (!shell_active) return;
    /* the engine's drawing state for 320x200 (xdim, ylookup...): the game's
     * own setgamemode later finds it set and returns */
    if (!xdim) setgamemode(1, W, H, 8);
    /* the game's palette with its gamma, to the display ourselves: while the
     * shell is up the game's palette changes are held (frlayer.c) */
    /* baseDAC itself (the engine's faded copy is still black, the game fades
     * in from black later), made now from the palette and the gamma table
     * (the game makes it again when it sets its video mode) */
    scrSetGamma(gGamma);
    uint8_t rgb[256 * 3];
    for (int i = 0; i < 256; i++) {
        rgb[i * 3] = baseDAC[i].red;
        rgb[i * 3 + 1] = baseDAC[i].green;
        rgb[i * 3 + 2] = baseDAC[i].blue;
    }
    /* black first (in either palette), then the game's palette, then the
     * picture: else it shows a frame in the shell's colours */
    memset(display_front(), 0, W * H);
    display_set_palette(rgb, 0, 256);
    display_palette_sync();
    const uint32_t f0 = display_frames();   /* shown from the next vertical blank */
    while (display_frames() - f0 < 2) tight_loop_contents();
    shell_game_art(redraw);
    shown_us = time_us_32();
}

/* blood.cpp, before the logos: the welcome is up WELCOME_MS at least (the
 * shell's own screen before it only checks the card and the data) */
extern "C" void frank_welcome_hold(void) {
    if (!shell_art) return;
    while (time_us_32() - shown_us < WELCOME_MS * 1000u) frank_watchdog_feed();
    shell_game_art_end();
}
