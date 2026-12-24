<a href="https://github.com/rh1tech/frank-build"><img src=".github/replaced-by-frank-build.svg" alt="This repository is archived. frank-blood has been replaced by frank-build." width="100%"></a>

> [!IMPORTANT]
> **Blood now lives in [frank-build](https://github.com/rh1tech/frank-build).** One firmware runs Duke Nukem 3D, NAM, Shadow Warrior, Blood and Redneck Rampage, and all new work happens there.
>
> **[Download frank-build](https://github.com/rh1tech/frank-build/releases/latest)**
>
> An SD card made for this firmware works in frank-build as it is. For the Waveshare RP2350-PiZero, frank-build has no ready image yet: the last release here still works on it, or build frank-build with `./build.sh Z0`.

# frank-blood

Blood, Monolith's 1997 shooter, running on a single RP2350 with 8 MB of
PSRAM, on every [frank-sdk](https://github.com/rh1tech/frank-sdk) board with a
picture (the boards of [frank-idtech1](https://github.com/rh1tech/frank-idtech1)
and [frank-duke3d](https://github.com/rh1tech/frank-duke3d)): HDMI, VGA or
composite video, sound effects and FM music, and the game data on a microSD
card. It runs on the FRANK M2 (HDMI); it ran on the FRANK Core 2 before
frank-sdk; the other boards and outputs are built, not tried yet.

![Welcome screen](screenshots/welcome.png)
![In the game](screenshots/gameplay.png)

The game code is [NBlood](https://github.com/NBlood/NBlood), a
reverse-engineered Blood, in its Amiga flavour: BSzili's
[NBlood-Amiga](https://github.com/BSzili/NBlood-Amiga), which moved NBlood
from EDuke32 back onto Jonathon Fowler's
[JFBuild](https://github.com/jonof/jfbuild) and its classic software
renderer. That makes it small
enough for a microcontroller with 520 KB of SRAM and 8 MB of PSRAM.

- 320x200 8-bit software rendering, shown doubled on 640x480 at 60 Hz HDMI
- the whole game on one chip: core 0 runs the game and the renderer, core 1
  the HDMI output, the sound mixer and the music
- sound effects at 49.7 kHz on HDMI, the board's DAC (I2S), its codec's
  headphone jack or speaker, PWM or a DAC HAT, whichever the board has,
  switched in the settings while the game runs
- music played the way the DOS game did on an Adlib: Apogee's FM driver and
  General MIDI timbre bank on an emulated OPL2
- USB keyboard, mouse and gamepad on the board's USB host port (the gamepad
  in the game's classic or modern layout); PS/2 and NES pads where the board
  has the ports
- the settings (F12) in the look of the game's own menus
- a welcome screen at power-on, and clear error screens for a missing card,
  missing game data or a fatal game error
- single player only

## Speed

Measured on the FRANK Core 2 with sound and music on, playing the four
attract demos without the menu over them:

| Demo | Real time | Fixed-tick benchmark |
|---|---|---|
| E1M1 | ~105 fps | 80 fps |
| E3M2 | ~112 fps | 78 fps |
| E2M1 | ~101 fps | 77 fps |
| E1M5 | ~78 fps | 65 fps |

The fixed-tick column gives every drawn frame 1/30 s of game time, so each
run draws exactly the same frames; it is the number used to compare builds.
HDMI stays at 60 Hz either way. The M2 runs at about the same speed.

## Boards

| Board | `FRANK_BOARD` | Video |
|---|---|---|
| Murmulator 2.0 / FRANK M2 | `M2` | HDMI, VGA (HSTX or PIO), composite |
| Murmulator 1.x + Pico 2 | `M1` | HDMI, VGA (PIO) |
| FRANK Next rev A, rev B (the master chip) | `NA`, `NB` | HDMI |
| FRANK Z0 | `FZ` | HDMI |
| FRANK Nano | `FN` | HDMI |
| Waveshare RP2350-PiZero | `Z0` | HDMI |
| Olimex PICO-PC + Pico 2 with PSRAM | `PC` | HDMI, VGA (HSTX or PIO) |
| UKTailwind Pico Computer 3 | `TW` | HDMI |
| Adafruit Fruit Jam | `AF` | HDMI |
| Olimex RP2350pc | `OL` | HDMI |

The pins, clocks and PSRAM timing are frank-sdk's (`frank-sdk/boards`).

## Installing

1. Take the firmware for your board and output from the release:
   `<board>_frank-blood_<output>_<MHz>_A_BB.uf2` (`hdmi`, `dvi`, `vga`,
   `vgapio` or `composite`; 504 MHz overclocked, the UKTailwind 378; 378
   or 252 not). Hold BOOTSEL, plug
   the board in and copy the file to the RP2350 drive, or use
   `picotool load -f FILE.uf2`.
2. Put the Blood 1.21 data (the "One Unit Whole Blood" release, also part of
   Blood: Fresh Supply) into `/blood` on a FAT32 or exFAT card:

   ```
   /blood/BLOOD.INI       /blood/SURFACE.DAT
   /blood/BLOOD.RFF       /blood/VOXEL.DAT
   /blood/GUI.RFF         /blood/TILES000.ART ... TILES017.ART
   /blood/SOUNDS.RFF
   ```

   `TABLES.DAT` is read when it is there. The `BLOOD000.DEM`-`BLOOD003.DEM`
   demos play behind the main menu. The four v1.00 demos play as well,
   though under 1.21's rules they wander off their recorded path.
3. Power the board on.

No game data comes with this project. If you have the game installed,
`python3 tools/pack_data.py <game folder>` makes `build/blood-data.zip` with
just the files above, ready to unzip onto the card. Add `--extras` for the
demos and Cryptic Passage.

When something is wrong, the welcome screen turns into an error screen:

| Screen | When | What happens |
|---|---|---|
| NO SD CARD | no card in the slot | waits for one |
| NO GAME DATA | files missing from `/blood` | lists them, waits for a card that has them |
| GAME ERROR | the game stopped with a fatal error | shows its message; any key restarts |

![Error screens](screenshots/errors.png)

Quitting from the game's menu restarts the board.

### Options

An optional `/blood/frank.cfg` takes one `key=value` per line:

| Key | Meaning |
|---|---|
| `demomenu=0` | attract demos without the main menu over them |
| `ticks=4` | fixed game time per drawn frame (for benchmarks) |
| `mix=3` | sound: bit 0 effects, bit 1 music |
| `crc=1` | print a CRC of every drawn frame on the debug UART |
| `memlog=1` | log the heap, sound arena and resource cache every 10 s |

The game's own settings and saves go to `/blood` as well.

## Settings (F12)

F12 (or a gamepad's Select+Start) opens the settings over the paused game,
drawn in the look of the game's own menus (the title plate, the menu font,
the blood dripping from the top):

- **Sound**: the output (the board's DAC by default: the picture is plain
  DVI, which every monitor shows, until the sound goes to HDMI; Del held at
  power-on brings DVI back and the sound off HDMI; what the board has: HDMI, the I2S DAC, the codec's
  headphones, speaker or both, PWM, a DAC HAT), it switches at once; the
  board's volume; stereo, swapped or mono; the effects' and the music's
  volumes; 3D audio
- **Mouse**: mouse look, inverted look, the game's sensitivity, the board's
  scale, the Y axis inverted
- **Gamepad**: on or off, the game's classic or modern button layout, the
  sticks' dead zone
- **Game**: auto aim, always run, the weapon switch, the crosshair, the
  messages, the level stats, other players' weapons
- **Display**: gamma, the screen size, the detail, slope tilting, view
  bobbing and swaying, vsync (60 fps, no tearing), an fps counter; on
  composite the TV system (PAL or NTSC)
- **Restart**

On closing, what changed is saved: the game's settings to
`/blood/nblood.cfg`, the board's to `/blood/frank.cfg`.

![Settings](screenshots/settings.png)

## Building

You need the Pico SDK 2.2, the Arm GNU toolchain, CMake and Ninja, and
frank-sdk (`git submodule update --init`).

```sh
./build.sh [BOARD] [options]      # a board of the table (M2 by default):
                                  # build/<board>[-<options>]/<board>_frank-blood_<output>_<MHz>.uf2
./build.sh M2 -DFRANK_VIDEO_OUT=vga [-DFRANK_VGA_BACKEND=pio]   # VGA (M1: pio only)
./build.sh M2 -DFRANK_HDMI_BACKEND=murm   # plain DVI for older DVI monitors (no HDMI sound)
./build.sh M2 -DFRANK_VIDEO_OUT=composite                       # composite (M2, 504 MHz)
./build.sh M2 -DBLOOD_OVERCLOCK=OFF # 378 MHz instead of 504 (252 for PIO HDMI)
./build.sh Z0 -DFRANK_HDMI_BACKEND=murm -DBLOOD_MHZ=378   # another clock: 252, 378 or 504
./build.sh M2 -DFRANK_CONSOLE=uart  # bench: the console on the probe's UART (build/m2-uart)
tools/flash.sh [build dir]  # "~BOOT~" on the console, then picotool (no button)
tools/build_matrix.sh       # every release variant (tools/release_matrix.sh)
./release.sh [A.BB] [--publish]   # all of them into release/ (+ a GitHub release)
```

`version.txt` holds the version; `release.sh` asks for the next one and
updates it. After cloning, run `tools/install-hooks.sh` once: the hooks
(`.githooks`) refuse commits whose message or identity credits an AI tool,
and AI-tool files and the game's data; CI runs the same check
(`tools/check-attribution.sh`) on every push.

The native USB port is the keyboard/mouse/gamepad host where it is the only
one (M1, M2, PC: no console, the UART's pins are the PS/2 mouse's; NA, NB,
TW, OL: the console on the UART); on Z0, FN, FZ and AF the console is the
native port and the host PIO-USB. The console (115200 on a UART) takes
commands while the game runs: `help` lists them (frame rate, memory, sound,
the output, microSD checks, key presses and more), and frank-sdk's
`~C cmd~` too. DEV.md covers the memory map, the benchmark, profiling
and the Mac build of the game used as a reference.

## Credits

Blood
- **[Monolith Productions](https://www.lith.com)**: Blood (1997)
- **Ken Silverman**: the [Build engine](http://advsys.net/ken/build.htm)

The game code
- **Alexey "Nuke.YKT" Khokholov** and the NBlood contributors:
  [NBlood](https://github.com/NBlood/NBlood), the reverse-engineered Blood,
  and [Blood-RE](https://github.com/NBlood/Blood-RE)
- **The [EDuke32](https://www.eduke32.com) team**: the engine work NBlood
  started from
- **Szilárd "BSzili" Biró**: [NBlood-Amiga](https://github.com/BSzili/NBlood-Amiga),
  NBlood on [JFBuild](https://github.com/BSzili/jfbuild/tree/amiga)
- **Jonathon Fowler**: [JFBuild](https://github.com/jonof/jfbuild),
  [JFAudioLib](https://github.com/jonof/jfaudiolib),
  [JFMACT](https://github.com/jonof/jfmact)
- **James R. Dose / Apogee Software**: the Apogee Sound System and the AL_MIDI
  FM driver with its General MIDI timbre bank, here by way of
  [Chocolate Blood](https://github.com/NBlood/chocolate-blood)
- **Greg Kennedy**: [libsmacker](https://github.com/greg-kennedy/libsmacker)

Libraries and drivers
- **Mitsutaka Okazaki**: [emu8950](https://github.com/digital-sound-antiques/emu8950),
  the OPL emulator; **Graham Sanderson**: its RP2040 version, from
  [rp2040-doom](https://github.com/kilograham/rp2040-doom)
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the board code (clocks,
  PSRAM, the console, recovery, HDMI/VGA/composite and HDMI's sound, I2S,
  PWM, the microSD, USB and PS/2 input); its own credits are in its README
  and `docs/provenance.md`

RP2350 port
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech): the
  port to RP2350, the board support (from
  [frank-amiga](https://github.com/rh1tech/frank-amiga)), the boot shell
  (from [frank-quake2](https://github.com/rh1tech/frank-quake2)), the sound
  and music drivers and the speed work. Sister port:
  [frank-duke3d](https://github.com/rh1tech/frank-duke3d).

## License

frank-blood is released under the GNU General Public License, version 2
(see `LICENSE`). The Blood code from NBlood is GPL-2.0 only, which sets the
licence of the whole.

- The project's own code (`src/`, `tools/`, the build files) is
  Copyright (c) 2026 Mikhail Matveev ([rh1.tech](https://rh1.tech)),
  GPL-2.0-or-later.
- The Build engine is covered by Ken Silverman's licence
  (`third_party/nblood-amiga/jfbuild/buildlic.txt`), which allows
  non-commercial use only.
- frank-sdk is MIT (its third-party code keeps its own licences, listed in
  its LICENSE).
- The other parts keep the licences in their headers: GPL-2.0-or-later
  (JFAudioLib, JFMACT, AL_MIDI), LGPL-2.1 (libsmacker), MIT (emu8950).

Blood and its data belong to their owners. Nothing from the game is
included; you need your own copy.
