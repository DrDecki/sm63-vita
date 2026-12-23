# Super Mario 63 Vita

A native PS Vita port of Super Mario 63, the Flash game by Runouw. It is based on [Super Mario 63 3DS](https://github.com/Rena-Studios/sm63_3ds) by Renalee5 and contains the whole game, including Luigi, the Level Designer and all five languages.

## Requirements

- A PS Vita or PS TV with HENkaku or Enso
- [VitaShell](https://github.com/TheOfficialFloW/VitaShell/releases)
- `libshacccg.suprx`, which you can install with [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D)

## Installation

Download `sm63.vpk` from the [releases](../../releases) and install it with VitaShell. The game data is inside the VPK.

Saves and settings are stored in `ux0:data/sm63`.

## Controls

| Button | Action |
| --- | --- |
| D-Pad or left stick | Move, tap twice to run |
| Up | Enter doors and paintings |
| Down | Dive, enter pipes |
| Cross, Circle | Jump |
| Square | Spin |
| L | Ground pound in the air, read signs and talk on the ground |
| R | FLUDD, hold it to charge the Rocket nozzle |
| Triangle | Switch nozzle |
| Right stick up, down | Zoom in and out |
| Start | Pause |

In menus, Cross confirms and Circle goes back. You can change the buttons in Options > Controls.

## Level Designer

It is in Extras and behind the 5 Star Coin door in the castle. You need 5 Star Coins on one of your save files to open it.

The editor works with touch. You can also move a pointer with the right stick and press Cross to tap. The left stick scrolls, L and R undo and redo, Triangle picks the arrow, Square the eraser, and Start plays the level.

Levels are saved in `ux0:data/sm63/levels`. To play a level from the PC or 3DS version, put its code in a `.txt` file in `ux0:data/sm63/import` and choose Import from SD, or scan its QR code with the back camera.

## Building

You need [VitaSDK](https://vitasdk.org) with vitaGL (built with `HAVE_SHADER_CACHE=1`), vitaShaRK and SceShaccCgExt, and Python 3 with Pillow and NumPy.

The sharper rooms, movies and credits are not in the repo. Draw them first with pycairo, lxml and SciPy installed:

```
git clone https://github.com/runouw/Super-Mario-63 ../Super-Mario-63
python3 tools/export_hires.py ../Super-Mario-63/Super_Mario_63_2010 . build-vita/hires 2
python3 tools/export_anim.py ../Super-Mario-63/Super_Mario_63_2010 . --hires build-vita/hires/film
python3 tools/export_anim.py ../Super-Mario-63/Super_Mario_63_2010 . --langs --hires build-vita/hires/film
python3 tools/export_menu.py --hires build-vita/hires ../Super-Mario-63/Super_Mario_63_2010 . credits_langs
```

If you skip this, the port uses the 3DS graphics with smoothed edges. Then build the VPK:

```
sh build.sh
```

The first build converts all graphics, which takes a while. Run `sh build.sh assets` to convert them again after changing something in `gfx` or `romfs`.

## Credits

- Runouw for Super Mario 63
- Renalee5 for the 3DS version
- simoncadieux18 for the icon
- Rinnegatamante for vitaGL and vitaShaRK
- bythos14 for SceShaccCgExt
- yifanlu for taiHEN
- Lachlan Tychsen-Smith for math-neon

## Licenses

The code is licensed under the [GPL 3.0](LICENSE), with the permission of Renalee5. This does not cover the graphics, music, sounds and characters, which belong to their owners.

The VPK contains these libraries, all of them unmodified:

| Library | License |
| --- | --- |
| [vitaGL](https://github.com/Rinnegatamante/vitaGL) | LGPL 3.0 |
| [vitaShaRK](https://github.com/Rinnegatamante/vitaShaRK) | LGPL 3.0 |
| [SceShaccCgExt](https://github.com/bythos14/SceShaccCgExt) | GPL 3.0 |
| [taiHEN](https://github.com/yifanlu/taiHEN) | MIT |
| [math-neon](https://github.com/Rinnegatamante/math-neon) | MIT |

The smoothing in `vita/tools/smooth.py` is based on [xBRZ](https://sourceforge.net/projects/xbrz/) by Zenju (GPL 3.0).

The port also uses stb_vorbis, zstd ([license](include/zstd/LICENSE)), miniz, quirc ([license](source/qr/LICENSE-quirc.txt)), the QR Code generator by Project Nayuki and the font M PLUS Rounded 1c ([license](vita/font/OFL.txt)).

Mario and all related characters belong to Nintendo. This is a free fan project and has nothing to do with Nintendo or Runouw.
