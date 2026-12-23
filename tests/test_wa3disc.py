#!/usr/bin/env python3
"""tools/wa3disc.py against a made-up disc: no game data needed."""
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import wa3disc as w  # noqa: E402

BASE = 0x8B0000
NOP = 0


def overlay(ident, name, text, data=(), base=BASE):
    t, d = struct.pack('<%dI' % len(text), *text), struct.pack('<%dI' % len(data), *data)
    end = base + 64 + len(t) + len(d)
    return struct.pack('<4s7I32s', b'MWo3', ident, base, len(t), len(d), 0x80, end, end, name.encode()) + t + d


def record(name, lba, size):
    r = bytearray(33) + name + (b'' if len(name) % 2 else b'\0')
    r[0] = len(r)
    struct.pack_into('<I', r, 2, lba)
    struct.pack_into('<I', r, 10, size)
    r[32] = len(name)
    return bytes(r)


def make_iso(path, files):
    """files: {'DIR/NAME': bytes}, one level of folders."""
    folders = sorted({p.split('/')[0] for p in files if '/' in p})
    sectors, next_lba = {}, 18 + len(folders)
    for p, data in files.items():
        sectors[p] = next_lba
        next_lba += -(-len(data) // 2048)
    root = record(b'\0', 17, 2048) + record(b'\1', 17, 2048)
    out = {}
    for k, folder in enumerate(folders):
        root += record(folder.encode(), 18 + k, 2048)
        out[18 + k] = record(b'\0', 18 + k, 2048) + record(b'\1', 17, 2048) + b''.join(
            record(p.split('/')[1].encode() + b';1', sectors[p], len(d)) for p, d in files.items() if p.startswith(folder + '/'))
    root += b''.join(record(p.encode() + b';1', sectors[p], len(d)) for p, d in files.items() if '/' not in p)
    out[17] = root
    pvd = bytearray(2048)
    pvd[:6] = b'\x01CD001'
    pvd[156:156 + 34] = record(b'\0', 17, 2048)
    out[16] = bytes(pvd)
    for p, d in files.items():
        out[sectors[p]] = d
    with open(path, 'wb') as f:
        for lba, d in out.items():
            f.seek(lba * 2048)
            f.write(d)
        f.truncate(next_lba * 2048)


class Disc(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def iso(self, files):
        path = os.path.join(self.dir.name, 'a.iso')
        make_iso(path, files)
        iso = w.Iso(path)
        self.addCleanup(iso.f.close)
        return iso

    def test_entries(self):
        at = lambda k: BASE + 64 + 4 * k  # noqa: E731
        text = [
            NOP, NOP,                         # padding before the first function
            0x27BDFFF0,                       # 2: first function
            3 << 26 | (at(12) & 0xFFFFFFF) >> 2,  # 3: jal 12
            NOP,
            w.JR_RA, 0x27BD0010, NOP,         # 5..7: return, delay slot, padding
            0x24020001, w.JR_RA, NOP, NOP,    # 8: function after the padding
            0x3C02008B, 0x24420040 + 4 * 16,  # 12: builds the address of 16
            w.JR_RA, NOP,
            0x24030001, NOP, 0x24040001,      # 16; 18 is only reached through the data
            w.JR_RA, NOP, NOP, NOP, NOP,
        ]
        o = w.Overlay(overlay(1, 'a.bin', text, [at(18), 0x12345678, at(18) + 1]) + bytes(256))
        self.assertEqual(o.entries(), [64 + 4 * k for k in (2, 8, 12, 16, 18)])
        self.assertEqual(o.stem, '008B0000_a')
        self.assertEqual(len(o.padded()), w.MIN_IMAGE)
        self.assertEqual(o.padded()[:len(o.image)], o.image)

    def test_empty_overlay_has_no_entries(self):
        self.assertEqual(w.Overlay(overlay(1, 'e.bin', [NOP] * 48)).entries(), [])

    def test_function_after_an_empty_one(self):
        o = w.Overlay(overlay(1, 'a.bin', [w.JR_RA, NOP, NOP, NOP, w.JR_RA, NOP, NOP, NOP, 0x27BDFFF0, w.JR_RA, NOP, NOP]))
        self.assertEqual(o.entries(), [64, 80, 96])

    def test_function_after_a_final_jump(self):
        # j elsewhere, delay slot, and at once the next function, which nothing in the overlay names
        o = w.Overlay(overlay(1, 'a.bin', [0x24020001, NOP, 2 << 26 | 0x100000 >> 2, NOP, 0x27BDFFF0, NOP, w.JR_RA, NOP]))
        self.assertEqual(o.entries(), [64, 80])

    def test_damaged_headers(self):
        good = overlay(1, 'a.bin', [NOP] * 16)
        with self.assertRaises(w.DiscError):
            w.Overlay(good[:80])
        with self.assertRaises(w.DiscError):  # the name becomes a file name
            w.Overlay(overlay(1, '../x.bin', [NOP] * 16))

    def archives(self, first):
        pad = lambda b, n: b + bytes(n - len(b))  # noqa: E731
        o = lambda i, n, b: overlay(i, n, [w.JR_RA, NOP], base=b)  # noqa: E731
        return {
            'STG/STGEVTP.BIN': b''.join(pad(x, 0x40000) for x in first),
            'BTL/BTLOVR.BIN': pad(o(90, 'b.bin', 0x1980000), 0x20000),
            'BTL/BTLDMEP.BIN': pad(o(245, 'c.bin', 0x19C0000), 0x10000) * 2,  # repeats are normal here
        }

    def boot(self, pointers={}):
        """An executable with empty tables, but for {file offset: pointer}."""
        exe = bytearray(0x1B8000)
        for at, x in pointers.items():
            struct.pack_into('<I', exe, at, x)
        return {w.BOOT: bytes(exe)}

    def test_functions_named_by_the_executable(self):
        # +8 of 'two' (slot 0) and 'one' (slot 1): in the middle of straight code, so only the tables show them
        text = [0x24020001] * 4 + [w.JR_RA, NOP]
        files = self.archives([overlay(2, 'two.bin', text), overlay(1, 'one.bin', text)])
        stg, dmep = w.ARCHIVES[0][2], w.ARCHIVES[2][2]
        files.update(self.boot({stg: BASE + 72, stg + 4: BASE + 76, stg + 8: BASE + 64,  # there is no slot 2
                                dmep + 12: 0x19C0000 + 68, dmep: 0x19C0000 + 0x4000, dmep + 4: 0x100000}))
        iso = self.iso(files)
        self.assertEqual(w.called_by_executable(iso), {2: {72}, 1: {76}, 245: {68}})
        w.write_overlays(iso, self.dir.name)
        with open(os.path.join(self.dir.name, 'overlay_entries.txt')) as f:
            self.assertEqual(f.read().split(), ['008B0000_one:40', '008B0000_one:4c', '008B0000_two:40', '008B0000_two:48',
                                                '01980000_b:40', '019C0000_c:40', '019C0000_c:44'])

    def test_executable_without_tables(self):
        files = self.archives([overlay(1, 'one.bin', [w.JR_RA, NOP])])
        files[w.BOOT] = b'short'
        with self.assertRaises(w.DiscError):
            w.called_by_executable(self.iso(files))

    def test_catalogue_and_output(self):
        iso = self.iso({**self.archives([overlay(2, 'two.bin', [w.JR_RA, NOP]), overlay(1, 'one.bin', [w.JR_RA, NOP])]), **self.boot()})
        self.assertEqual([o.id for o in w.catalogue(iso)], [1, 2, 90, 245])
        self.assertEqual(w.write_overlays(iso, self.dir.name), (4, 4))
        self.assertEqual(sorted(os.listdir(os.path.join(self.dir.name, 'overlays'))),
                         ['008B0000_one.bin', '008B0000_two.bin', '01980000_b.bin', '019C0000_c.bin'])

    def test_conflicting_versions(self):
        with self.assertRaises(w.DiscError):
            w.catalogue(self.iso(self.archives([overlay(1, 'a.bin', [w.JR_RA, NOP]), overlay(1, 'a.bin', [w.JR_RA, 1])])))

    def test_slot_without_overlay(self):
        with self.assertRaises(w.DiscError):
            w.catalogue(self.iso(self.archives([bytes(64)])))

    def test_wrong_disc(self):
        with self.assertRaises(w.DiscError):
            w.check(self.iso({w.BOOT: b'other'}))
        with self.assertRaises(w.DiscError):
            self.iso({'A': b'x'}).read('B')
        path = os.path.join(self.dir.name, 'junk')
        with open(path, 'wb') as f:
            f.write(bytes(40000))
        with self.assertRaises(w.DiscError):
            w.Iso(path)


class Vu1(unittest.TestCase):
    def exe(self):
        # two uploads: 2 instructions to 0x0, 1 instruction to 0x80
        return bytes(16) + struct.pack('<I', 0x4A020000) + b'A' * 16 + struct.pack('<I', 0x4A010010) + b'B' * 8

    def test_images(self):
        got = w.vu1_images(self.exe(), ((16, 36),))
        self.assertEqual([(n, e) for n, e, _ in got], [(1, 0), (1, 0x80)])
        m = got[0][2]
        self.assertEqual((len(m), m[:16], m[16:0x80], m[0x80:0x88]), (0x4000, b'A' * 16, bytes(0x70), b'B' * 8))

    def test_wrong_executable(self):
        for sets in (((0,),), ((1000,),)):
            with self.assertRaises(w.DiscError):
                w.vu1_images(self.exe(), sets)


if __name__ == '__main__':
    unittest.main()
