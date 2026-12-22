# Super Mario 63 3DS

A native Nintendo 3DS port of Runouw's Super Mario 63, built from the game's original Flash source. Runs on all 3DS and 2DS models.

## Features

- The full story, from the intro to the end credits
- All courses, mini-courses and secret levels, and Bowser's three fights
- Luigi as a playable character
- All 64 Shine Sprites and 64 Star Coins
- Original music and sound effects
- Four save files

## Planned

- Level editor
- Multiplayer
- Bottom screen features

## Installation

Download the latest release from the [Releases](../../releases) page, then either:

- install `sm63_3ds.cia` with FBI, or
- copy `sm63_3ds.3dsx` to `/3ds/` on your SD card and launch it from the Homebrew Launcher.

To install the latest `.cia` straight from the console, scan this QR code in FBI (Remote Install > Scan QR Code):

<img src="meta/qr_cia.png" alt="QR code for the latest sm63_3ds.cia" width="200">

Audio requires a DSP firmware dump at `/3ds/dspfirm.cdc` (run DSP1 once). Saves are stored in `/3ds/sm63_3ds/`.

## Controls

| Button | Action |
| --- | --- |
| Circle Pad | Move (tap twice to run), Up to enter doors and paintings, Down to enter pipes |
| A / B | Jump |
| Down | Dive |
| X | Spin |
| L | Ground pound (in the air), read signs and talk (on the ground) |
| R | FLUDD (hold to charge the Rocket nozzle) |
| D-Pad Up / Down | Switch nozzle |
| START | Pause |

## Bug reports

Found a bug, or something that doesn't play like the original? Open an issue on the [Issues](../../issues) page, with your console, the version shown on the bottom screen, where it happened and a photo if you can.

## Building

Requires devkitPro (`3ds-dev`) and Python 3. Run `make`. The assets were converted from [Runouw's source release](https://github.com/runouw/Super-Mario-63) with the scripts in `tools/`. `tools/export_hires.py` draws the rooms and backgrounds at a higher resolution, for ports to other machines.

## Credits

- Super Mario 63 by Runouw
- 3DS port by Renalee5
- HOME Menu icon by simoncadieux18
- stb_vorbis (public domain), zstd (BSD), miniz tinfl (MIT), quirc (ISC), QR Code generator by Project Nayuki (MIT)

Mario and all related characters belong to Nintendo. This is a non-commercial fan project, not affiliated with Nintendo or Runouw.
