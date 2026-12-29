# Status

- [x] Every code overlay on the disc catalogued, extracted and translated ahead of time
- [x] Vector unit programs translated ahead of time
- [x] Runs with live translation switched off, no missing code in the areas visited
- [x] Resolutions up to 5K, 4:3 to 32:9 with a wider view
- [x] 60 pictures a second in the field, battles and scenes; 30 and 120+ (mixed pictures) as options; VSync
- [x] PC options on Escape, F1, L3 + R3 or the Guide button; keyboard, mouse and controller layouts
- [x] Windows `.exe`, cross-compiled; runs under Proton
- [x] The Windows program and its compiler start on Windows (GitHub's test PC)
- [ ] Played on a Windows PC
- [x] First-run setup: disc image and folder, then the game is built on the player's PC, on Linux and under Proton
- [x] Disc images as .iso or .chd, the .chd read without unpacking
- [x] AppImage and Windows zip, made without any game data, also by GitHub
- [x] RecompLauncher manifest (checked against its rules, not yet tried in RecompLauncher itself)
- [x] 27 achievements with rules, each seen to unlock ([how](ACHIEVEMENTS.md))
- [x] Achievement list sent to RecompLauncher (22 December 2026)
- [ ] Achievement list accepted by its team
- [ ] Played through from start to end

## Known problems

- Map 60, room 873: a machine shows scrambled textures.
- Thin lines at the edges of some 2D pictures at high resolutions.
- Some rooms end at the edge of the console's 4:3 view, so black shows beside them in wide pictures.
- `ps2padtest`: "game stops the motors" fails, also in the unmodified framework (rumble may not stop at once).
