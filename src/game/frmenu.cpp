/*
 * frank-blood — the settings window (F12), in the look of Blood's own menus:
 * drawn with the game's art through the engine, in the game's palette. The
 * title on its plate (tile 2038, the big font) as every menu of the game
 * has it, the rows in the game's small menu font with the selected one's
 * shade pulsing as the game's do, the game's slider (2204, 2028), the blood
 * dripping down from the top (the BDRIP animation of the game's menus); the
 * frozen game picture darkened behind it with the game's own shade table.
 * The layout is frank-duke3d's (frank-idtech1's settings window): the
 * settings of a page on the left, the selected one's control and help on
 * the right, a status line, a confirmation for a restart.
 *
 * It edits the game's own settings (sound, mouse look, aiming, gamma, the
 * view) and the board's (settings.c: the sound output, the volume, stereo,
 * the mouse's scale, vsync, the fps counter). On closing, what changed is
 * saved: the game's to its nblood.cfg (CONFIG_WriteSetup), the board's to
 * frank.cfg (settings.c).
 *
 * It runs from handleevents (frlayer.c), which the game calls from its
 * top-level loops only, never from inside the renderer: drawing with the
 * engine here does not disturb a frame being drawn.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "build.h"
#include "compat.h"
#include "common_game.h"
#include "blood.h"
#include "config.h"
#include "control.h"
#include "demo.h"
#include "gamemenu.h"
#include "globals.h"
#include "messages.h"
#include "mmulti.h"
#include "network.h"
#include "player.h"
#include "qav.h"
#include "screen.h"
#include "sound.h"
#include "view.h"

#include <stdio.h>
#include <string.h>

extern "C" {
#include "display.h"
#include "settings.h"
/* main.c */
extern int frank_vsync;
void __attribute__((noreturn)) frank_restart(void);
}

extern int32_t gMouseAim;   /* config.cpp: mouse look (in "toggle" aiming) */

#define W 320
#define H 200

/* ---- the settings model (frank-idtech1's fui_menu.c) ---- */

enum { K_SUB, K_INT, K_BOOL, K_RADIO, K_ACTION };

struct node_t {
    const char *label;
    unsigned char kind;
    int lo, hi;
    const char *const *opts;     /* K_RADIO: one per value lo..hi */
    const node_t *kids;          /* K_SUB */
    int nkids;
    bool (*opt_ok)(int v);       /* K_RADIO: the values this board has, or all */
    bool (*visible)(void);       /* shown on this build, or always */
    int (*get)(void);
    void (*set)(int v);
    void (*fmt)(int v, char *buf);   /* K_INT: the value as shown, or the number */
    void (*run)(void);           /* K_ACTION */
    bool game;                   /* a setting of the game's (nblood.cfg) */
    const char *help;
};

/* the rows: label, kind, lo, hi, opts, kids, nkids, opt_ok, visible, get, set, fmt, run, game, help */
#define SUB(l, k, h) { l, K_SUB, 0, 0, NULL, k, COUNT(k), NULL, NULL, NULL, NULL, NULL, NULL, false, h }
#define INT(l, lo, hi, g, s, f, gm, h) { l, K_INT, lo, hi, NULL, NULL, 0, NULL, NULL, g, s, f, NULL, gm, h }
#define BOOL(l, g, s, gm, h) { l, K_BOOL, 0, 1, NULL, NULL, 0, NULL, NULL, g, s, NULL, NULL, gm, h }
#define RADIO(l, hi, o, ok, vis, g, s, gm, h) { l, K_RADIO, 0, hi, o, NULL, 0, ok, vis, g, s, NULL, NULL, gm, h }
#define ACTION(l, r, h) { l, K_ACTION, 0, 0, NULL, NULL, 0, NULL, NULL, NULL, NULL, NULL, r, false, h }
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static bool game_dirty;      /* nblood.cfg to be written on closing */
static bool closing;
static char status_msg[40];

#define MAX_ROWS 16

/* the rows of a page, without the hidden ones */
static int rows_of(const node_t *n, const node_t **out) {
    int c = 0;
    for (int i = 0; i < n->nkids && c < MAX_ROWS; i++)
        if (!n->kids[i].visible || n->kids[i].visible()) out[c++] = &n->kids[i];
    return c;
}

