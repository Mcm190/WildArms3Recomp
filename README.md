# Wild Arms 3 Recompiled

A static recompilation of **Wild Arms 3** (PlayStation 2, USA, SCUS-97203) for Linux and Windows. The game's own code is translated to C++ and compiled on your PC, from your own disc image.

**No game code or data is in this repository**, and none will be in any release. You need your own copy of the game.

> Early development: not playable yet. See [docs/STATUS.md](docs/STATUS.md).

## Goals

- All of the game's code translated ahead of time, including every overlay on the disc
- Resolutions up to 4K, and 16:9 to 32:9 with a wider view instead of a stretched one
- 60 fps gameplay
- Remappable keyboard and controller controls
- An AppImage and a Windows `.exe`: choose your ISO and an output folder, and it builds the game
- RecompLauncher support with achievements

## Layout

| Path | What it is |
|---|---|
| `tools/wa3disc.py` | checks the disc and extracts every code overlay with its entry points |
| `tests/` | tests that need no game data: `python3 tests/test_wa3disc.py` |
| `docs/` | [design](docs/DESIGN.md), [game internals](docs/GAME-INTERNALS.md), [achievements](docs/ACHIEVEMENTS.md), [status](docs/STATUS.md) |
