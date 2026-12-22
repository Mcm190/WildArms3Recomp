#!/usr/bin/env python3
"""Visits the game's areas one after another and takes pictures, to find missing code and broken graphics.

    tools/tour.py <state> [--maps 1,2,14-20] [--rooms map:room,...] [--frames 700] [--every 175] [--jobs 8] [--out captures/tour] [--scale 1]

<state> is a save state (ps2run --save-state frame:file) taken just before a new game loads its first
map: the destination is then swapped (PS2_POKE) for every area in turn. With --jump the state is any moment in the field and the change of
map is started like a door does it. Entrances and names come
from the disc: every stage holds the developers' jump script, and the executable their list of areas.
Result: per area the pictures, log.txt and misses.txt, then a table and contact sheets (sheet_*.png, needs Pillow).
"""
import argparse, collections, concurrent.futures, os, pathlib, re, struct, subprocess, sys, time

TOP = pathlib.Path(__file__).resolve().parent.parent
GAME = TOP / "engine/games/wa3"
EXE_BASE, EXE_OFFSET, NAMES = 0x100000, 0x2100, 0x2D67D0
DOOR = re.compile(rb"(?=\x10([\x00-\x60])\x00(..)(..)(..)(..)(..))", re.S)  # (?=: matches may overlap)
# SCUS-97203: next map, next room, state of the change (-1 starts it), how it loads, the place x y z and the direction
NEXT_MAP, NEXT_ROOM, CHANGE, HOW, PLACE = 0x664898, 0x66489A, 0x4DFC40, 0x4DFC44, 0x668DA4

# Towns: the street. 155, 251 and other low numbers are leftover copies: the script there shows picture 18 as the area's name, which is another texture.
ENTRANCE = {0: 204, 1: 924, 2: 927, 3: 931, 4: 934, 5: 937, 7: 942, 9: 947}


def names():
    exe = (GAME / "disc/SCUS_972.03").read_bytes()
    word = lambda va: struct.unpack_from("<I", exe, va - EXE_BASE + EXE_OFFSET)[0]
    text = lambda va: exe[va - EXE_BASE + EXE_OFFSET:].split(b"\0", 1)[0].decode("latin1")
    return [text(word(NAMES + 4 * i)) for i in range(97)]


def doors():
    """{map: {room: {(x, y, z, direction): how many scripts lead there}}}"""
    sys.path.insert(0, str(TOP / "tools"))
    import wa3disc
    data = wa3disc.Iso(GAME / "disc.iso").read("STG/STGEVTD.BIN")
    out = collections.defaultdict(lambda: collections.defaultdict(collections.Counter))
    for m in DOOR.finditer(data):
        room, x, y, z, direction = struct.unpack("<5h", m[2] + m[3] + m[4] + m[5] + m[6])
        if 0 < room < 1024 and -230 <= direction <= 4096:
            out[m[1][0]][room][(x, y, z, direction)] += 1
    return out


def visit(job):
    area, room, place, args = job
    out = pathlib.Path(args.out) / f"m{area:02d}_r{room:03d}"
    word = lambda v: struct.unpack("<I", struct.pack("<f", v))[0]
    poke = [(NEXT_MAP, 2, area), (NEXT_ROOM, 2, room)]
    if args.jump: poke += [(HOW, 2, 0x46 | (0x20 if area == 0 or args.world else 0)), (CHANGE, 2, 0xFFFF)]
    poke += [(PLACE + 4 * i, 4, word(v)) for i, v in enumerate((*place[:3], place[3] * 3.14159265 / 2048))]
    env = dict(os.environ, OUT=str(out), PS2_POKE=",".join(f"{args.start + (2 if args.jump else 1)}:{a:x}:{n}:{v:x}" for a, n, v in poke), PS2_SCALE=str(args.scale))
    if args.aspect: command_extra = ["--aspect", args.aspect]
    else: command_extra = []
    presses = [x for f in range(args.start + 200, args.start + args.frames, 60) for x in ("--press", f"{f}:cross")] if args.cross else []
    began = time.time()
    command = [str(TOP / "tools/run_headless.sh"), str(args.start + args.frames), "--load-state", args.state, "--frame-every", "0"]
    for f in range(args.every, args.frames + 1, args.every): command += ["--frame-at", str(args.start + f)]
    try:
        run = subprocess.run(command + command_extra + presses, env=env, capture_output=True, text=True, timeout=args.timeout)
        code = run.returncode
    except subprocess.TimeoutExpired:
        code = "slow"
    log = (out / "log.txt").read_text(errors="replace") if (out / "log.txt").exists() else ""
    misses = (out / "misses.txt").read_text() if (out / "misses.txt").exists() else ""
    return area, room, code, time.time() - began, misses.split(), len(re.findall(r"interpret", log)), out


