Vendored from https://github.com/exoteric33/ps2-native-recomp at 265be956a342a7da756eff627d2e4d972e4cf1ad (2026-12-20), GPL-3.0.
Changes made for Wild Arms 3 are the later commits to this folder.

## Our changes

- `host/`: Escape and L3 + R3 open the PC options; Start is Enter on the keyboard; Select is not held back.
- `pcsx2-gs/pcsx2/GS/GSState.cpp`, `Transfer`: a packed tag whose last loop ends with a piece of the packet no longer runs on past it (crash).
- `pcsx2-gs/pcsx2/GS/GS.cpp`: the shared memory name holds the process id, so two games can start at the same time.
- `runtime/src/system.cpp`: `PS2_POKE`, writes to the game's memory at a frame, for tests.
- `runtime/`, `host/main.cpp` (`--aspect`), `runtime/src/gs/pcsx2/wire.cpp`: the picture can have any shape from 4:3 to 4:1, not only 16:9.
- `runtime/src/dispatch.cpp`, `probe`: the game's camera widens with the picture (`config/probes.txt`).
- `pcsx2-gs/pcsx2/GS/GSState.cpp`, `KeepShape`: 2D art keeps its shape in a wide picture.
- `host/quickmenu.*`, `host/window.cpp`, `host/keymap.*`: the PC options are new (tabs, pointer, sliders, a table of buttons), with ready-made
  key layouts, the camera on the mouse and the right stick, controller buttons that can be changed, volume, rumble strength, picture shape.
- `host/fonts/` (Inter, cut down to Latin letters, and PromptFont; both SIL OFL 1.1), `host/fonts.cpp`, `host/stb_truetype.h` (public domain).
- `runtime/src/gs/pcsx2/wire.cpp`: the 8 black lines at the top and the bottom of the game's picture are cut off in the window.
- `engine/host/stretch.*`: the sound can be held while the options are open (`SoundPipe::hold`), so it does not run dry when they close.
- Options for resolution (real sizes, `resolution` in keys.ini instead of `scale`), VSync and frame rate. `gs/pcsx2/panel.cpp` lays the picture before the shown one over it for the pictures between two of the game's; `GSRenderer.cpp` tells where the picture is in the window and can leave a present out.
- `cmake/pcsx2-gs.cmake`: PCSX2's renderer also builds for Windows on Linux (header names in lower case).
- `pcsx2-gs/.../DX11/D3D.cpp` and `shaders/dx11/tfx.fx`: two things the shader compiler of Wine and Proton does not know are said another way, so Direct3D draws there too.
- `PS2_GAME_LIBRARY` (CMake) and `host/game_library.*`: the translated game can be a .so or .dll loaded at the start instead of a part of the program. `host/main.cpp`'s `main` is `ps2_host_main` there, called by `launcher/`.
- `runtime/src/system.*`: `on_frame` and `on_state_loaded`, called after a frame and after a quick load; the achievements use them.
- `host/canvas.hpp`: the text and shape drawing of the PC options, shared with the launcher's screens.
- `runtime/src/disc_chd.*`: the runner reads a .chd disc image as it is; the parts of `recomp/chdunpack/` that both need are in `chd.hpp`.
