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
- The executable calls into them through three tables, indexed by slot: 0x2B5040 (`STGEVTP`, one pointer; the slot is the map number),
  0x2B1F50 (`BTLOVR`, 16 bytes per slot, the pointer first) and 0x2B2B50 (`BTLDMEP`, two pointers: set up, then every picture; the slot is
  the battle background at 0x576E56). Some of these functions follow one that ends with a jump and are named nowhere else.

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

## State the achievements read

Addresses in the 32 MB of EE memory. `tools/make_achievements.py` uses most of them.

| Address | What |
|---|---|
| 0x664894, 0x664896 | map and room (s16) |
| 0x6649D0 + 0xB0·n | character n (Virginia, Jet, Clive, Gallows): +0x14 EXP, +0x18 HP, +0x20 maximum HP, +0x30..38 the ARM's five attribute levels, +0x3A its Upgrade Level (the screen shows one less), +0x5A LCK (4 = BEST), +0x5C level |
| 0x664EEC, 0x664EF0 | Gella (u32), ECN |
| 0x664D22 (8 bytes), 0x664D2A | Sandcraft shells, mounted main gun (7 = Ark Smasher) |
| 0x668324 | inventory: 256 slots of item (s16), count (s16), 6 bytes. Migrant Level = count of item 95 + 1 |
| 0x66B270 + 4·k | script variable k |
| 0x66B470 | 8192 story flags, one bit each |
| 0x5BECE6 | battle (s16), an index into the formation table at 0x44E350 |
| 0x58E340 | battle state: bit 3 Sandcraft, bit 4 airship |
| 0x66B420 (variable 0x6C) | battle result: small numbers ask the script for a scene in the middle of the fight (the fight goes on once flag 0x7FD is cleared), 98 = back from a fight that was won, 99 = won, with a scene to follow. Nothing after a lost one |
| 0x669B58 | EXP won, -1 or 0 when none |
| 0x590F90 + 0x2A60·u | HP of battle unit u (0..3 the party, 4.. the enemies) |
| 0x5B8F30 + 48·i | numbers on screen: value, kind (1 damage, 2 miss), unit |
| 0x668D24, 0x668D44 + 12·k | Secret Garden: the 8 beds; kind of plant k: +2 known, +6 grade |

Battles can be tried from a dungeon room with `PS2_POKE`: battle to 0x576E54, background to 0x576E56, then 0x98000000 to 0x4DFC48.
