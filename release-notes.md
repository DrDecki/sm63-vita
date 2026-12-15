Fixes for v1.0.0.

- Bowser's second fight (8-E5-4): the game could stop on arrival, with Mario standing and no message from Bowser, when the console was short of memory. The message now goes on even if its picture couldn't be loaded, the last room's objects are let go before the fight's pictures are loaded, and those are tried again once the room is in. The same safety holds for Kamek and the Clown Car.
- Bowser's fireballs have the original's colours: orange for the ground breath and the air breath's straight shots, purple for the bouncing and aimed ones.
- Goombas, Bob-ombs, Koopas, Shy Guys, Bullies and penguins turn back at water as in the original; Goombas and Bob-ombs are knocked out in it, Shy Guys squashed, Koopas go into their shell and float (the underwater ones only slow down).
- The debug teleport and Save & Exit let go of more pictures kept from room to room (the traps', Bowser's, the nozzles', the files read ahead), so a long play leaves fewer holes in memory.
- Mario no longer gets stuck in the ground pound (only an enemy's hit or leaving the level got him out) when he pounds again right as the last one ends, as can happen after bouncing off a breakable box: the move starts over, as in the original. A pound under water no longer breaks boxes, unless Mario has the metal cap.
- The camera no longer slips down and shows what is under the lava just before walking out of a room by its side (5-2 to 5-4 and back, among others), nor under the ground at the left end of 4-1.
- C-13 no longer shows a thin line of red under the floor.
- 8-E5-1 and 8-E5-3 have the original's checkpoints: in 8-E5-3, a lost life no longer brings Mario back in the air over the way down to 8-E5-2.
- An icy slope no longer ends Mario's pose with a Shine (he could then be hit by an enemy during it, in 7-6).
- A nozzle taken away on coming into a room (Bowser's first fight, among others) no longer shows on Mario's back for one frame.
- The tutorial's first area no longer leads to Bowser's world when walking to the left: that way out never works in the original.
- Debug mode: the bottom screen shows how long the last nozzle change took to load, to measure the small stop some see when switching nozzles.

Controls: Circle Pad to move (tap twice to run), Up on it for doors and paintings, Down on a pipe to go in, A/B jump, X spin, Down dive, R FLUDD (hold to charge the Rocket), L ground pound in the air, read a sign or talk to a Toad, close a message, D-Pad Up/Down change nozzle. Swinging Bowser: Left and Right, R throws him. In a cannon: Left/Right aim, R fires. On a Sling Star: X or R. On the loading screen: A or START skips. In the movies: START skips, L goes to the next message. START pauses. In the menus and on the save screens: Circle Pad or D-Pad to choose, A to confirm, B to go back.

Install, either:
- `sm63_3ds.3dsx`: copy it to `/3ds/` on your SD card and launch it from the Homebrew Launcher;
- `sm63_3ds.cia`: install it with FBI, it then has its own icon on the HOME Menu.

Music and sounds need `/3ds/dspfirm.cdc` (run DSP1 once if you don't have it); without it the game runs silent. Saves are in `/3ds/sm63_3ds/` (fileA.bin to fileD.bin, coin records in highscores.bin), the same for the .3dsx and the .cia; saves from earlier versions still work. If the game gets slow or pictures go missing after a long session, quit and start it again.