static int node_get(const node_t *n) {
    const int v = n->get();
    return n->kind == K_BOOL ? v != 0 : clampi(v, n->lo, n->hi);
}

static void node_set(const node_t *n, int v) {
    n->set(v);
    if (n->game) game_dirty = true;
}

/* ---- the settings themselves ---- */

static settings_t *B;   /* the board's (settings.c) */

/* sound */
static int get_out(void) { return B->audio; }
static void set_out(int v) {
    B->audio = v;
    settings_apply();   /* the output switches now (frank-sdk) */
    snprintf(status_msg, sizeof(status_msg), "Sound: %s", settings_out_name(v));
}
static int get_volume(void) { return B->volume; }
static void set_volume(int v) { B->volume = v; settings_apply(); }
static void fmt_percent(int v, char *buf) { snprintf(buf, 12, "%d%%", v * 10); }
static int get_stereo(void) { return B->stereo; }
static void set_stereo(int v) { B->stereo = v; settings_apply(); }
static int get_fxvol(void) { return FXVolume >> 4; }
static void set_fxvol(int v) { sndSetFXVolume(v << 4); }
static int get_musvol(void) { return MusicVolume >> 4; }
static void set_musvol(int v) { sndSetMusicVolume(v << 4); }
static int get_3d(void) { return gStereo; }
static void set_3d(int v) { gStereo = v; }

/* mouse: the look as the game's "mouse aiming" in its toggle mode, on */
static int get_look(void) { return !gMouseAiming && gMouseAim; }
static void set_look(int v) {
    gMouseAiming = 0;
    gMouseAim = v;
}
static int get_flip(void) { return gMouseAimingFlipped; }
static void set_flip(int v) { gMouseAimingFlipped = v; }
static int get_sens(void) { return gMouseSensitivity >> 12; }   /* the game's slider: 0..0x20000, 0x1000 a step */
static void set_sens(int v) {
    gMouseSensitivity = v << 12;
    CONTROL_SetMouseSensitivity(gMouseSensitivity);
}
static int get_scale(void) { return B->mouse; }
static void set_scale(int v) { B->mouse = v; }
static void fmt_tenths(int v, char *buf) { snprintf(buf, 12, "%d.%dx", v / 10, v % 10); }
static int get_invert(void) { return B->invert; }
static void set_invert(int v) { B->invert = v; }

/* the gamepad (frlayer.c gives it to jfmact as SDL's game controller) */
static int get_pad(void) { return gSetup.usejoystick; }
static void set_pad(int v) {
    gSetup.usejoystick = v;
    CONTROL_JoystickEnabled = v && CONTROL_JoyPresent;
}
/* the game's two button layouts: told apart by what A does */
static int get_layout(void) { return JoystickFunctions[0][0] == gamefunc_Jump; }
static void set_layout(int v) { CONFIG_SetJoystickDefaults(v); }
static int get_dead(void) { return (JoystickAnalogueDead[0] * 20 + 16383) / 32767; }
static void set_dead(int v) {
    for (int i = 0; i < 4; i++) {   /* the sticks */
        JoystickAnalogueDead[i] = v * 32767 / 20;
        CONTROL_SetJoyAxisDead(i, JoystickAnalogueDead[i]);
    }
}
static void fmt_five(int v, char *buf) { snprintf(buf, 12, "%d%%", v * 5); }

