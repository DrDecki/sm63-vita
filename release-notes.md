The whole of Super Mario 63, except the level editor: all courses, Luigi, all 64 Shine Sprites and all 64 Star Coins, from the loading screen to the credits.

What's new since v0.13.0:
- A smaller game: tiles that are the same picture are kept once, and the pictures and atlases are packed with zstd.
- Shorter waits on Old 3DS / 2DS: the next room, the course behind a painting, the castle after a Shine, Luigi, the Rocket and Turbo nozzles and the movies are read ahead while you play.
- A HOME Menu icon drawn by simoncadieux18 (credited in Extras > Credits and in the end credits).
- A .cia to install with FBI, with its own banner (the original's logo) and the first notes of the title theme.
- Extras: the Sound Test and the Credits, as in the original.
- Scenery that moves: the castle's flags, the light on Peach's picture, 9-02's wave, 5-1's lava bubbles, the background of the last fight.
- The castle's grounds are darker with fewer Shines, as in the original.
- Sounds: the birds of the castle's grounds, the Goombas' steps, wet wood and grass under Mario's feet.
- Luigi is now reached as in the original, through the door in C-4 (32 Star Coins), not on the file select.
- The bottom screen only shows the controls.

Changes on purpose (not in the original):
- The loading screen: "Loading Game" and "Done Loading" are centred, the top line is red like the bottom one; the coin count stays on the left.
- D-Pad Up goes through the nozzles one way, D-Pad Down the other way.
- Safer saves: a save is written to a new file first, and the previous one is kept as fileX.bin.bak; if a save can't be read (the SD card pulled out while saving), the game reads the .bak.

Fixes from testing v0.13 and v1.0 on a 2DS:
- Goombas, Bob-ombs, Koopas and Shy Guys react to lava as in the original (squashed, blown up, into their shell and floating, knocked out), and don't walk on it.
- Diving: no dive flip while Down is held on the Circle Pad (on a keyboard the direction stays held through a dive).
- Nozzles found in the castle (C-2, C-10) no longer stay for good: as in the original, they last until you leave.
- K-1: its name shows on arrival; the grounds' way into it takes the nozzle away, as in the original.
- No more thin lines between the tiles of a room (seen on the castle's pink stairs and elsewhere).
- Silver Stars: drawn in front of everything (some were hidden by The Lava Wheel), counted in the HUD under the red coins, and the "Locate the 5 Silver Stars" signs show the stars still to find.
- Breakable blocks of stone, grey brick and blue brick (Lethal Lava Land, 8-3, Bowser's second castle, 9-08, M2-3); they were all wooden boxes.
- 8-6: the platform the Toad shows is blue. M3-1: the heart inside the blocks is hidden, as in the original.
- 4-10: the water of the big water block. The big water bottle only gives drops, without a burst of water.
- The camera doesn't move up or down while Mario is burnt, as in the original.
- Debug mode: no more doubled lines on the bottom screen.

Not in: the level editor.

Controls: Circle Pad to move (tap twice to run), Up on it for doors and paintings, Down on a pipe to go in, A/B jump, X spin, Down dive, R FLUDD (hold to charge the Rocket), L ground pound in the air, read a sign or talk to a Toad, close a message, D-Pad Up/Down change nozzle. Swinging Bowser: Left and Right, R throws him. In a cannon: Left/Right aim, R fires. On a Sling Star: X or R. On the loading screen: A or START skips. In the movies: START skips, L goes to the next message. START pauses. In the menus and on the save screens: Circle Pad or D-Pad to choose, A to confirm, B to go back.

Install, either:
- `sm63_3ds.3dsx`: copy it to `/3ds/` on your SD card and launch it from the Homebrew Launcher;
- `sm63_3ds.cia`: install it with FBI, it then has its own icon on the HOME Menu.

Music and sounds need `/3ds/dspfirm.cdc` (run DSP1 once if you don't have it); without it the game runs silent. Saves are in `/3ds/sm63_3ds/` (fileA.bin to fileD.bin, coin records in highscores.bin), the same for the .3dsx and the .cia; saves from earlier versions still work. If the game gets slow or pictures go missing after a long session, quit and start it again.
