Wild Arms 3 (PlayStation 2, USA) as a native PC program, built on your PC from your own disc.

**You need** an .iso or .chd of your own Wild Arms 3 disc: the USA release, SCUS-97203. Nothing of the game is in these downloads.

- **Linux, Steam Deck:** the `.AppImage`. Make it executable and start it.
- **Windows 10 or 11:** the `.zip`. Unpack it and start `WildArms3Recomp.exe`.

Choose your disc image, choose a game folder, and press Build the Game. That happens once and takes a few minutes. Then play.

RecompLauncher sets it up from the same files.

### New in 1.0.4

- The disc image can be a .chd now, made with chdman's `createdvd` or `createcd`. It is read as it is, without unpacking, both to build the game and to play.
- **Updating:** on Windows the game has to be built once more, so press Build the Game again. On Linux and Steam Deck that is only needed when coming from 1.0.0 or 1.0.1. Your settings and memory card are kept.

### New in 1.0.3

- The window for entering a character's name is no longer broken into pieces in widescreen and ultrawide.
- **Updating:** on Windows the game has to be built once more, so press Build the Game again. On Linux and Steam Deck that is only needed when coming from 1.0.0 or 1.0.1. Your settings and memory card are kept.

### New in 1.0.2

- Fixed a crash at the start of battles in some places ("no translated code at 0x019C00C0" or "0x019C0320" in the log). Four more functions that could have stopped the game the same way are now included.
- **Updating from an earlier version:** the game has to be built once more, so press Build the Game again. Your settings and memory card are kept.

### New in 1.0.1

- The game now tells RecompLauncher the same game id that RecompLauncher uses for it, for the achievements. They appear in RecompLauncher once its team has accepted the list. Nothing else has changed.
