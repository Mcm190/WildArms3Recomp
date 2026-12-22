# Wild Arms 3 Recompiled

A static recompilation of **Wild Arms 3** (PlayStation 2, USA, SCUS-97203) for Linux and Windows. The game's own code, for the main processor and for the vector units, is translated to C++ and compiled for your PC, from your own disc image.

![A battle in 16:9](docs/images/battle.jpg)

**No game code or data is in this repository**, and none will be in any release. You need your own copy of the game.

> In development. The game boots and plays, but it has not been played through and there is no public release yet. See [docs/STATUS.md](docs/STATUS.md).

## Playing

You need an **.iso of your own Wild Arms 3 disc: the USA release, SCUS-97203** (2.68 GB). Other releases are not supported.

1. Start the program: the `.AppImage` on Linux and Steam Deck, `WildArms3Recomp.exe` from the unpacked `.zip` on Windows.
2. Choose your disc image, and the folder for the built game and your saves.
3. Press **Build the Game**. It happens once and takes a few minutes; everything it needs is in the download.
4. Play. From then on the program goes to a screen with Play already chosen.

![The first screen](docs/images/launcher.jpg)

[RecompLauncher](https://recomplauncher.com) can set it up from the same downloads, with the common settings on its own page.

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

- 27 [achievements](docs/ACHIEVEMENTS.md) for RecompLauncher, after the PS4 trophies. They appear once RecompLauncher has accepted the list, which has not been sent in yet.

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

That is the build for working on the project, with the game code inside. The downloads hold no game code and are made without a disc:

```sh
tools/build_release.sh --container linux 0.1.0 dist   # the AppImage, in an Ubuntu 24.04 container (podman)
tools/build_release.sh windows 0.1.0 dist             # the Windows zip
```

The `.exe` needs no DLLs beside it. It is tested under Proton, not yet on a Windows PC.

## Layout

| Path | What it is |
|---|---|
| `engine/` | [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) with [our changes](engine/UPSTREAM.md) |
| `launcher/` | the first screen, the disc check, and what builds the game on the player's PC |
| `config/` | entry points and probes for this game: addresses only |
| `tools/` | disc reader, build scripts, area tour |
| `tests/` | tests that need no game data: `python3 tests/test_wa3disc.py` |
| `docs/` | [design](docs/DESIGN.md), [game internals](docs/GAME-INTERNALS.md), [achievements](docs/ACHIEVEMENTS.md), [status](docs/STATUS.md) |

## Credits and license

Built on [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) and [PCSX2](https://pcsx2.net)'s graphics code. GPL-3.0-or-later. Wild Arms 3 belongs to its owners; this project is not connected to them.