/* the game */
static int get_autoaim(void) { return gAutoAim; }
static void set_autoaim(int v) {   /* as the game's SetAutoAim */
    gAutoAim = v;
    if (!gDemo.at0 && !gDemo.at1) {
        gProfile[myconnectindex].nAutoAim = gAutoAim;
        netBroadcastPlayerInfo(myconnectindex);
    }
}
static int get_run(void) { return gAutoRun; }
static void set_run(int v) { gAutoRun = v; }
/* the game's SetWeaponSwitch: never, if new (bits 1 and 2), by rating (bit 1) */
static int get_wswitch(void) { return (gWeaponSwitch & 2) ? 1 : (gWeaponSwitch & 1) ? 2 : 0; }
static void set_wswitch(int v) {
    gWeaponSwitch &= ~(1 | 2);
    if (v == 1) gWeaponSwitch |= 2 | 1;
    else if (v == 2) gWeaponSwitch |= 1;
}
static int get_crosshair(void) { return gAimReticle; }
static void set_crosshair(int v) { gAimReticle = v; }
static int get_messages(void) { return gMessageState; }
static void set_messages(int v) {
    gMessageState = v;
    gGameMessageMgr.SetState(gMessageState);
}
static int get_stats(void) { return gLevelStats; }
static void set_stats(int v) { gLevelStats = v; }
static int get_showweap(void) { return gShowWeapon; }
static void set_showweap(int v) { gShowWeapon = v; }

/* the display */
static int get_gamma(void) { return gGamma; }
static void set_gamma(int v) {   /* as the game's SetGamma; the picture around the window shows it */
    gGamma = v;
    scrSetGamma(gGamma);
    gSetDacRange(0, 256, baseDAC);
}
static int get_size(void) { return 7 - gViewSize; }   /* the game's view sizes: 0 the largest */
static void set_size(int v) {
    viewResizeView(7 - v);
    snprintf(status_msg, sizeof(status_msg), "From closing this window");
}
static int get_detail(void) { return gDetail; }
static void set_detail(int v) { gDetail = v; }
static int get_tilt(void) { return gSlopeTilting; }
static void set_tilt(int v) { gSlopeTilting = v; }
static int get_bob(void) { return gViewVBobbing; }
static void set_bob(int v) { gViewVBobbing = v; }
static int get_sway(void) { return gViewHBobbing; }
static void set_sway(int v) { gViewHBobbing = v; }
static int get_vsync(void) { return frank_vsync; }
static void set_vsync(int v) { frank_vsync = v; }
static int get_fps(void) { return B->showfps; }
static void set_fps(int v) { B->showfps = v; }
static bool is_composite(void) {
#if FRANK_VIDEO_OUT_COMPOSITE
    return true;
#else
    return false;
#endif
}
static int get_tv(void) { return B->tvpal; }
static void set_tv(int v) {
    B->tvpal = v;
    snprintf(status_msg, sizeof(status_msg), "From the next start");
}

static bool confirm(const char *question);

static void do_back(void) { closing = true; }
static void do_restart(void) {
    if (!confirm("Restart the board?")) return;
    settings_save();
    if (game_dirty) CONFIG_WriteSetup(0);
    frank_restart();
}

static const char *const stereo_opts[] = { "Stereo", "Swapped", "Mono" };
static const char *const layout_opts[] = { "Classic", "Modern" };
static const char *const autoaim_opts[] = { "Never", "Always", "Hitscan" };
static const char *const wswitch_opts[] = { "Never", "If new", "By rating" };
static const char *const showweap_opts[] = { "Off", "Sprite", "Voxel" };
static const char *const tv_opts[] = { "NTSC", "PAL" };
static const char *out_names[6];   /* settings.c's, for this board */

static bool out_ok(int v) { return settings_out_ok(v); }

static const node_t sound_kids[] = {
    RADIO("Output", 5, out_names, out_ok, NULL, get_out, set_out, false,
          "Where the sound goes:\nthe TV (HDMI), the\nboard's DAC (I2S) or\nits codec's outputs,\nPWM, a DAC HAT; what\nthis board has.\nIt switches now."),
    INT("Volume", 0, 10, get_volume, set_volume, fmt_percent, false,
        "Everything the board\nplays, on every\noutput."),
    RADIO("Channels", 2, stereo_opts, NULL, NULL, get_stereo, set_stereo, false,
          "Swapped: left and\nright change places.\nMono: both the same."),
    INT("Sound volume", 0, 15, get_fxvol, set_fxvol, NULL, true, "The effects' volume\n(the game's)."),
    INT("Music volume", 0, 15, get_musvol, set_musvol, NULL, true, "The OPL music's\nvolume."),
    BOOL("3D audio", get_3d, set_3d, true, "Sounds placed left\nand right as their\nsources are."),
};

