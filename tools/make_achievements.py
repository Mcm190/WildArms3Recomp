#!/usr/bin/env python3
"""Writes tools/achievements.json, the list RecompLauncher gives to the game.

The rules use RetroAchievements' syntax. Addresses are offsets into the PS2's 32 MB of memory (see docs/GAME-INTERNALS.md).
  python3 tools/make_achievements.py          write the file
  python3 tools/make_achievements.py --check  fail if the file is out of date
"""
import json
import pathlib
import sys

G = 0x664890
MAP, ROOM = G + 4, G + 6
CHAR, CHARS = 0xB0, range(4)          # Virginia, Jet, Clive, Gallows
ARM, UPGRADE, LUCK, LEVEL = G + 0x170, G + 0x17A, G + 0x19A, G + 0x19C
ITEMS, SLOTS = 0x668324, 256          # 10 bytes each: item, count
SEAL = 95                             # Migrant Level = seals + 1
GELLA = 0x664EEC
FLAGS, VARS = 0x66B470, 0x66B270
BATTLE, RESULT, EXP = 0x5BECE6, VARS + 4 * 0x6C, 0x669B58  # EXP won: left at 0 or -1 when the party ran away
MAIN_GUN, BATTLE_TYPE = 0x664D2A, 0x58E340

b8 = lambda a: f"0xH{a:06x}"
b16 = lambda a: f"0x {a:06x}"
b32 = lambda a: f"0xX{a:06x}"
bit = lambda a, n: f"0x{'MNOPQRST'[n]}{a:06x}"
flag = lambda n: bit(FLAGS + (n >> 3), n & 7)
old = lambda m: "d" + m


def rule(*core, alts=()):
    return "S".join(["_".join(core)] + ["_".join(a) for a in alts])


# Loading a save must not look like doing the thing: the party stays where it is, and was already there a frame before.
HERE = (f"{b16(MAP)}={old(b16(MAP))}", f"{b16(ROOM)}={old(b16(ROOM))}", f"{old(b16(LEVEL))}>0", f"{b32(G + 0x154)}={old(b32(G + 0x154))}")
HERE_LEVEL = HERE[:3]                 # for levels, which come with new EXP


def won(*battles):
    """The result turns 98 when the party is back from a fight it won, or 99 when the fight ends in a scene. A lost fight sets neither."""
    return rule("1=1", alts=[(f"{b16(BATTLE)}={n}", f"{old(b32(RESULT))}<98", f"{b32(RESULT)}={end}") for n in battles for end in (98, 99)])


def flags(*ns):
    """All of these story flags are set, and the last of them just now."""
    return rule(*HERE, *(f"{flag(n)}=1" for n in ns), alts=[(f"{old(flag(n))}=0",) for n in ns])


def everyone(field, test, was):
    return rule(*HERE_LEVEL, *(f"{b16(field + CHAR * c)}{test}" for c in CHARS), alts=[(f"{old(b16(field + CHAR * c))}{was}",) for c in CHARS])


def anyone(fields, value):
    return rule(*HERE, alts=[(f"{old(b16(f + CHAR * c))}={value - 1}", f"{b16(f + CHAR * c)}={value}") for c in CHARS for f in fields])


def seals(n):
    return rule(*HERE, alts=[(f"{b16(ITEMS + 10 * i)}={SEAL}", f"{old(b16(ITEMS + 10 * i))}={SEAL}", f"{old(b16(ITEMS + 10 * i + 2))}<{n}", f"{b16(ITEMS + 10 * i + 2)}>={n}") for i in range(SLOTS)])


POPUP = 0x5B8F30                      # 16 numbers on screen, 48 bytes each: value, kind (1 = damage), unit hit (0..3 = the party)
BEDS, KINDS = 0x668D24, 0x668D44      # Secret Garden: kinds of plant, 12 bytes each: +2 known, +6 grade
GARDEN = 12

