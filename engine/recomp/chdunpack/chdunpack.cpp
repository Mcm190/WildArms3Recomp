// chdunpack: turns a .chd disc image (CHD version 5, MAME's compressed hunks) into a plain disc image, several threads at a time.
//
//     chdunpack [--jobs N] in.chd out.iso
//
// A native port of scripts/chd.py (which stays the reference and the fallback): the same file rules, the same refusals, the same
// result byte for byte. A DVD comes out as it is and is checked against the SHA-1 the file carries; a CD gives its first data track as
// 2048-byte sectors. The image is written as out.iso.part and renamed when it is complete, so a stopped unpack never leaves a half image
// that looks finished. Progress lines ("Unpacking the .chd disc image: 35 %") are the ones scripts/chd.py prints, which the app reads;
// errors come as "chd.py: <sentence>" on stderr for the same reason (the app turns that line into plain words).
//
// The rules come from the CHD v5 format as MAME's chd.h and codecs define it; libchdr (BSD-3-Clause) was read to learn them, nothing
// is copied. The file itself is read in chd.hpp; the decoders are in codecs.cpp, flac.cpp and zstd.cpp.
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <future>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#include "chd.hpp"

namespace fs = std::filesystem;
using namespace chd;

namespace {

int job_count() {
    for (const char *name : {"PS2_CHD_JOBS", "PS2_JOBS"}) {
        if (const char *v = std::getenv(name)) {
            char *endp = nullptr;
            const long n = std::strtol(v, &endp, 10);
            if (endp != v && !*endp && n >= 1) return (int)std::min<long>(n, 64);
        }
    }
    const unsigned hw = std::thread::hardware_concurrency();
    return (int)std::max(1u, std::min(hw ? hw : 1u, 8u));
}

struct Progress {
    int last = -1;
    void report(uint64_t done, uint64_t total) {
        const int pct = total ? (int)(done * 100 / total) : 100;
        if (pct >= last + 5 || (pct == 100 && last != 100)) {
            last = pct;
            std::printf("Unpacking the .chd disc image: %d %%\n", pct);
            std::fflush(stdout);
        }
    }
};

uint64_t convert(const fs::path &in_path, const fs::path &out_path, int jobs) {
    Chd chd(in_path);
    fs::path part = out_path;
    part += ".part";
    // what is to be written, and which hunks it needs
    size_t first_h = 0, last_h = (size_t)chd.hunks;
    uint64_t total = chd.logical;
    const Track *tr = data_track(chd);
    if (tr) {
        const size_t fph = chd.frames_per_hunk;
        first_h = (size_t)(tr->start / fph);
        last_h = (size_t)((tr->start + tr->frames - 1) / fph + 1);
        total = tr->frames * SECTOR;
    }
    const size_t hs = chd.out_hunk_bytes();
    const size_t per_span = std::max<size_t>(1, ((size_t)2 << 20) / hs);
    const size_t nspans = last_h > first_h ? (last_h - first_h + per_span - 1) / per_span : 0;
    jobs = (int)std::max<size_t>(1, std::min<size_t>((size_t)jobs, std::max<size_t>(nspans, 1)));

    FILE *out = open_file(part, "wb");
    if (!out) throw ChdError("the disc image could not be created (" + std::string(std::strerror(errno)) + ")");
    auto cleanup = [&](bool keep_open) {
        if (!keep_open && out) {
            std::fclose(out);
            out = nullptr;
        }
        std::error_code ec;
        fs::remove(part, ec);
    };

    std::mutex mu;
    std::condition_variable cv_done, cv_space;
    std::map<size_t, std::vector<uint8_t>> done;
    size_t next_claim = 0, next_write = 0;
    bool abort = false;
    std::string error;
    const size_t window = (size_t)jobs * 3 + 1;

    auto worker = [&]() {
        try {
            Hunker hunker(chd);
            std::vector<uint8_t> raw;
            for (;;) {
                size_t i;
                {
                    std::unique_lock<std::mutex> lk(mu);
                    cv_space.wait(lk, [&] { return abort || next_claim >= nspans || next_claim < next_write + window; });
                    if (abort || next_claim >= nspans) return;
                    i = next_claim++;
                }
                const size_t a = first_h + i * per_span, b = std::min(last_h, a + per_span);
                raw.resize((b - a) * hs);
                hunker.span(a, b, raw.data());
                std::vector<uint8_t> res;
                if (!chd.cd) {
                    const uint64_t end = std::min<uint64_t>((uint64_t)b * chd.hunk_bytes, chd.logical);
                    raw.resize((size_t)(end - (uint64_t)a * chd.hunk_bytes));
                    res.swap(raw);
                } else {
                    const size_t fph = chd.frames_per_hunk;
                    res.reserve((b - a) * fph * SECTOR);
                    for (size_t h = a; h < b; ++h)
                        for (size_t k = 0; k < fph; ++k) {
                            const uint64_t frame = (uint64_t)h * fph + k;
                            if (frame >= tr->start && frame < tr->start + tr->frames) {
                                const uint8_t *u = user_data(raw.data() + (h - a) * hs + k * CD_RAW, tr->kind);
                                res.insert(res.end(), u, u + SECTOR);
                            }
                        }
                }
                std::lock_guard<std::mutex> lk(mu);
                done.emplace(i, std::move(res));
                cv_done.notify_all();
            }
        } catch (const std::exception &e) {
            std::lock_guard<std::mutex> lk(mu);
            if (!abort) error = e.what();
            abort = true;
            cv_done.notify_all();
            cv_space.notify_all();
        }
    };

    std::vector<std::thread> threads;
    for (int i = 0; i < jobs; ++i) threads.emplace_back(worker);

    Sha1 sha;
    Progress progress;
    uint64_t written = 0;
    std::string write_error;
    for (size_t i = 0; i < nspans && write_error.empty(); ++i) {
        std::vector<uint8_t> buf;
        {
            std::unique_lock<std::mutex> lk(mu);
            cv_done.wait(lk, [&] { return abort || done.count(i); });
            if (abort) break;
            buf = std::move(done[i]);
            done.erase(i);
            next_write = i + 1;
            cv_space.notify_all();
        }
        std::future<void> hashing;
        if (!chd.cd) hashing = std::async(std::launch::async, [&] { sha.update(buf.data(), buf.size()); });
        if (!buf.empty() && std::fwrite(buf.data(), 1, buf.size(), out) != buf.size()) write_error = std::strerror(errno);
        if (hashing.valid()) hashing.get();
        written += buf.size();
        progress.report(written, total);
    }
    {
        std::lock_guard<std::mutex> lk(mu);
        if (!write_error.empty()) abort = true;
        cv_space.notify_all();
    }
    for (std::thread &t : threads) t.join();

    if (!write_error.empty()) {
        cleanup(false);
        throw ChdError("the disc image could not be written (" + write_error + ")");
    }
    if (abort) {
        cleanup(false);
        throw ChdError(error.empty() ? "unpacking failed" : error);
    }
    if (std::fclose(out) != 0) {
        out = nullptr;
        cleanup(true);
        throw ChdError(std::string("the disc image could not be written (") + std::strerror(errno) + ")");
    }
    out = nullptr;
    if (!chd.cd) {
        uint8_t digest[20];
        sha.finish(digest);
        if (std::memcmp(digest, chd.raw_sha1, 20) != 0 && !all_zero(chd.raw_sha1, 20)) {
            cleanup(true);
            throw ChdError("the data of this CHD file does not match its checksum (damaged file)");
        }
    }
    std::error_code ec;
    fs::rename(part, out_path, ec);
    if (ec) {
        fs::remove(out_path, ec);
        fs::rename(part, out_path, ec);
        if (ec) {
            cleanup(true);
            throw ChdError("the disc image could not be renamed (" + ec.message() + ")");
        }
    }
    return written;
}

}  // namespace

int main(int argc, char **argv) {
    std::vector<std::string> args;
#ifdef _WIN32
    // argv is in the ANSI code page and loses every character outside it: take the UTF-16 command line and use it as UTF-8
    int wide_argc = 0;
    if (wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &wide_argc)) {
        for (int i = 0; i < wide_argc; ++i) {
            const int n = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s((size_t)std::max(n - 1, 0), '\0');
            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, s.data(), n, nullptr, nullptr);
            args.push_back(s);
        }
        LocalFree(wide);
    }
#endif
    if (args.empty())
        for (int i = 0; i < argc; ++i) args.push_back(argv[i]);
    int jobs = job_count();
    std::vector<std::string> files;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--jobs" && i + 1 < args.size()) jobs = std::max(1, std::atoi(args[++i].c_str()));
        else files.push_back(args[i]);
    }
    if (files.size() != 2) {
        std::fprintf(stderr, "usage: chdunpack [--jobs N] in.chd out.iso\n");
        return 2;
    }
    try {
        const uint64_t n = convert(to_path(files[0]), to_path(files[1]), jobs);
        std::printf("wrote %llu bytes\n", (unsigned long long)n);
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "chd.py: %s\n", e.what());
        return 1;
    }
}
