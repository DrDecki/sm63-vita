# The .cia

`make cia` builds `sm63_3ds.cia`, to install with FBI. It is the same game as the .3dsx.
It also has its own HOME Menu icon, with a banner and a short sound.

- `../icon.png`: the icon (48x48, Mario with FLUDD, drawn by simoncadieux18), the same as the .3dsx's.
- `banner.png`: the HOME Menu banner (256x128): the original's logo alone (its coloured letters and their wooden sides, drawn in 2D), from the title movie's picture, on a transparent background.
- `banner.wav`: the sound played when the icon is picked. It is the first 2.5 seconds of the title theme (`romfs/music/titlescreentheme.ogg`), ending on the note at 2 s, fading out; the next note (2.5 s) is left out.
- `cia.rsf`: makerom's settings:
  - title ID `000400000F636300` (unique ID 0xF6363), product code CTR-H-SM63;
  - 64 MB on Old 3DS / 2DS, 124 MB, 804 MHz and the L2 cache on New 3DS.

The version comes from `APP_VERSION` in the Makefile, which also shows on the title screen.

## Tools

Two tools are not part of devkitPro: makerom (https://github.com/3DSGuy/Project_CTR/releases) and bannertool (https://github.com/Epicpkmn11/bannertool/releases, the file `linux-x86_64/bannertool` from its zip). Both must be on the PATH. The CI ("CIA" step) downloads them and adds `sm63_3ds.cia` to the artifact and to the release.

## The banner and 3D

bannertool makes a flat banner from the picture. On the HOME Menu, it shows as a picture, also with the 3D slider up. A real 3D banner needs a model made with dedicated tools (CGFX). That is possible later, but not needed to install the game.