static const node_t mouse_kids[] = {
    BOOL("Mouse look", get_look, set_look, true,
         "On: the mouse looks\nup and down, all the\ntime. Off: it moves\nforward and back."),
    BOOL("Invert look", get_flip, set_flip, true, "Push the mouse\nforward to look down."),
    INT("Sensitivity", 0, 32, get_sens, set_sens, NULL, true, "The game's mouse\nsensitivity."),
    INT("Scale", 1, 30, get_scale, set_scale, fmt_tenths, false,
        "The mouse's counts\ntimes this: for mice\ntoo fast or too slow\nat any sensitivity."),
    BOOL("Invert Y", get_invert, set_invert, false,
         "The mouse's forward\nand back reversed,\nfor moving and for\nlooking."),
};

static const node_t pad_kids[] = {
    BOOL("Gamepad", get_pad, set_pad, true,
         "A USB gamepad plays\nthe game. Select+Start\nopens this window\nalways."),
    RADIO("Layout", 1, layout_opts, NULL, NULL, get_layout, set_layout, true,
          "The game's two\nbutton layouts.\nModern: the sticks\nmove and look, A\njumps. The game's\ncontrols menu\nchanges each button."),
    INT("Dead zone", 0, 10, get_dead, set_dead, fmt_five, true, "How far a stick moves\nbefore it counts."),
};

static const node_t game_kids[] = {
    RADIO("Auto aim", 2, autoaim_opts, NULL, NULL, get_autoaim, set_autoaim, true,
          "Shots find a target\nabove or below:\nnever, always, or\nfor hitscan weapons\nonly."),
    BOOL("Always run", get_run, set_run, true, "Run all the time;\nthe run key then\nwalks."),
    RADIO("Weapon switch", 2, wswitch_opts, NULL, NULL, get_wswitch, set_wswitch, true,
          "Take a weapon up when\nit is picked up:\nnever, if it is new,\nor by its rating."),
    BOOL("Crosshair", get_crosshair, set_crosshair, true, "The crosshair in the\nmiddle of the view."),
    BOOL("Messages", get_messages, set_messages, true, "Pickup and other\nmessages at the top."),
    BOOL("Level stats", get_stats, set_stats, true, "Time, kills and\nsecrets on the screen."),
    RADIO("Show weapons", 2, showweap_opts, NULL, NULL, get_showweap, set_showweap, true,
          "Other players'\nweapons: off, as\nsprites, as voxels."),
};

static const node_t display_kids[] = {
    INT("Gamma", 0, 15, get_gamma, set_gamma, NULL, true, "The game's gamma:\nbrighter to the right."),
    INT("Screen size", 0, 7, get_size, set_size, NULL, true,
        "The view: 7 is the\nwhole screen,\nsmaller below."),
    INT("Detail", 0, 4, get_detail, set_detail, NULL, true, "The game's detail\nlevel."),
    BOOL("Slope tilting", get_tilt, set_tilt, true, "The view tilts on\nslopes."),
    BOOL("View bobbing", get_bob, set_bob, true, "The view bobs up and\ndown as Caleb walks."),
    BOOL("View swaying", get_sway, set_sway, true, "The view sways from\nside to side."),
    BOOL("VSync", get_vsync, set_vsync, false,
         "On: each frame waits\nfor the TV's next one\n(60 fps, no tearing).\nOff: as fast as it\ndraws."),
    BOOL("FPS counter", get_fps, set_fps, false, "Frames per second in\nthe top right."),
    RADIO("TV system", 1, tv_opts, NULL, is_composite, get_tv, set_tv, false,
          "Composite: the TV's\ncolour system.\nFrom the next start."),
};

static const node_t root_kids[] = {
    SUB("Sound", sound_kids, "The output, volumes,\nmusic."),
    SUB("Mouse", mouse_kids, "Mouse look and the\nmouse's speed."),
    SUB("Gamepad", pad_kids, "A USB gamepad: on or\noff, its layout."),
    SUB("Game", game_kids, "Aiming, running,\nweapons, what the\nscreen shows."),
    SUB("Display", display_kids, "Gamma, the view\nsize, vsync."),
    ACTION("Restart", do_restart, "Saves the settings,\nthen restarts."),
    ACTION("Back to game", do_back,
           "Esc or F12 does the\nsame. What changed\nis saved to the SD\ncard."),
};

