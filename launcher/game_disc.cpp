#include "game_disc.hpp"

#include "ps2/disc.hpp"
#include "ps2/os.hpp"
#include "sha256.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace wa3 {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr const char *kBoot = "SCUS_972.03";
constexpr const char *kBootSha256 = "9d545fdafbb33cb720444237fab832bf353a521d372281749484ee97007fb75c";
// `table`: the executable's table of functions to call in the overlay of each slot (file offset, bytes per slot, pointers per slot)
constexpr struct { const char *path; std::uint32_t slot, table, stride, pointers; } kArchives[] = {
    {"STG/STGEVTP.BIN", 0x40000, 0x1B7140, 4, 1}, {"BTL/BTLOVR.BIN", 0x20000, 0x1B4050, 16, 1}, {"BTL/BTLDMEP.BIN", 0x10000, 0x1B4C50, 8, 2}};
constexpr std::uint32_t kHeader = 64, kMinImage = 0x400, kReturn = 0x03E00008;

std::uint32_t u32(const Bytes &b, std::size_t at) {
    std::uint32_t v;
    std::memcpy(&v, &b[at], 4);
    return v;
}

bool read_file(const std::string &path, Bytes &out) {
    const auto e = ps2::disc::find(path);
    if (!e || e->directory) return false;
    const std::uint32_t sectors = (e->size + ps2::disc::kSector - 1) / ps2::disc::kSector;
    if (static_cast<std::uint64_t>(e->sector) + sectors > ps2::disc::sector_count()) return false;
    out.resize(static_cast<std::size_t>(sectors) * ps2::disc::kSector);
    for (std::uint32_t at = 0; at < sectors; at += 512)
        if (!ps2::disc::read(e->sector + at, std::min(512u, sectors - at), &out[static_cast<std::size_t>(at) * ps2::disc::kSector])) return false;
    out.resize(e->size);
    return true;
}

bool write(const fs::path &p, const void *data, std::size_t size) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
    f.close();
    return static_cast<bool>(f);
}

struct Overlay {
    std::uint32_t id, base, text;
    std::string stem;
    Bytes image;
    std::set<std::uint32_t> called;  // offsets of the functions that the executable's tables name

    // offsets of every function start that the image itself or the executable shows
    std::set<std::uint32_t> entries() const {
        const std::size_t n = (kHeader + text) / 4;
        const std::uint32_t lo = base + kHeader, hi = lo + text;
        std::set<std::uint32_t> found = called;
        const auto w = [&](std::size_t i) { return u32(image, i * 4); };
        const auto add = [&](std::uint32_t a) {
            if (a >= lo && a < hi && !(a & 3)) found.insert(a - base);
        };
        for (std::size_t i = kHeader / 4; i < n; ++i)  // 1. calls and jumps
            if (const std::uint32_t x = w(i); x >> 26 == 2 || x >> 26 == 3) add(((base + static_cast<std::uint32_t>(i) * 4 + 4) & 0xF0000000u) | (x & 0x3FFFFFFu) << 2);
        bool first = true;
        for (std::size_t i = kHeader / 4; i < n;) {  // 2. the first instruction after a return or a final jump, its delay slot and the padding
            if (first) {
                while (i < n && w(i) == 0) ++i;
                if (i < n) found.insert(static_cast<std::uint32_t>(i) * 4);
                first = false;
                continue;
            }
            if (w(i) == kReturn || w(i) >> 26 == 2) {
                i += 2;
                if (i < n && (w(i) == 0 || i % 2 == 0)) first = true;
                continue;
            }
            ++i;
        }
        for (std::size_t at = kHeader + text; at + 4 <= image.size(); at += 4) add(u32(image, at));  // 3. pointers in the data
        std::uint32_t upper[32] = {};
        bool have[32] = {};
        for (std::size_t i = kHeader / 4; i < n; ++i) {  // 4. lui rX, hi ... addiu rY, rX, lo
            const std::uint32_t x = w(i), op = x >> 26, rs = x >> 21 & 31, rt = x >> 16 & 31;
            if (op == 15) upper[rt] = x << 16, have[rt] = true;
            else if (op == 9 && have[rs]) add(upper[rs] + static_cast<std::uint32_t>(static_cast<std::int16_t>(x & 0xFFFF)));
        }
        return found;
    }
};

// The two sets of VU1 programs in the executable: file offsets of the VIF MPG tags that upload them.
const std::vector<std::uint32_t> kVu1Sets[] = {
    {0x1AE78C, 0x1AE7F4, 0x1AEB3C, 0x1AEE34, 0x1AF144, 0x1AF4B4, 0x1AF794, 0x1AFAFC, 0x1AFB54, 0x1AFB9C, 0x1AFBD4, 0x1AFC0C},
    {0x1AFCAC, 0x1AFD14, 0x1B0044, 0x1B031C, 0x1B059C, 0x1B087C, 0x1B08D4, 0x1B0924, 0x1B095C, 0x1B0994}};
constexpr std::size_t kVu1Memory = 0x4000;

}  // namespace

