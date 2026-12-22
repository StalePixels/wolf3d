# wolf3d

A port of [id Software's Wolfenstein 3D](https://github.com/id-software/wolf3d) to the ZX Spectrum Next, as a NEX program built on the [gitinit2gameshit](https://github.com/StalePixels/gitinit2gameshit) framework. It requires core 3.03.03 and a 2 MB Next, and uses Layer 2 in 320x256 mode. At start it asks NextZXOS how much RAM the Next has (`sp_page_total`); on a Next with less than 2 MB it stops with `2MB RAM needed` on the loading screen.

It plays episode 1 of the v1.4 shareware release on medium difficulty: levels 1 to 9 and the secret level 10, with the enemies, weapons, items, doors, push walls and status bar. The game's AdLib music is converted for the three AY chips, and its digitized sounds, such as gunshots and shouts, play as samples.

These parts of the PC game are missing:

- the menu, and save and load
- the screens between levels and after a death
- the sounds that the PC game plays only on the AdLib or the PC speaker, such as picking up an item

A loading screen shows each start-up step, the file it reads, a progress bar, and any error.

## Controls

| Key | Joystick 1 | Does |
|---|---|---|
| Q, A | up, down | forward, back |
| O, P | left, right | turn |
| Z, X | | step left, right |
| CAPS SHIFT | | run |
| M | fire 1 | fire |
| SPACE | fire 2 | open a door, push a wall, use an elevator |
| 1-4 | | knife, pistol, machine gun, chain gun |

The joystick works when NextZXOS sets joystick 1 to Kempston 1 or MD 1. Any key or fire 1 leaves the title picture.

## Building

You need Git, Docker, Python 3, `curl`, `unzip` and `shasum`.

```
git clone https://github.com/StalePixels/wolf3d.git
cd wolf3d
make
```

`make` stops and names any tool that is missing. It then gets everything else it needs, before it compiles: the [gitinit2gameshit](https://github.com/StalePixels/gitinit2gameshit) framework and [id's source release](https://github.com/id-software/wolf3d) as submodules, the [z88dk](https://github.com/z88dk/z88dk) Docker image, and the game data.

`make` writes `build/debug/wolf3d.nex`. `make release` writes `build/release/wolf3d.nex` with zsdcc's deeper register search, which is slower to compile.

The game data is the v1.4 shareware release of Wolfenstein 3D, from [archive.org](https://archive.org/details/wolf3dsw). Its `.WL1` files go into `data/`. Other versions of the game have different files, and do not work.

The build makes two C files: [tools/gamepal.py](tools/gamepal.py) converts id's palette, [GAMEPAL.OBJ](https://github.com/id-software/wolf3d/blob/master/WOLFSRC/OBJ/GAMEPAL.OBJ), and [tools/sintab.py](tools/sintab.py) makes the sine table.

## Installing

Put `wolf3d.nex` in a folder on the SD card, with these files from `data/` next to it: `VSWAP.WL1`, `MAPHEAD.WL1`, `GAMEMAPS.WL1`, `VGAHEAD.WL1`, `VGADICT.WL1` and `VGAGRAPH.WL1`. The music comes from `AUDIOHED.WL1` and `AUDIOT.WL1` in the same folder. Without those two, the game has no music.

The program uses the framework's [fast file reads](https://github.com/StalePixels/gitinit2gameshit/blob/main/docs/file.md). When a file is in too many pieces on the card, the loading screen tells you to run `.DEFRAG` on it.

## Source

| Where | What |
|---|---|
| [src/wolf.h](src/wolf.h) | the memory plan, the shared state, the calls between main memory and the banks |
| [src/main.c](src/main.c), [src/state.c](src/state.c) | start-up, the title, the level and frame loop; the shared variables |
| [src/frame.c](src/frame.c) | the frame interrupt: the frame count and the music player |
| [src/ui.c](src/ui.c) | the loading screen and the error messages, on the ULA |
| [src/col.asm](src/col.asm) | the column loops: walls, sprites, the transparent fill |
| [src/snd.c](src/snd.c) | digitized sound by the framework's sample player |
| [src/mus.c](src/mus.c) | the music player: AY register changes from the frame interrupt |
| [src/load/](src/load/) | bank 18: VSWAP, maps, palette, tables, level set-up; the songs of AUDIOT.WL1 converted into AY register changes |
| [src/render/](src/render/) | bank 19: the ray cast and the sprites |
| [src/game/](src/game/) | bank 20: the player, doors and push walls, the enemies and their states |
| [src/hud/](src/hud/) | bank 21: the status bar, the weapon sprites, the title picture |

The ported parts of id's source are marked with the id function they come from.

## Credits and licence

Wolfenstein 3D is by id Software. The ported parts of id's source stay under id's terms, in the [README of id's source release](https://github.com/id-software/wolf3d/blob/master/README.rst). Everything else is under the MIT licence, in [LICENSE](LICENSE).