static const node_t root = SUB("Settings", root_kids, NULL);

static void value_text(const node_t *n, char *buf) {
    buf[0] = 0;
    switch (n->kind) {
    case K_INT:
        if (n->fmt) n->fmt(node_get(n), buf);
        else snprintf(buf, 12, "%d", node_get(n));
        break;
    case K_BOOL: strcpy(buf, node_get(n) ? "On" : "Off"); break;
    case K_RADIO: snprintf(buf, 16, "%s", n->opts[node_get(n) - n->lo]); break;
    case K_SUB: strcpy(buf, ">"); break;
    default: break;
    }
}

/* ---- drawing: the game's art, the game's palette ---- */

static uint8_t *fb;          /* the frame drawn into */
static uint8_t backdrop[W * H] __attribute__((aligned(4)));   /* the game picture, darkened */
static int tick;             /* frames since the window opened: the pulse, the drips */
static uint8_t c_edge, c_edge_dk, c_sel;

/* Blood's shade tables have 64 shades; composite shows dark colours darker,
 * so the window is lighter there */
#if FRANK_VIDEO_OUT_COMPOSITE
#define BACK_SHADE 20        /* the game picture behind the window */
#define PANE_SHADE 44        /* behind the panes */
#define SEL_RGB 176, 24, 16  /* the selected row's bar */
#define EDGE_RGB 232, 48, 32
#define EDGE_DK_RGB 112, 16, 8
#else
#define BACK_SHADE 36
#define PANE_SHADE 54
#define SEL_RGB 88, 4, 0
#define EDGE_RGB 168, 16, 8
#define EDGE_DK_RGB 56, 4, 0
#endif

#define F_ROW 3              /* the game's small menu font (its options menus) */
#define F_TITLE 1            /* the big one (its titles) */
#define SH_TEXT 32           /* the game's shade of a row not selected */
#define SH_DIM 40
#define SH_VALUE 16

/* the nearest colour of the game's palette (255 is the engine's transparent) */
static uint8_t nearest(int r, int g, int b) {
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 255; i++) {
        const int dr = curpalette[i].r - r, dg = curpalette[i].g - g, db = curpalette[i].b - b;
        const int d = dr * dr + dg * dg + db * db;
        if (d < bd) { bd = d; best = i; }
    }
    return (uint8_t)best;
}

static void fill(int x0, int y0, int x1, int y1, uint8_t c) {
    for (int y = y0; y < y1; y++) memset(fb + y * W + x0, c, (size_t)(x1 - x0));
}

/* darker through the game's shade table, as the engine shades walls */
static void shade_rect(int x0, int y0, int x1, int y1, int shade) {
    const uint8_t *t = palookup[0] + (shade << 8);
    for (int y = y0; y < y1; y++)
        for (uint8_t *p = fb + y * W + x0, *e = p + (x1 - x0); p < e; p++) *p = t[*p];
}

/* a pane: the picture darker still, a blood-red edge with a dark one inside */
static void pane(int x0, int y0, int x1, int y1) {
    shade_rect(x0, y0, x1, y1, PANE_SHADE);
    fill(x0, y0, x1, y0 + 1, c_edge);
    fill(x0, y1 - 1, x1, y1, c_edge);
    fill(x0, y0, x0 + 1, y1, c_edge);
    fill(x1 - 1, y0, x1, y1, c_edge);
    fill(x0 + 1, y0 + 1, x1 - 1, y0 + 2, c_edge_dk);
    fill(x0 + 1, y0 + 1, x0 + 2, y1 - 1, c_edge_dk);
}

/* the game's fonts (gMenuTextMgr: the menus' own) */
static int text_w(const char *s, int font = F_ROW) {
    char line[48];
    int n = 0;
    while (s[n] && s[n] != '\n' && n < 47) { line[n] = s[n]; n++; }
    line[n] = 0;
    int w = 0;
    gMenuTextMgr.GetFontInfo(font, line, &w, NULL);
    return w;
}

