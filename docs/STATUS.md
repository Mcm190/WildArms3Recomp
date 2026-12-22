# Status

- [x] Framework chosen
- [x] Every code overlay on the disc catalogued and extracted, with entry points
- [x] Framework set up in `engine/`; boots, new game and the opening scenes play with all main processor code translated ahead of time
- [ ] Vector unit programs catalogued
- [ ] Live translation off, no missing code
- [ ] Resolution up to 4K, 16:9 and ultrawide
- [ ] 60 fps
- [ ] Options menu, remappable controls
- [ ] First-run setup, AppImage, Windows build
- [ ] RecompLauncher manifest and achievements
- [x] PC options on Escape, F1, L3 + R3 or the Guide button

## Known problems

- `ps2padtest`: "game stops the motors" fails, also in the unmodified framework (rumble may not stop at once).
- The pad test needs no real controller connected; run it isolated from `/dev/input` otherwise.
- VU1 programs are translated from recordings of test runs. One that was never seen runs in the interpreter, which is slow.
- Thin lines at the edges of some 2D pictures (title logo, copyright text).
