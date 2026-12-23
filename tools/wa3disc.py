#!/usr/bin/env python3
"""Everything the build needs from a Wild Arms 3 (USA) disc image.

  wa3disc.py check <iso>              is this the supported disc?
  wa3disc.py overlays <iso> <outdir>  write every code overlay on the disc to
                                      <outdir>/overlays/<base>_<name>.bin and
                                      its function entry points to
                                      <outdir>/overlay_entries.txt
  wa3disc.py vu1 <iso> <outdir>       write the game's VU1 programs, one memory
                                      image per program, for vurecomp
  wa3disc.py list <iso>               print the overlay catalogue

The game keeps its overlays uncompressed in three archives. Each slot starts
with Metrowerks CodeWarrior's 64-byte overlay header ("MWo3"), which is loaded
to memory together with the code:

  +00 magic  +04 id  +08 load address  +0c text size  +10 data size
  +14 bss size  +18 static init start  +1c static init end  +20 name[32]

What follows an overlay in its slot is the linker's stale buffer: old pieces of
other overlays, never loaded as code. So the headers describe all the code the
game can load, and it can all be translated before the game first runs.
"""
import hashlib
import os
import struct
import sys

SECTOR = 2048
BOOT = 'SCUS_972.03'
BOOT_SHA256 = '9d545fdafbb33cb720444237fab832bf353a521d372281749484ee97007fb75c'
# path, slot size, and the executable's table of functions to call in the overlay of each slot: file offset, bytes from one slot's
# pointers to the next's, pointers per slot. For some functions this table is the only thing that shows them.
ARCHIVES = (
    ('STG/STGEVTP.BIN', 0x40000, 0x1B7140, 4, 1),   # 0x2B5040
    ('BTL/BTLOVR.BIN', 0x20000, 0x1B4050, 16, 1),   # 0x2B1F50
    ('BTL/BTLDMEP.BIN', 0x10000, 0x1B4C50, 8, 2),   # 0x2B2B50: set up, then every picture
)
MAGIC = b'MWo3'
HEADER = 64
MIN_IMAGE = 0x400  # eerecomp ignores images smaller than this
JR_RA = 0x03E00008


class DiscError(Exception):
    pass