static void text(int x, int y, const char *s, int shade, int font = F_ROW) {
    char line[48];
    int n = 0;
    while (s[n] && s[n] != '\n' && n < 47) { line[n] = s[n]; n++; }
    line[n] = 0;
    gMenuTextMgr.DrawText(line, font, x, y, shade, 0, false);
}

static void text_right(int x1, int y, const char *s, int shade) { text(x1 - text_w(s), y, s, shade); }
static void text_center(int cx, int y, const char *s, int shade) { text(cx - text_w(s) / 2, y, s, shade); }

/* the selected row: the game's menus pulse it (32 - totalclock & 63) */
static int pulse(void) { return 32 - ((tick * 2) & 63); }

/* the game's slider (CGameMenuItemSlider): v of lo..hi, its centre at cx */
static void slider(int cx, int y, int v, int lo, int hi) {
    rotatesprite(cx << 16, y << 16, 65536, 0, 2204, 0, 0, 10, 0, 0, xdim - 1, ydim - 1);
    const int width = tilesizx[2204] - 8;
    const int cursor = cx + (hi > lo ? (v - lo) * width / (hi - lo) : 0) - width / 2;
    rotatesprite(cursor << 16, y << 16, 65536, 0, 2028, 0, 0, 10, 0, 0, xdim - 1, ydim - 1);
}

/* the blood dripping down from the top: the game's menus' BDRIP, on our
 * own clock (the game's stands still while the window is open) */
static CGameMenuItemQAV drips("", 3, 160, 100, "BDRIP", true);
static bool drips_ready;

static void draw_drips(void) {
    if (!drips_ready) {
        CGameMenuEvent ev = { kMenuEventInit, 0 };
        drips.Event(ev);
        drips_ready = true;
    }
    const ClockTicks saved = totalclock;
    totalclock = saved + tick * 2;
    drips.Draw();
    totalclock = saved;
}

/* layout (the game's 320x200) */
#define CRUMB_Y 36
#define LX0 6
#define LX1 176
#define RX0 180
#define RX1 314
#define PY0 46
#define PY1 178
#define ROW_H 9
#define LIST_ROWS ((PY1 - PY0 - 6) / ROW_H)
#define SY0 181
#define SY1 196
#define HELP_H 9

#define MAX_DEPTH 3
static const node_t *stack[MAX_DEPTH];
static int sel_stack[MAX_DEPTH], top_stack[MAX_DEPTH];
static int depth;

static void help_text(int x, int y, const char *s) {
    while (s && *s) {
        if (y + HELP_H - 2 > PY1 - 3) break;
        text(x, y, s, SH_DIM);
        y += HELP_H;
        s = strchr(s, '\n');
        if (s) s++;
    }
}

static void draw_right(const node_t *n) {
    char buf[16];
    pane(RX0, PY0, RX1, PY1);
    const int ix = RX0 + 8, cx = (RX0 + RX1) / 2;
    int y = PY0 + 6;
    text(ix, y, n->label, 0);
    y += 14;
    switch (n->kind) {
    case K_INT: {
        slider(cx, y + 4, node_get(n), n->lo, n->hi);
        y += 14;
        value_text(n, buf);
        text_center(cx, y, buf, SH_VALUE);
        y += 16;
        break;
    }
    case K_BOOL:
    case K_RADIO: {
        static const char *const bool_opts[] = { "Off", "On" };
        const char *const *opts = n->kind == K_BOOL ? bool_opts : n->opts;
        const int lo = n->kind == K_BOOL ? 0 : n->lo;
        const int count = n->kind == K_BOOL ? 2 : n->hi - n->lo + 1;
        const int v = node_get(n);
        for (int i = 0; i < count; i++) {
            if (n->opt_ok && !n->opt_ok(lo + i)) continue;
            const bool on = v == lo + i;
            if (on) fill(ix, y + 2, ix + 4, y + 6, c_edge);
            text(ix + 10, y, opts[i], on ? 0 : SH_DIM);
            y += 10;
        }
        y += 6;
        break;
    }
    case K_SUB: {
        const node_t *rows[MAX_ROWS];
        const int c = rows_of(n, rows);
        for (int i = 0; i < c && y < PY1 - 24; i++, y += HELP_H) {
            text(ix, y, rows[i]->label, SH_DIM);
            value_text(rows[i], buf);
            text_right(RX1 - 8, y, buf, SH_VALUE);
        }
        y += 6;
        break;
    }
    case K_ACTION:
        text_center(cx, y, "Press Enter", SH_VALUE);
        y += 16;
        break;
    }
    help_text(ix, y, n->help);
}

