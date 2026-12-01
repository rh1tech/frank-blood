/*
 * frank-blood — the boot shell: the boot log and the error screens
 * (shell.c), then the welcome in the game's art (frwelcome.cpp).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_SHELL_H
#define FRANK_SHELL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* True while a shell screen is up (the game's palette is held back). */
extern bool shell_active;
/* The welcome in the game's own art (frwelcome.cpp), from when the game has
 * loaded its palette, tiles and fonts to its first frame: the log's lines
 * go to `redraw` (shell_art_lines) instead of the shell's font, and the
 * game's palette is shown. */
extern bool shell_art;
void shell_game_art(void (*redraw)(void));
/* Its end: the game's next frame takes the screen and the palette. */
void shell_game_art_end(void);
/* The log's last lines, oldest first; returns how many (at most max). */
int shell_art_lines(const char **out, int max);

void shell_welcome(void);
/* An error screen: `title` in a red bar, `hint` at the bottom. */
void shell_error(const char *title, const char *hint);
/* Keep the welcome up at least min_ms since it was drawn. */
void shell_end(unsigned min_ms);
/* The game's first frame: drop the shell, show `game_rgb` (may be NULL). */
void shell_release(const uint8_t *game_rgb);

/* Lines into the log (and the UART). */
void shell_printf(const char *fmt, ...);
void shell_highlight(const char *fmt, ...);
void shell_errorf(const char *fmt, ...);
/* The game's own boot messages, dim, into the log only. */
void shell_puts_quiet(const char *s);

#ifdef __cplusplus
}
#endif

#endif