class Iso:
    """Just enough ISO 9660 to find a file by path."""

    def __init__(self, path):
        self.f = open(path, 'rb')
        self.f.seek(16 * SECTOR)
        pvd = self.f.read(SECTOR)
        if pvd[:6] != b'\x01CD001':
            raise DiscError('this is not an ISO 9660 disc image')
        self.root = struct.unpack_from('<I', pvd, 156 + 2)[0], struct.unpack_from('<I', pvd, 156 + 10)[0]

    def entries(self, where):
        lba, size = where
        self.f.seek(lba * SECTOR)
        d = self.f.read(size)
        p = 0
        while p < len(d):
            n = d[p]
            if n == 0:  # records do not cross sectors
                p = (p // SECTOR + 1) * SECTOR
                continue
            r = d[p:p + n]
            if len(r) < 34:
                raise DiscError('damaged directory in the disc image')
            name = r[33:33 + r[32]].split(b';')[0].decode('latin-1')
            yield name.upper(), struct.unpack_from('<I', r, 2)[0], struct.unpack_from('<I', r, 10)[0]
            p += n

    def read(self, path):
        where = self.root
        for part in path.upper().split('/'):
            for name, lba, size in self.entries(where):
                if name == part:
                    where = lba, size
                    break
            else:
                raise DiscError('%s is not on this disc' % path)
        self.f.seek(where[0] * SECTOR)
        data = self.f.read(where[1])
        if len(data) != where[1]:
            raise DiscError('the disc image is cut short (in %s)' % path)
        return data


def check(iso):
    got = hashlib.sha256(iso.read(BOOT)).hexdigest()
    if got != BOOT_SHA256:
        raise DiscError('%s differs from the supported release (modified disc?)' % BOOT)


class Overlay:
    def __init__(self, blob):
        _, self.id, self.base, self.text, self.data, self.bss, self.ctors, self.ctors_end = struct.unpack_from('<8I', blob)
        self.name = blob[32:64].split(b'\0')[0].decode('latin-1')
        size = HEADER + self.text + self.data
        if size > len(blob) or self.text & 3 or self.base & 3:
            raise DiscError('damaged overlay header: %r' % self.name)
        if not self.name.replace('.', '').replace('_', '').isalnum():
            raise DiscError('damaged overlay name: %r' % self.name)
        self.image = blob[:size]

    @property
    def stem(self):
        return '%08X_%s' % (self.base, self.name.rsplit('.', 1)[0])

    def words(self):
        n = (HEADER + self.text) // 4
        return struct.unpack_from('<%dI' % n, self.image)

    def entries(self):
        """Offsets of every function start that the image itself shows."""
        w = self.words()
        lo, hi = self.base + HEADER, self.base + HEADER + self.text
        found = set()

        def add(address):
            if lo <= address < hi and address & 3 == 0:
                found.add(address - self.base)

        # 1. calls and jumps
        for i, x in enumerate(w[HEADER // 4:], HEADER // 4):
            if x >> 26 in (2, 3):
                add(((self.base + i * 4 + 4) & 0xF0000000) | (x & 0x3FFFFFF) << 2)
        # 2. the first instruction after a return, past its delay slot and the alignment padding; a function that ends by calling
        #    another one ends with a jump instead
        first = True
        i = HEADER // 4
        while i < len(w):
            if first:
                while i < len(w) and w[i] == 0:
                    i += 1
                if i < len(w):
                    found.add(i * 4)
                first = False
                continue  # this instruction may be a return itself: an empty function
            if w[i] == JR_RA or w[i] >> 26 == 2:
                i += 2
                # a return in the middle of a function is followed by code at once; only aligned positions start one
                if i < len(w) and (w[i] == 0 or i % 2 == 0):
                    first = True
                continue
            i += 1
        # 3. pointers kept in the overlay's data
        for (x,) in struct.iter_unpack('<I', self.image[HEADER + self.text:len(self.image) & ~3]):
            add(x)
        # 4. addresses built in code: lui rX, hi ... addiu rY, rX, lo
        upper = {}
        for x in w[HEADER // 4:]:
            op, rs, rt, imm = x >> 26, x >> 21 & 31, x >> 16 & 31, x & 0xFFFF
            if op == 15:
                upper[rt] = imm << 16
            elif op == 9 and rs in upper:
                add((upper[rs] + imm - (imm >> 15 << 16)) & 0xFFFFFFFF)
        return sorted(found)

    def padded(self):
        return self.image + bytes(max(0, MIN_IMAGE - len(self.image))) + bytes(-len(self.image) & 3 if len(self.image) > MIN_IMAGE else 0)


def catalogue(iso):
    """The distinct overlays of the disc, in id order."""
    by_id = {}
    for path, slot, *_ in ARCHIVES:
        d = iso.read(path)
        for p in range(0, len(d), slot):
            if d[p:p + 4] != MAGIC:
                raise DiscError('%s: no overlay at %#x' % (path, p))
            o = Overlay(d[p:p + slot])
            if by_id.setdefault(o.id, o).image != o.image:
                raise DiscError('overlay %d (%s) is on the disc in two versions' % (o.id, o.name))
    return [by_id[k] for k in sorted(by_id)]


def called_by_executable(iso):
    """{overlay id: offsets of the functions that the executable's tables name in it}"""
    exe = iso.read(BOOT)
    found = {}
    for path, slot, table, stride, pointers in ARCHIVES:
        d = iso.read(path)
        for k, p in enumerate(range(0, len(d), slot)):
            o = Overlay(d[p:p + slot])
            if table + k * stride + 4 * pointers > len(exe):
                raise DiscError('no table for %s at %#x of the executable' % (path, table))
            for a in struct.unpack_from('<%dI' % pointers, exe, table + k * stride):
                if HEADER <= a - o.base < HEADER + o.text and a & 3 == 0:
                    found.setdefault(o.id, set()).add(a - o.base)
    return found


def write_overlays(iso, out):
    folder = os.path.join(out, 'overlays')
    os.makedirs(folder, exist_ok=True)
    count = 0
    lines = []
    called = called_by_executable(iso)
    for o in catalogue(iso):
        with open(os.path.join(folder, o.stem + '.bin'), 'wb') as f:
            f.write(o.padded())
        for at in sorted(called.get(o.id, set()).union(o.entries())):
            lines.append('%s:%x' % (o.stem, at))
        count += 1
    with open(os.path.join(out, 'overlay_entries.txt'), 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    return count, len(lines)


# The two sets of VU1 programs in SCUS_972.03: file offsets of the VIF MPG tags that upload them. Each upload is one program,
# started at its first instruction (VIF MSCALF), and the game never changes them afterwards.
VU1_SETS = (
    (0x1AE78C, 0x1AE7F4, 0x1AEB3C, 0x1AEE34, 0x1AF144, 0x1AF4B4, 0x1AF794, 0x1AFAFC, 0x1AFB54, 0x1AFB9C, 0x1AFBD4, 0x1AFC0C),
    (0x1AFCAC, 0x1AFD14, 0x1B0044, 0x1B031C, 0x1B059C, 0x1B087C, 0x1B08D4, 0x1B0924, 0x1B095C, 0x1B0994),
)
VU1_MEMORY = 0x4000


def vu1_images(exe, sets=VU1_SETS):
    """[(set number, entry address, the 16 KB of VU1 program memory)]"""
    out = []
    for number, tags in enumerate(sets, 1):
        memory, entries = bytearray(VU1_MEMORY), []
        for at in tags:
            tag = struct.unpack_from('<I', exe, at)[0] if at + 4 <= len(exe) else 0
            start, size = (tag & 0xFFFF) * 8, (tag >> 16 & 0xFF or 256) * 8
            if tag >> 24 != 0x4A or start + size > VU1_MEMORY or at + 4 + size > len(exe):
                raise DiscError('no VU1 program at %#x of the executable' % at)
            memory[start:start + size] = exe[at + 4:at + 4 + size]
            entries.append(start)
        out += [(number, entry, bytes(memory)) for entry in entries]
    return out


def write_vu1(iso, out):
    os.makedirs(out, exist_ok=True)
    images = vu1_images(iso.read('SCUS_972.03'))
    for number, entry, memory in images:
        with open(os.path.join(out, '%016X_%04X.bin' % (number, entry)), 'wb') as f:
            f.write(memory)
    return len(images)


def main(argv):
    if len(argv) < 3 or argv[1] not in ('check', 'overlays', 'vu1', 'list') or len(argv) != (4 if argv[1] in ('overlays', 'vu1') else 3):
        sys.exit(__doc__)
    try:
        iso = Iso(argv[2])
        check(iso)
        if argv[1] == 'check':
            print('Wild Arms 3 (USA), SCUS-97203')
        elif argv[1] == 'list':
            for o in catalogue(iso):
                print('%3d  %08x  text %6x  data %5x  bss %5x  %4d entries  %s' % (o.id, o.base, o.text, o.data, o.bss, len(o.entries()), o.name))
        elif argv[1] == 'vu1':
            print('%d VU1 programs' % write_vu1(iso, argv[3]))
        else:
            print('%d overlays, %d entry points' % write_overlays(iso, argv[3]))
    except (DiscError, OSError) as e:
        sys.exit('error: %s' % e)


if __name__ == '__main__':
    main(sys.argv)