DiscState check_disc(const std::string &iso, std::string &why) {
    std::error_code ec;
    if (iso.empty() || !fs::is_regular_file(ps2::os::path(iso), ec) || !ps2::disc::open(iso))
        return why = "That file can't be opened.", DiscState::unreadable;
    std::uint8_t pvd[ps2::disc::kSector] = {};
    if (!ps2::disc::read(16, 1, pvd) || std::memcmp(pvd, "\x01" "CD001", 6) != 0)
        return why = "That isn't a disc image this can read. Use an .iso of your disc.", DiscState::unreadable;
    Bytes boot;
    if (!ps2::disc::find(kBoot)) return why = "That's a different game or release. This needs Wild Arms 3 (USA), SCUS-97203.", DiscState::other_game;
    if (!read_file(kBoot, boot)) return why = "That disc image is cut short. Make it again from your disc.", DiscState::unreadable;
    if (sha256(boot) != kBootSha256) return why = "The game program on that disc has been changed. This needs an unmodified Wild Arms 3 (USA), SCUS-97203.", DiscState::other_game;
    return DiscState::ok;
}

std::string extract_disc(const std::string &iso, const fs::path &more_entries, const fs::path &out) {
    if (!ps2::disc::is_open() && !ps2::disc::open(iso)) return "The disc image can't be opened.";
    std::error_code ec;
    for (const char *d : {"overlays", "vu1", "vu0"}) fs::create_directories(out / d, ec);
    const std::string no_write = "Cannot write to " + ps2::os::utf8(out) + ".";
    Bytes boot;
    if (!read_file(kBoot, boot)) return "The disc image can't be read.";
    if (!write(out / "boot.elf", boot.data(), boot.size())) return no_write;

    std::map<std::uint32_t, Overlay> overlays;
    for (const auto &archive : kArchives) {
        Bytes d;
        if (!read_file(archive.path, d)) return std::string("The disc image is damaged (") + archive.path + ").";
        for (std::size_t p = 0; p < d.size(); p += archive.slot) {
            const std::size_t room = std::min<std::size_t>(archive.slot, d.size() - p);
            const std::string damaged = std::string("The disc image is damaged (code in ") + archive.path + ").";
            if (room < kHeader || std::memcmp(&d[p], "MWo3", 4) != 0) return damaged;
            Overlay o;
            o.id = u32(d, p + 4), o.base = u32(d, p + 8), o.text = u32(d, p + 12);
            const std::uint64_t size = std::uint64_t{kHeader} + o.text + u32(d, p + 16);
            if (size > room || o.text & 3 || o.base & 3) return damaged;
            std::string name(reinterpret_cast<const char *>(&d[p + 32]), strnlen(reinterpret_cast<const char *>(&d[p + 32]), 32));
            if (name.empty() || !std::all_of(name.begin(), name.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '_'; })) return damaged;
            char number[16];
            std::snprintf(number, sizeof number, "%08X_", o.base);
            o.stem = number + name.substr(0, name.rfind('.'));
            o.image.assign(d.begin() + static_cast<std::ptrdiff_t>(p), d.begin() + static_cast<std::ptrdiff_t>(p + size));
            const auto [it, fresh] = overlays.try_emplace(o.id, o);
            if (!fresh && it->second.image != o.image) return damaged;
            const std::size_t table = archive.table + p / archive.slot * archive.stride;
            if (table + 4 * archive.pointers > boot.size()) return "The game program has no table of overlay functions where it should be.";
            for (std::uint32_t k = 0; k < archive.pointers; ++k)
                if (const std::uint32_t at = u32(boot, table + 4 * k) - o.base; at >= kHeader && at < kHeader + o.text && !(at & 3)) it->second.called.insert(at);
        }
    }
    std::set<std::string> lines;
    for (auto &[id, o] : overlays) {
        for (std::uint32_t at : o.entries()) {
            char offset[16];
            std::snprintf(offset, sizeof offset, ":%x", at);
            lines.insert(o.stem + offset);
        }
        Bytes padded = o.image;
        padded.resize(std::max<std::size_t>(kMinImage, (padded.size() + 3) & ~std::size_t{3}));
        if (!write(out / "overlays" / (o.stem + ".bin"), padded.data(), padded.size())) return no_write;
    }
    std::ifstream more(more_entries);
    for (std::string l; std::getline(more, l);) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (!l.empty() && l[0] != '#') lines.insert(l);
    }
    std::string text;
    for (const std::string &l : lines) text += l + "\n";
    if (!write(out / "entries.txt", text.data(), text.size())) return no_write;

    unsigned long long number = 0;
    for (const auto &set : kVu1Sets) {
        ++number;
        Bytes memory(kVu1Memory);
        std::vector<std::uint32_t> starts;
        for (std::uint32_t at : set) {
            const std::uint32_t tag = at + 4 <= boot.size() ? u32(boot, at) : 0, start = (tag & 0xFFFF) * 8, size = (tag >> 16 & 0xFF ? tag >> 16 & 0xFF : 256) * 8;
            if (tag >> 24 != 0x4A || start + size > kVu1Memory || at + 4 + size > boot.size()) return "The game program has no vector code where it should be.";
            std::memcpy(&memory[start], &boot[at + 4], size);
            starts.push_back(start);
        }
        for (std::uint32_t start : starts) {
            char name[40];
            std::snprintf(name, sizeof name, "%016llX_%04X.bin", number, start);
            if (!write(out / "vu1" / name, memory.data(), memory.size())) return no_write;
        }
    }
    // The game starts VU0 twice before it has put a program there: empty memory, compiled like the rest so that nothing is left to interpret.
    const Bytes empty(4096);
    for (const char *name : {"5646503F76D1E335_0E10.bin", "90FA4F194A1BAB25_0B00.bin"})
        if (!write(out / "vu0" / name, empty.data(), empty.size())) return no_write;
    return {};
}

}  // namespace wa3