static void draw_status(const node_t *n) {
    pane(LX0, SY0, RX1, SY1);
    const char *h = depth ? "Up/Down move  Enter open  Esc back" : "Up/Down move  Enter open  Esc close";
    switch (n->kind) {
    case K_INT: h = "Left/Right adjust  Esc back"; break;
    case K_BOOL: case K_RADIO: h = "Left/Right/Enter change  Esc back"; break;
    case K_ACTION: h = "Enter do it  Esc close"; break;
    default: break;
    }
    /* a message takes the hint's place until the next key */
    if (status_msg[0]) text(LX0 + 6, SY0 + 4, status_msg, 0);
    else text(LX0 + 6, SY0 + 4, h, SH_DIM);
}

static void draw(void) {
    fb = (uint8_t *)frameplace;
    memcpy(fb, backdrop, sizeof(backdrop));
    draw_drips();

    /* the game's menu title: its plate, the big font */
    rotatesprite(320 << 15, 20 << 16, 65536, 0, 2038, -128, 0, 78, 0, 0, xdim - 1, ydim - 1);
    int th = 0;
    gMenuTextMgr.GetFontInfo(F_TITLE, NULL, NULL, &th);
    viewDrawText(F_TITLE, "SETTINGS", 160, 20 - th / 2, -128, 0, 1, false);

    /* where this page is, under the title: the levels above dim */
    if (depth) {
        int x = LX0 + 2;
        for (int i = 0; i <= depth; i++) {
            if (i) { text(x, CRUMB_Y, ">", SH_DIM); x += text_w(">") + 4; }
            text(x, CRUMB_Y, stack[i]->label, i == depth ? 0 : SH_DIM);
            x += text_w(stack[i]->label) + 4;
        }
    }

    const node_t *cur = stack[depth];
    const node_t *rows[MAX_ROWS];
    const int c = rows_of(cur, rows);
    int *sel = &sel_stack[depth], *top = &top_stack[depth];
    if (*sel >= c) *sel = c - 1;
    if (*sel < *top) *top = *sel;
    if (*sel >= *top + LIST_ROWS) *top = *sel - LIST_ROWS + 1;

    pane(LX0, PY0, LX1, PY1);
    char buf[16];
    for (int r = 0; r < LIST_ROWS && *top + r < c; r++) {
        const int i = *top + r;
        const node_t *n = rows[i];
        const int y = PY0 + 4 + r * ROW_H;
        const bool s = i == *sel;
        if (s) fill(LX0 + 3, y - 1, LX1 - 3, y + ROW_H - 1, c_sel);
        text(LX0 + 8, y, n->label, s ? pulse() : SH_TEXT);
        value_text(n, buf);
        text_right(LX1 - 6, y, buf, s ? 0 : SH_VALUE);
    }
    draw_right(rows[*sel]);
    draw_status(rows[*sel]);
}

/* ---- the session ---- */

/* Build scancodes */
#define K_UP 0xc8
#define K_DOWN 0xd0
#define K_LEFTK 0xcb
#define K_RIGHTK 0xcd
#define K_ENTER 0x1c
#define K_KPENTER 0x9c
#define K_SPACE 0x39
#define K_ESC 0x01
#define K_BKSP 0x0e
#define K_F12 0x58
#define K_PGUP 0xc9
#define K_PGDN 0xd1
#define K_HOME 0xc7
#define K_END 0xcf
#define K_Y 0x15
#define K_N 0x31

static void (*poll_fn)(void);

static void present(void) {
    display_present(true);
    frameplace = (intptr_t)display_backbuffer();
    tick++;
}