def sheets(results, title, args):
    try: from PIL import Image, ImageDraw
    except ImportError: return
    shots = [(r, sorted(r[6].glob("frame_*.ppm"))) for r in results]
    across, w, h, per = 6, 320, 240, 5
    for page in range(0, len(shots), per * 2):
        part = shots[page:page + per * 2]
        sheet = Image.new("RGB", (across * w, len(part) // 2 * (h + 16) + len(part) % 2 * (h + 16)))
        draw = ImageDraw.Draw(sheet)
        for n, (r, files) in enumerate(part):
            for k, f in enumerate(files[-3:]):
                x, y = (n % 2 * 3 + k) * w, n // 2 * (h + 16)
                sheet.paste(Image.open(f).convert("RGB").resize((w, h)), (x, y + 16))
            draw.text((n % 2 * 3 * w + 4, n // 2 * (h + 16) + 2), f"{r[0]} {title[r[0]]} room {r[1]}  exit {r[2]}  {r[3]:.0f}s", fill=(255, 220, 120))
        sheet.save(pathlib.Path(args.out) / f"sheet_{page // (per * 2):02d}.png")


def numbers(text):
    out = []
    for part in text.split(","):
        a, _, b = part.partition("-")
        out += range(int(a), int(b or a) + 1)
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("state"); p.add_argument("--start", type=int, required=True, help="the state's frame number")
    p.add_argument("--maps", default="0-71"); p.add_argument("--rooms", default="")
    p.add_argument("--frames", type=int, default=700); p.add_argument("--every", type=int, default=175)
    p.add_argument("--jobs", type=int, default=8); p.add_argument("--scale", type=int, default=1); p.add_argument("--timeout", type=int, default=60)
    p.add_argument("--out", default=str(TOP / "captures/tour")); p.add_argument("--cross", action="store_true", help="press Cross every second")
    p.add_argument("--jump", action="store_true", help="the state is in the field, not at the start of a new game")
    p.add_argument("--aspect", default="", help="shape of the picture, e.g. 21:9 (the pictures saved are the game's 640 x 448, not stretched)")
    p.add_argument("--world", action="store_true", help="the state is on the world map")
    args = p.parse_args(); args.state = str(pathlib.Path(args.state).resolve()); args.out = str(pathlib.Path(args.out).resolve())
    title, every = names(), doors()
    jobs = []
    if args.rooms:
        for item in args.rooms.split(","):
            area, room = map(int, item.split(":"))
            known = every[area].get(room)
            jobs.append((area, room, known.most_common(1)[0][0] if known else (0, 0, 0, 0), args))
    else:
        for area in numbers(args.maps):
            if not every[area]: continue
            # the developers' jump script is in all ~78 stages; its room is the area's entrance. Rooms are numbered in the order of the areas.
            common = [r for r, c in every[area].items() if 70 <= sum(c.values()) <= 200 and not (r == 33 and area != 16) and r not in (7, 256, 257) or (area, r) == (14, 7)]
            room = ENTRANCE.get(area) or min(common or every[area])
            places = every[area].get(room) or collections.Counter({(0, 0, 0, 0): 1})
            jobs.append((area, room, places.most_common(1)[0][0], args))
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool: results = list(pool.map(visit, jobs))
    for area, room, code, seconds, misses, slow, _ in results:
        if code != 0 or misses: print(f"{area:3d} {title[area]:44s} room {room:3d} exit {code} {seconds:5.1f}s missing {misses[:4]}")
    print(f"{len(results)} areas, {sum(r[2] == 0 and not r[4] for r in results)} without a problem; pictures in {args.out}")
    sheets(results, title, args)


if __name__ == "__main__": main()