LIST = [
    ("Intro to the Elements", "Receive your first four mediums.", 10, "leaf:green", "progression", flags(0x5DE, 0x5DF, 0x5E0, 0x5E1)),
    ("Just Getting Started", "Defeat Janus on the roof of the train.", 5, "steps:gold", "progression", won(46)),
    ("Nimble Fingers", "Disarm a treasure chest trap.", 5, "key:gold", None, rule(f"{b16(0x4E0144)}=20", f"{b16(0x5BEC56)}=65535", f"{old(b16(0x4E0144))}!=20")),
    ("Not Over Yet...", "Defeat Janus at Ka Dingel.", 10, "sword:red", "progression", won(50)),
    ("Best of Luck", "Raise every character's LCK to BEST.", 10, "star:gold", None, everyone(LUCK, "=4", "!=4")),
    ("Hidden Horticulture", "Breed a plant in the Secret Garden.", 10, "leaf:green", None,
     rule(*HERE, f"{b16(MAP)}={GARDEN}", alts=[a for k in range(9) for a in (
         (f"{old(b16(KINDS + 12 * k + 2))}=0", f"{b16(KINDS + 12 * k + 2)}=1"),
         (f"{old(b16(KINDS + 12 * k + 2))}=1", f"{b16(KINDS + 12 * k + 6)}>{old(b16(KINDS + 12 * k + 6))}"))])),
    ("Minor Upgrades", "Upgrade an ARM attribute to level 5.", 5, "bolt:blue", None, anyone([ARM + 2 * k for k in range(5)], 5)),
    ("Novice Gunslinger", "Complete the Novice Division at Gunner's Heaven.", 5, "medal:green", None, flags(0x260)),
    ("Novice Nomad", "Reach Migrant Level 5.", 5, "compass:green", None, seals(4)),
    ("Ark Smash!", "Win a battle using the Sandcraft's Ark Smasher.", 10, "rocket:gold", None,
     rule(f"{bit(BATTLE_TYPE, 3)}=1", f"{b8(MAIN_GUN)}=7", f"{old(b32(RESULT))}<98", f"{b32(RESULT)}>=98", f"{b32(EXP)}>0", f"{b32(EXP)}<{0x7FFFFFFF}")),
    ("Fully Upgraded", "Reach Upgrade Level 15 with an ARM.", 25, "bolt:gold", None, anyone([UPGRADE], 16)),
    ("Guardians of Filgaia", "Reach level 50 with all four characters.", 10, "shield:blue", None, everyone(LEVEL, ">=50", "<50")),
    ("Like No Tomorrow", "Defeat Leehalt, Melody and Malik in the final battle at Yggdrasil.", 25, "flame:red", "progression", won(80)),
    ("Packing a Punch", "Inflict 50,000 damage with one strike.", 10, "crosshair:red", None,
     rule("1=1", alts=[(f"{b32(POPUP + 48 * i)}>=50000", f"{b16(POPUP + 48 * i + 4)}=1", f"{b16(POPUP + 48 * i + 6)}>=4", f"{b16(POPUP + 48 * i + 6)}<16") for i in range(16)])),
    ("Taking to the Skies", "Defeat Dragna Sieg at Deus Ex Machina.", 10, "rocket:blue", "progression", won(103)),
    ("Shady Business", "Buy something from the Black Market.", 5, "coins:purple", None,
     rule(f"{bit(0x4DFC4E, 0)}=1", f"{b32(VARS + 0)}=3", f"{b32(VARS + 4)}=0", f"{b32(VARS + 8)}=1", f"{b32(GELLA)}<{old(b32(GELLA))}")),
    ("Journeyman Gunslinger", "Complete the Journeyman Division at Gunner's Heaven.", 10, "medal:blue", None, flags(0x25E)),
    ("Master Migrant", "Reach Migrant Level 20.", 25, "compass:gold", None, seals(19)),
    ("Mother of the UFO's", "Destroy the Mothership.", 10, "rocket:purple", None, won(154)),
    ("Story Time", "Read all 11 Adventure chapters to Kaitlyn and receive her EX File Key.", 10, "book:blue", None, flags(0x907)),
    ("Uncharted Territory", "Explore 100% of the World Map.", 25, "map:gold", None, flags(0x908)),
    ("You Said the Magic Word", "Defeat Lolithia at Mimir's Well.", 10, "magic:purple", None, won(108)),
    ("Clever Girl", "Complete every Millennium Puzzle.", 25, "puzzle:blue", None, flags(*range(0x1F5, 0x209))),
    ("Demon Defeater", "Defeat the Nega Filgaia.", 25, "trophy:gold", "win", won(*range(119, 129))),
    ("Dominant Drifters", "Reach level 90 with all four characters.", 50, "crown:gold", None, everyone(LEVEL, ">=90", "<90")),
    ("Master Gunslinger", "Complete each division and defeat Bad News at Gunner's Heaven.", 25, "medal:gold", None, flags(0x260, 0x25E, 0x25D, 0x7B4)),
    ("Out of the Abyss", "Defeat Ragu O Ragla for the final time.", 50, "skull:red", None, won(95)),
]

PLACES = """World Map|Little Rock|Baskar Colony|Boot Hill|Humphrey's Peak|Claiborne|Ballack Rise|Jolly Roger|Laxisland|Little Twister|Gunner's Heaven|Station|The Secret Garden|Greenlodge|Gob's Hideout|Den of Miasma|Fallen Sanctuary|Doomed to Obscurity|Runaway Express|Ruins of Memory|Serpent's Coils|Ka Dingel|The Unclean Mark|Lunatic Garden|Sand Canal|Glimmering Emblem|Leyline Observatory|Gemstone Cave|Fortune Gear|Heritage of Faraway Lands|Survey Point #17|Infinitum|Nidhogg Pass|Yggdrasil|Dragon's Nest|The World's Footprint|Ruins of Dreams|Fila del Fia|Caging Tower|Monster Dissection Facility|Dim Root Path|Cradle of the Metal Gods|Deus Ex Machina|Sacrificial Altar|Demondor Pillar|Demondor Pillar|Mimir's Well|Nightmare Castle|Dragon's Lair||Ark of Destiny|Decaying Labyrinth|Millennium Puzzle|The Abyss|Midland Station|Ka Dingel""".split("|")
RICH = ("Lookup:Place\n" + "".join(f"{i}={n}\n" for i, n in enumerate(PLACES) if n) + "*=Filgaia\n\nDisplay:\n"
        f"?{b16(LEVEL)}=0?At the title screen\n"
        f"@Place({b16(MAP)}), Level @Number({b16(LEVEL)})\n")


def document():
    out = []
    for i, (title, text, points, icon, kind, trigger) in enumerate(LIST, 1):
        a = {"id": i, "title": title, "description": text, "points": points, "icon": icon, "trigger": trigger}
        out.append({**a, "type": kind} if kind else a)
    return {"format": 1, "game": "wildarms3recomp", "source": "memory", "console": "ps2", "copies": ["SCUS-97203"], "versions": ">=0.1.0", "rich_presence": RICH, "achievements": out}


if __name__ == "__main__":
    path = pathlib.Path(__file__).with_name("achievements.json")
    text = json.dumps(document(), indent=2, ensure_ascii=False) + "\n"
    if "--check" in sys.argv:
        sys.exit(0 if path.exists() and path.read_text() == text else "tools/achievements.json is out of date: run tools/make_achievements.py")
    path.write_text(text)
    print(f"{len(LIST)} achievements, {sum(a[2] for a in LIST)} points, {len(text)} bytes")
