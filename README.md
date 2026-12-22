# Wild Arms 3 Recompiled

A static recompilation of **Wild Arms 3** (PlayStation 2, USA, SCUS-97203) for Linux and Windows. The game's own code, for the main processor and for the vector units, is translated to C++ and compiled for your PC, from your own disc image.

![A battle in 16:9](docs/images/battle.jpg)

**No game code or data is in this repository**, and none will be in any release. You need your own copy of the game.

> In development. The game boots and plays, but there is no download yet and it has not been played through. See [docs/STATUS.md](docs/STATUS.md).

## Screenshots

Ultrawide widens the view instead of stretching it. The HUD, text boxes and other 2D art keep their proportions.

![Midland Station at 21:9](docs/images/ultrawide-21x9.jpg)

![A battle at 21:9](docs/images/ultrawide-21x9-battle.jpg)

![The open field at 32:9](docs/images/ultrawide-32x9.jpg)

Escape, F1 or both stick buttons (L3 + R3) open the PC options at any time:

![Graphics options with the list of resolutions open](docs/images/options-graphics.jpg)

![Controls options: keyboard layouts, mouse camera, rumble](docs/images/options-controls.jpg)

![The options over the game at 3440 x 1440](docs/images/options-ultrawide.jpg)

![The party in a crystal cave](docs/images/crystal-cave.jpg)

![Virginia in a story scene](docs/images/dialogue.jpg)

## Features

- All game code translated ahead of time, including every overlay on the disc. The graphics and sound chips are emulated around it, with PCSX2's hardware renderer.
- Resolutions up to 4K and 5K, or whatever your window needs, and any shape from 4:3 to 32:9.
- 60 pictures a second in the field, in battles and in scenes, or 120 and more with blended in-between pictures on faster screens. VSync off, on or fast.
- Keyboard and mouse, keyboard only, or controller. Every key and button can be changed, and the mouse and the right stick can turn the camera.
- Rumble, volume, quick saves next to the game's own memory card saves.

Planned: an AppImage and a Windows `.exe` that ask for your ISO and an output folder and build the game, and RecompLauncher support with [achievements](docs/ACHIEVEMENTS.md) (listed, not working yet).

## Building from source

Linux, with clang, CMake, Ninja, Python 3, SDL2 and shaderc:

```sh
tools/build_game.sh "Wild Arms 3 (USA).iso"
```

For Windows, cross-compiled from Linux after the step above:

```sh
engine/scripts/fetch_win_cross.sh
tools/build_windows.sh
```

The `.exe` needs no DLLs beside it. It is tested under Proton (GE-Proton and Proton Experimental), not yet on a Windows PC.

## Layout

| Path | What it is |
|---|---|
| `engine/` | [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) with [our changes](engine/UPSTREAM.md) |
| `config/` | entry points and probes for this game: addresses only |
| `tools/` | disc reader, build scripts, area tour |
| `tests/` | tests that need no game data: `python3 tests/test_wa3disc.py` |
| `docs/` | [design](docs/DESIGN.md), [game internals](docs/GAME-INTERNALS.md), [achievements](docs/ACHIEVEMENTS.md), [status](docs/STATUS.md) |

## Credits and license

Built on [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) and [PCSX2](https://pcsx2.net)'s graphics code. GPL-3.0-or-later. Wild Arms 3 belongs to its owners; this project is not connected to them.
