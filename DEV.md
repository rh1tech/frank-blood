# Developing frank-blood

The bench is frank-amiga's: see `/Volumes/1TB/Repositories/frank-amiga/DEV.md`
for the probes, consoles, captures and debugging. Bench facts are in
`tools/bench.conf`. This file covers what is specific to the game.

## frank-sdk

Since 2026-12-01 the board code is frank-sdk's (the `frank-sdk` submodule),
as frank-duke3d's: its constructor sets the clocks, the flash timing and
PSRAM up and zeroes `.psram_bss` before `main` (the old `frank_preinit`);
its console protocol (`~BOOT~`, `~RST~`, `~C cmd~`), recovery and watchdog
(fed by `frank_service` and every file read); its video (`display.c`: the
row callback returns the SRAM frame buffers' rows), sound (`driver_frank.c`:
one output at a time, switched on core 0; MultiVoc and the OPL mixed on core
1 in short steps, for VGA over HSTX), microSD and input (`frlayer.c`: keys,
the mouse, the pad as SDL's game controller for jfmact). The heap is
frank-sdk's dlmalloc, all in PSRAM (`FRANK_SRAM_SMALL=0`): `main.c`'s
`frank_heap_free()` (the largest block, found by halving) replaces
`mallinfo` in `blood.cpp`'s PreloadCache, and `resource.cpp` prints
frank-sdk's heap report when an allocation fails. frank-duke3d's `DEV.md`
has the details of each.

## Memory map

| Where | What |
|---|---|
| SRAM (512 KB) | two 320x200 frame buffers (`display.c`); the renderer (`engine.c`, `a-c.c`); core 1's audio code (MultiVoc, MIDI, AL_MIDI, emu8950); hot game code (`actor`, `sectorfx`, `gameutil`, `seq`, `fx`); libc `mem*`; a few per-tick arrays (`.sram_hot`); the 16 KB NORMAL shade table (`main.c`'s pool, `frank_sram_alloc`); frank-sdk's sound ring and video lines; core 0's 32 KB stack at 0x20078000, core 1's 3 KB. About 40 KB stays free on the M2 (HDMI). |
| PSRAM (8 MB, 0x11000000) | the game's zero-initialised data (`.psram_bss`, ~2.5 MB), then frank-sdk's heap: tile cache 2.5 MB (`tile.cpp`), sound arena 1.5 MB (`sound_arena.c`), resources. |

All of this is set in `memmap_blood.ld` (frank-sdk's symbols).

## Cores

- **Core 0:** the game, the input, the I2S interrupt.
- **Core 1:** the scanout's interrupts (frank-sdk's). In `frank_video_run`'s idle loop it mixes the effects (MultiVoc) and renders the music (emu8950) at 49,716 Hz into frank-sdk's ring (I2S as it is, HDMI stepped to 44.1 kHz), and the boot shell's drips once a frame.

## Boards

frank-idtech1's set (`CMakeLists.txt`, `tools/release_matrix.sh`), as
frank-duke3d: `M1`, `M2` (the default), `NA`, `NB`, `FZ`, `FN`, `Z0`, `PC`,
`TW`, `AF`, `OL`; HDMI on each, VGA on M1, M2 and PC, composite on M2;
overclocked (`BLOOD_OVERCLOCK`, 504 MHz) or not. The bench's M2 has its
probe (UART0 and SWD) in `bench.conf`'s `MASTER_PROBE`; the bench build is
`./build.sh M2 -DFRANK_CONSOLE=uart` (`build/m2-uart`, `tools/flash.sh`'s
default). Run on hardware: M2 with HDMI.

## The welcome screen

Two parts. Until the game has loaded its palette, tiles and fonts the shell
shows only the boot log (`shell.c`; an error in a red bar over it, its hint
at the bottom: no card, missing data, a fatal error): the game's art is on
the card and not read yet. From `blood.cpp`'s
`viewInit` on, `src/game/frwelcome.cpp` draws it in the game's art: the
loading screen (`kLoadScreen`), the title plate 2038 with BLOOD in the big
font, the version, the log and the board in the small font. It calls the
engine's `setgamemode` for 320x200 itself (the game's own call later finds
it set), shows the game's palette from `baseDAC` (made with `scrSetGamma`
first: until the game sets its mode it is zero, and the faded copy is
black), and while it is up the game's own frames are not shown (`showframe`
returns: the game shows black ones while it sets up) and its palette
changes are held. It stays 6 s (`frank_welcome_hold`, before the logos),
then the game's next frame takes the screen.

