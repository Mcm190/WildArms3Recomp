# Game internals (SCUS-97203, version 1.01)

Found by reading the disc; addresses are EE memory.

- `SCUS_972.03`: one real segment, `0x100000`, `0x3DFB00` bytes in the file, `0x5C5C80` in memory. The last function return is at `0x2B0084`; data follows. No symbols. Sony libraries 2.4.
- 259 more program headers are empty: they declare the overlays' addresses.
- Heap/arena word table at `0x4DF004`: `8B0000 1980000 1980000 19C0000 1FA0000`.

## Overlays

Built with Metrowerks CodeWarrior. Uncompressed, one per slot, each starting with a 64-byte `MWo3` header (layout in `tools/wa3disc.py`) that is loaded to memory with the code, so memory at the load address names the overlay in place.

| Archive | Slot | Loads at | IDs | Distinct | What |
|---|---|---|---|---|---|
| `STG/STGEVTP.BIN` | 256 KiB | `0x8B0000` | 1-83 | 78 | field and event programs |
| `BTL/BTLOVR.BIN` | 128 KiB | `0x1980000` | 84-244 | 161 | battle programs |
| `BTL/BTLDMEP.BIN` | 64 KiB | `0x19C0000` | 245-257 | 10 | battle effects |

- IDs 78-82, 250, 255 and 256 are declared by the executable but are not on the disc.
- Overlays with the same name and ID repeat in several slots with identical contents.
- Slots hold stale linker output after each overlay. It looks like code, but 99.6% of its function endings are byte-identical to code in a real overlay or the executable.
- `batldtes` (245) is empty.

## VU1 programs

All of them are in the executable, in two sets of VIF `MPG` uploads (`VU1_SETS` in `tools/wa3disc.py`: 12 and 10 programs). Each is
started at its first instruction with `MSCALF` and never changed. `tools/build_game.sh` writes them out and translates them, so no
program has to be recorded from a running game.

## Scripts and changes of map

- The script's program counter is at 0x663F90, its commands are in a table at 0x2B51C0 (36 of them), the arguments of a call at 0x66B270.
- Command 0x10 changes the map: `10 map room x y z direction`, each 16 bits; the direction is in 1/4096 of a turn.
- Next map 0x664898, next room 0x66489A (now: 0x664894, 0x664896), state 0x4DFC40 (-1 starts the change), how 0x4DFC44, place
  and angle as floats from 0x668DA4.
- Areas are named in a table of 97 pointers at 0x2D67D0. Rooms are numbered across all areas.
- An area's name is a picture of the room, number given by the script. Towns have leftover copies of their streets (155, 251, ...) where that
  number is another texture, so a coloured rectangle appears there. The streets the story uses (924 to 949) are right.

## Camera

0x115970 builds the camera's matrices with `0x1033E0(matrix, distance, ax, ay, ...)` (view to screen) and
`0x114760(matrix, ..., width, height)` (clipping). The first float of each matrix is the horizontal scale.
