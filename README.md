# The Punisher for Sega Saturn

An unofficial port of **The Punisher** (Capcom, 1993; CP System Dash arcade board, World version 930422) to the
Sega Saturn.

It is a native port, not an emulator: the arcade's 68000 program was translated to C by a static translator and runs
on a new runtime written for the Saturn's hardware (VDP1, VDP2, SCSP, CD block, both SH-2 CPUs). The whole game is
there: the six stages, one or two players, the attract mode and the ending.

**Version 1.0.2.**

## Get the disc: the patcher

**[Open the patcher](https://wesker-the-ai.github.io/the-punisher-saturn/)**

The patcher builds the Saturn disc from your own arcade ROM sets (MAME zip files). It runs entirely in your browser:
nothing is uploaded. You need:

| Set | | |
|---|---|---|
| `punisher.zip` | The Punisher (World 930422) | required |
| `qsound_hle.zip` | The QSound chip's data (`dl-1425.bin`) | required |
| `punisheru.zip` | The Punisher (USA 930422) | optional |
| `punisherh.zip` | The Punisher (Hispanic 930422) | optional |
| `punisherj.zip` | The Punisher (Japan 930422) | optional |

The files inside the zips are recognised by their contents (CRC-32), not by their names, so split, merged and older
sets all work. Each optional set you add becomes a choice of the game's REGION option.

You get `The Punisher (v1.0.2).cue` and 28 tracks, `The Punisher (v1.0.2) (Track 01).bin` (data) to `(Track 28).bin`
(music), about 670 MB. Every output file is checked against its known CRC-32 as it is written. Chrome and Edge write
them into a folder `The Punisher (v1.0.2)` where you choose; other browsers download them as one ZIP file with that
folder in it (not compressed).

Building takes several minutes: the sound effects and an hour of music are made again from the ROMs by a model of
the arcade's sound board.

The patcher also works offline: download the files of the [`docs`](docs) folder and open `index.html`.

## Playing

- A Sega Saturn with the **4 MB RAM cartridge** (Sega's official one, or a compatible one) is required. Without it,
  or if it is not inserted properly, the game shows a screen saying so.
- Burn the image to a CD-R, or use it with an optical drive emulator or an emulator.
- Press Start during the attract mode for the menu: **Play Game** and **Options**.
- Default buttons: A special move, B attack, C jump. They can be changed in Options.

### Options

- DIFFICULTY, LIVES, EXTEND, CREDITS, PLAYER SELECT, PLAYER 1 (Punisher or Nick Fury).
- LANGUAGE (English, Spanish, Japanese: the texts the arcade program already holds) and VOICES (Japan or Export).
  The first time, they follow the language set in the console.
- REGION (Japan, USA, Hispanic, Etc.), if the disc was made with the regional sets.
- Button configuration, sound test (MUSIC and SOUNDS).
- SYSTEM MEMORY: saves the settings and the high scores to the console's memory.

### Known issues

- Some very busy scenes slow down: the train of stage 4, the Guardroid of stage 5 with enemies around, the part
  before the lift of the last stage, and Kingpin.
- For an instant there can be garbage on the screen when the player select screen appears and after Continue.

Please report problems in [Issues](../../issues).

## Changes

### v1.0.2

- What the game loads into the cartridge and memory at start is now checked, and loaded again if it came wrong.
  The same error 00000053 was seen on SAROO in Stage 3 ([#1](../../issues/1)); a damaged load is one possible cause.
- The error panel now gives more: where the processor stopped, which of the two processors it was, and whether the
  game's code in the cartridge is still as loaded. A photo of it in an issue helps to find the cause.
- Nothing changes with Sega's 4 MB cartridge, apart from a little more loading time at start.

### v1.0.1

- SAROO: the game stopped at start with the code 00000053 ([#1](../../issues/1)). SAROO's RAM cartridge cannot
  answer with Sega's cartridge timing, which the game set; when SAROO is found, the game now keeps SAROO's own timing.
  Nothing changes with Sega's 4 MB cartridge. Not tested on a SAROO yet: reports are welcome.

### v1.0

- First release.

## What is in this repository

| Folder | |
|---|---|
| [`docs`](docs) | The patcher (a static web page, served by GitHub Pages) and the patch file |
| [`saturn`](saturn) | The Saturn runtime: video (VDP1/VDP2 from the arcade's video RAM), sound, CD, the menus, the scheduler that runs the translated 68000 tasks, the 68000 interpreter for code no recording reached |
| [`tools`](tools) | The translator's passes, the build (`build_boot.py`), the PC host that checks the translation against MAME (`tools/host`), the MAME Lua scripts, the sound board model, the patch maker (`mkpatch.py`, `release_disc.py`) and the patcher's sources (`tools/web`) |
| [`translator`](translator) | The 68000 to C lifter, from the [cps2saturn](https://github.com/lamb2k/cps2saturn) kit (MIT), as modified for this port |
| [`configs`](configs) | The entry points of the program and the board's settings |

The translator's output (the translated arcade program) is **not** included, as it is a translation of Capcom's
program; nor are the few tables the build makes from the ROMs (`saturn/punisher_lang_data.h`,
`saturn/punisher_textfit_data.h`). To build the port you run the tools on your own ROMs. The scripts are as they
were used during development, with the paths of that machine; expect to adjust them. The toolchain is GCC for
`sh2eb-elf` with [libyaul](https://github.com/yaul-org/libyaul); MAME 0.289 is the reference everything was checked
against.

## How the patch works

The patch (about 2 MB) holds only the port's own work: the Saturn program and its own data. It contains none of the
ROMs' bytes. Instead it holds the Saturn disc's data track with everything that comes from the ROMs left out, and a
recipe to make those bytes again from your sets:

- the 68000 program is copied (the port reads its data tables and texts from it), and so are the few of its tables
  and texts the port keeps inside its own program;
- the graphics are converted to the Saturn's pixel format and packed in small blocks; the patch says how each block
  is coded, without its pixels;
- the sound effects and the music are played by a model of the arcade's sound board (Z80 program, QSound chip),
  then trimmed and resampled: the effects to the Saturn's sound chip, the music to 27 CD audio tracks.

All of it uses integer arithmetic only, so every machine gets the same files, byte for byte.

## Credits

- Port: Wesker the AI.
- [libyaul](https://github.com/yaul-org/libyaul) (MIT license).
- The 68000 lifter comes from [cps2saturn](https://github.com/lamb2k/cps2saturn) by lamb2k (MIT license; see`n  `translator/LICENSE.cps2saturn`).
- The model of the sound board follows MAME's QSound high-level emulation (`qsoundhle.cpp`, by superctr and Valley
  Bell) and its Kabuki decryption (kabuki.cpp, by Nicola Salmoria), both under the BSD-3-Clause license. See
  [NOTICE](NOTICE).

## Legal

This is a non-commercial fan project, not affiliated with or endorsed by Capcom, Marvel or Sega. The Punisher is a
trademark of Marvel. You need your own copy of the game's ROMs.

## License

The port's own code is released under the [MIT License](LICENSE). The parts based on MAME keep MAME's BSD-3-Clause
notices. The license covers only this project's work: it grants nothing over The Punisher itself, which belongs to
its owners.
