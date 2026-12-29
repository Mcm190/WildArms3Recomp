# Design

## Framework

Chosen: [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) (GPL-3.0), pinned at `265be956a342a7da756eff627d2e4d972e4cf1ad`.

| | ps2-native-recomp | PS2Recomp |
|---|---|---|
| Linux | supported by the project | mostly tested with MSVC |
| Graphics | PCSX2's hardware renderer built in (Vulkan), any internal scale | "very bad" performance by its own README; ports bring their own renderer |
| Sound, pads, cards | runs the disc's own IOP drivers | HLE stubs, plus an IOP emulator |
| Code overlays | first-class: one translated module per image, chosen by its contents | per-game work |
| Library calls | translated like any other code | bound by hand, by address, in stripped games such as this one |
| Finished games | several reported played start to end | more ports, each with its own runtime patches |

This is from reading both projects' documentation and source on 2026-12-22. Neither has been benchmarked here.

What it lacks, and this project has to add: static coverage of this game's overlays, ultrawide, 60 fps, an options menu, first-run setup, packaging, achievements.

## Completely static

The framework normally finds overlay code by running the game, and translates whatever it missed during play, which needs a compiler on the player's PC while playing. That is not needed for this game: its overlays are uncompressed, and their headers describe all of them (see GAME-INTERNALS.md). `tools/wa3disc.py` extracts all 249 before the first translation.

A release build turns live translation off. Reaching untranslated code is then a bug to report, never a silent fallback. Vector unit programs need the same treatment and are still to be catalogued.

Only the main processor (EE) and the vector units are recompiled. The IOP's drivers and the graphics and sound chips are emulated.

## Releases

As in the author's other recomps: packages hold the runtime, the translator and a compiler, never game code. First run asks for the disc image (.iso or .chd) and an output folder and builds the game there. `recomplauncher.json` offers the same through a `--prepare` step.