## The settings menu (F12)

`src/game/frmenu.cpp` (the window, in the game library: the game's art and
settings) and `src/settings.c` (the board's settings, `frank.cfg`, the
keys), as frank-duke3d's `frmenu.c`, drawn with Blood's pieces: the title
plate 2038 with the big font (1), the rows in the options menus' font (3),
the selected row's shade pulsing as the game's (`32 - clock & 63`), the
slider 2204/2028, the BDRIP animation (a `CGameMenuItemQAV` of our own,
played on the window's clock with `totalclock` put back after each frame),
the game picture darkened through `palookup[0]`. While it is open the
palette is `baseDAC` (the game's with the gamma, without a hit's tint or a
fade); `curDAC` comes back on closing (`baseDAC` after a gamma change). The
game's settings are set as the game's own menu setters set them, and saved
with `CONFIG_WriteSetup(0)`.

## Pitfalls found the hard way

- **PSRAM after another firmware:** the chip keeps QPI mode across a reset that does not cycle power. `psram_init` therefore first exits QPI and resets the chip (`psram_reset_to_spi`), and every software restart (`frank_reboot`) does the same. A chip left in QPI garbles the boot ROM's flash probe, which caused the "stuck in the boot ROM after a soft reset" hangs.

- **Per-core preinit:** SDK 2.2 runs plain `.preinit_array` entries on core 1 too (frank-sdk's constructor handles it now).
- **Locks:** the mixer's spinlocks must not mask interrupts (`spin_lock_unsafe_*`), or the scanout dies.
- **Flash speed:** flash runs at 100.8 MHz (/5) with QMI RXDELAY 3. Delays 2-4 read correctly; 1 does not. The old divisor-based rule (6) fails, and it also broke booting after a *soft* reset, because the timing survives the reset while clk_sys drops back. Check any change with `flashcrc` and with a SWD `reset run` boot.
- **SD speed:** the SD card runs at 31.5 MHz SPI (CRC-checked with `sdcrc`).
- **Card config:** `nblood.cfg`'s CacheSize is ignored on the board.
- **Recovering a wedged master:** `openocd ... -c "set RESCUE 1" -f target/rp2350.cfg -c init -c exit`, then flash again.

## Mac reference build

```sh
cd third_party/nblood-amiga
make PLATFORM=DARWIN NB_SMALL=1 NETCODE=0 WITHOUT_GTK=1 USE_POLYMOST=0 USE_OPENGL=0 USE_ASM=0
```

Run it headless, from a directory holding the data. Turn sound off in `nblood.cfg` (`FXDevice = -1`, `MusicDevice = -1`); a windowed run triggers macOS permission prompts.

```sh
FRANK_HEADLESS=1 FRANK_TICKS=4 FRANK_CRC=1 FRANK_DEMOMENU=0 FRANK_QUIT_AT=2600 ./nblood
```

Other variables:

| variable | does |
|---|---|
| `FRANK_DUMP=<dir>`, `FRANK_DUMP_EVERY=n` | write PPM frames |
| `FRANK_KEYS=frame:scancode:1\|0,...` | scripted keys |

A crash prints a backtrace instead of opening the crash reporter.

## Benchmark

```sh
tools/demo_bench.sh 330 log.txt
```

The script resets the master and prints each attract demo's fps and its microSD time. With `ticks=4` in `frank.cfg`, every pass renders exactly the same frames, so compare second-pass numbers; the first pass includes cache warm-up.

Profiling:
- `PROBE=E6616407E335BB29 SWD_KHZ=1000 python3 tools/profile.py <elf> 2500 0` samples core 0's PC without halting.
- `tools/sample_lr.py <elf> <function>` finds a function's callers.
