# Super Mario 63 3DS

Super Mario 63 on your 3DS. Not an emulator: Runouw's Flash classic rebuilt from its original source, so it plays the way you remember it, quirks and all.

The whole game is here, from the intro to the end credits: every course, the castle and its secrets, Bowser's three fights, Luigi, and all 64 Shine Sprites and 64 Star Coins. Only the level editor didn't make the trip.

It runs on every 3DS and 2DS, old or New. Most of the testing happened on an Old 2DS, so if it's fine there, it's fine anywhere.

## Installing

Grab the latest version from the [Releases](../../releases) page. You can pick either file:

- **sm63_3ds.cia**: install it with FBI and the game gets its own icon on the HOME Menu.
- **sm63_3ds.3dsx**: drop it in `/3ds/` on your SD card and launch it from the Homebrew Launcher.

For music and sound, your console needs `/3ds/dspfirm.cdc`. If you've never done it, run DSP1 once. Without it, the game works but stays silent.

Your saves live in `/3ds/sm63_3ds/` on the SD card, whichever version you use.

## Controls

- **Circle Pad**: walk, tap twice to run. Up to go through a door or into a painting, Down to go down a pipe.
- **A / B**: jump. Time it right on landing for double and triple jumps.
- **Down**: dive. **X**: spin.
- **L**: ground pound in the air, read signs and talk to Toads on the ground.
- **R**: spray FLUDD (hold it to charge the Rocket). **D-Pad Up / Down**: switch nozzles.
- **START**: pause.

## Building it yourself

Install devkitPro's `3ds-dev` and Python 3, then run `make`. The game's pictures and sounds were converted from [Runouw's source release](https://github.com/runouw/Super-Mario-63) with the scripts in `tools/`.

## Credits

Super Mario 63 was made by Runouw, who released its source code in 2020.

Mario and everything related belong to Nintendo. This is a free fan project, not affiliated with Nintendo or Runouw.

3DS port by Renalee5. HOME Menu icon drawn by simoncadieux18.

Uses stb_vorbis (Sean Barrett, public domain), zstd (Meta Platforms, BSD license) and miniz's tinfl (MIT license).
