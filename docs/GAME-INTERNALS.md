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