/* a line and (Y/N) over the screen, as the game asks its questions */
static bool confirm(const char *question) {
    for (;;) {
        draw();
        pane(40, 76, 280, 124);
        text_center(160, 88, question, 0);
        text_center(160, 102, "(Y/N)", pulse());
        present();
        poll_fn();
        const int k = settings_next_key();
        if (k == K_Y || k == K_ENTER || k == K_KPENTER) return true;
        if (k == K_N || k == K_ESC || k == K_F12) return false;
    }
}

static void adjust(const node_t *n, int dir) {
    const int v = node_get(n);
    if (n->kind == K_INT) {
        const int nv = clampi(v + dir, n->lo, n->hi);
        if (nv != v) node_set(n, nv);
    } else if (n->kind == K_BOOL) {
        node_set(n, !v);
    } else if (n->kind == K_RADIO) {
        const int span = n->hi - n->lo + 1;
        int nv = v;
        for (int k = 0; k < span; k++) {   /* the next value the board has */
            nv = n->lo + ((nv - n->lo + dir) % span + span) % span;
            if (!n->opt_ok || n->opt_ok(nv)) break;
        }
        if (nv != v) node_set(n, nv);
    }
}

static void handle_key(int k) {
    const node_t *cur = stack[depth];
    const node_t *rows[MAX_ROWS];
    const int c = rows_of(cur, rows);
    int *sel = &sel_stack[depth];
    const node_t *n = rows[*sel];
    status_msg[0] = 0;

    switch (k) {
    case K_F12:
        closing = true;
        break;
    case K_ESC:
    case K_BKSP:
        if (depth == 0) closing = true;
        else depth--;
        break;
    case K_UP: *sel = (*sel + c - 1) % c; break;
    case K_DOWN: *sel = (*sel + 1) % c; break;
    case K_PGUP: case K_HOME: *sel = 0; break;
    case K_PGDN: case K_END: *sel = c - 1; break;
    case K_LEFTK:
        if (n->kind == K_INT || n->kind == K_BOOL || n->kind == K_RADIO) adjust(n, -1);
        else if (depth > 0) depth--;
        break;
    case K_RIGHTK:
    case K_ENTER:
    case K_KPENTER:
    case K_SPACE:
        if (n->kind == K_SUB && depth + 1 < MAX_DEPTH) {
            stack[++depth] = n;
            sel_stack[depth] = top_stack[depth] = 0;
        } else if (n->kind == K_ACTION) {
            if (k != K_RIGHTK) n->run();
        } else if (n->kind != K_INT || k == K_RIGHTK) {
            adjust(n, +1);
        }
        break;
    default:
        break;
    }
}

extern "C" void frmenu_run(void (*poll)(void)) {
    poll_fn = poll;
    B = settings_board();
    for (int i = 0; i < COUNT(out_names); i++) out_names[i] = settings_out_name(i);
    closing = false;
    game_dirty = false;
    status_msg[0] = 0;
    depth = 0;
    stack[0] = &root;
    sel_stack[0] = top_stack[0] = 0;

    /* The game's palette without its tint or fade (a hit's red, a pickup's
     * flash, a fade in or out: curDAC) while the window is open: baseDAC,
     * the palette with the gamma. curDAC is put back on closing. */
    gSetDacRange(0, 256, baseDAC);
    const int gamma_before = gGamma;

    /* the picture shown, darkened, behind every frame of the window */
    const uint8_t *t = palookup[0] + (BACK_SHADE << 8);
    const uint8_t *shown = display_front();
    for (int i = 0; i < W * H; i++) backdrop[i] = t[shown[i]];
    c_edge = nearest(EDGE_RGB);
    c_edge_dk = nearest(EDGE_DK_RGB);
    c_sel = nearest(SEL_RGB);
    frameplace = (intptr_t)display_backbuffer();

    while (!closing) {
        draw();
        present();
        poll();
        for (int k; !closing && (k = settings_next_key()) >= 0;) handle_key(k);
    }
    if (game_dirty) {   /* nblood.cfg; frank.cfg is settings.c's */
        CONFIG_WriteSetup(0);
        printf("settings: the game's saved to nblood.cfg\n");
    }
    /* the game's palette as it was; a new gamma: the plain one, the game
     * tints it again from there */
    gSetDacRange(0, 256, gGamma == gamma_before ? curDAC : baseDAC);
}
