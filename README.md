# PokeDaisy for the Anbernic RG35XX (original model)

**An unofficial port of [PokeDaisy](https://gitlab.com/pokedaisy/pokedaisy) to the Anbernic RG35XX running
[MiaUI](https://github.com/miaui-cfw/MiaUI-GPU-RG35XX).**

**Based on PokeDaisy by Lidor Itzhari - https://pokedaisy.com**

PokeDaisy plays Pokémon games and ROM hacks with a live companion that reads the game as you play: your party, bag, map,
battle matchups and a guide. On the RG35XX's single screen, the companion opens over the game.

This port runs PokeDaisy's two libretro cores in MiaUI's own player, so sleep, save states and the in-game menu are
MiaUI's. It appears as a separate emulator, with its own folders and saves, and replaces nothing.

> [!IMPORTANT]
> There are no games in this repository, and no links to any. Finding your own copies is up to you.
>
> This port isn't made or supported by PokeDaisy's or MiaUI's developers. Please report problems with it here, not to them.

## Status
Made and tested on MiaUI 3.0.2, the only system it has been tried on.

| Games | Notes |
| ----- | ----- |
| FireRed | The most tested: walking, menus, battles, saving, sleep. |
| Emerald, Heart and Soul 2.0.6 | Played for a while, including saving. |
| Crystal | Played for a while: walking, menus, battles, the clock, sleep. |
| Other Game Boy and Game Boy Color games | Wario Land 3 starts and runs. Others are untested. |
| Other GBA games PokeDaisy supports | Not tested. |

At MiaUI's normal game speed, walking around with EXPAND (the wider view of the map) takes the core about 7 ms a frame at
1x and 10 ms at 2x, out of the 16.5 ms available. Crystal takes about 6 ms at 1x and 12 ms at 3x. The game can hitch briefly the first time it does something new.

### What doesn't work
- **Achievements**: MiaUI doesn't know PokeDaisy's folders yet, so it finds none for them.
- **Fast-forward from PokeDaisy's quick menu**: the button isn't shown. MiaUI's own fast-forward works.
- PokeDaisy's own save states, rewind and shaders: use MiaUI's save states and screen settings instead.

## Installation
1. Download the zip from [Releases](https://github.com/arklese1zure/pokedaisy-rg35xx/releases), or [build it](#building)
   yourself. Copy `PDGBA.pak` and `PDGBC.pak` to `Emus` on the SD card (`/userdata/Emus`).
2. In `Roms`, make the folders `PokeDaisy GBA (PDGBA)` and `PokeDaisy GBC (PDGBC)`. You can change the names, but keep the
   part in brackets.
3. Put your GBA games in the first folder, and your Game Boy and Game Boy Color games in the second.

Saves are kept in `Saves/PDGBA` and `Saves/PDGBC`. To carry on from another emulator, **copy** its save there, don't move it.

> [!WARNING]
> A MiaUI save state also contains the game's own save from that moment. Loading or resuming an old state brings the old
> save back.

If a GBA game misbehaves, put an empty file named `use-mgba` in `PDGBA.pak`. GBA games then run on mGBA, which is slower but
better tested than the default, armGBA.

## Controls
| Button | Action |
|---|---|
| X | Open or close the companion |
| Y | Quick menu |
| Everything else | As in the game |

You can change these in MiaUI's in-game menu.

## Building
You need Linux, Git and Podman or Docker. Only rootless Podman has been tested. The container uses the public Batocera
RG35XX SDK, as MiaUI's own ports do.

    podman build -t miaui-toolchain .
    ./build.sh

With Docker, use `docker build` in the first command. The script uses Podman if it's installed, and Docker otherwise.

The script downloads PokeDaisy at commit `4505a8ff` (1.7.3-beta.1) into `source`, applies the patch in `patches`, and leaves
the finished paks in `build/paks`.

## Changes to PokeDaisy
They're all in [`patches/pokedaisy-rg35xx.patch`](patches/pokedaisy-rg35xx.patch):

- **MiaUI's player**: a fixed 640x480 picture, and buttons declared the way the player expects.
- **EXPAND**: its margins are kept between frames and only redrawn when they change, including with DAY AND NIGHT on. They're
  drawn straight into the final picture, and large pictures are shared between processor cores.
- **Battles**: display interrupts with nothing to do are skipped, as in PokeDaisy's 3DS version.
- **Menus**: the quick menu and the margins around game menus are redrawn only when something changes.
- **Quick menu grid**: with ten or more buttons, it no longer runs off the top of the screen.
- **Game Boy games**: the coloured edges around battles and menus are worked out about ten times faster at 3x, and the wide
  map is drawn faster too. The picture is the same.
- **HUD**: with EXPAND zoomed out, it sits in the corners of the screen.

`test/test_host.c` imitates MiaUI's player, for trying the cores on a PC with `qemu-arm`. The notes at the top of the file
explain how to use it.

## AI assistance
This port, including its code and this README, was written with the help of an AI assistant (Claude), and tested on my own
console.

## Licence
GNU GPL version 3 with PokeDaisy's additional attribution term: see [LICENSE](LICENSE) and [NOTICE](NOTICE), which also lists
the other projects it uses.

Pokémon belongs to Nintendo, Creatures and GAME FREAK. This project isn't affiliated with them.
