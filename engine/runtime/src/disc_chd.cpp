#include "disc_chd.hpp"

#include "chdunpack/chd.hpp"
#include "ps2/disc.hpp"
#include "ps2/os.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ps2::disc {
namespace {

std::mutex g_problem_mutex;
std::string g_problem;

void set_problem(const std::string &why) {
    const std::lock_guard lock(g_problem_mutex);
    g_problem = why;
}

class ChdDisc {
public:
    explicit ChdDisc(const std::string &path) : chd_(os::path(path)), track_(chd::data_track(chd_)) {
        if (chd_.hunk_bytes > (16u << 20)) throw ChdError("the CHD header is damaged");
        hunk_ = track_ ? chd_.frames_per_hunk * chd::SECTOR : chd_.hunk_bytes;
        first_ = track_ ? track_->start * chd::SECTOR : 0;
        size_ = track_ ? track_->frames * chd::SECTOR : chd_.logical;
        span_ = std::max<std::size_t>(1, (std::size_t{4} << 20) / hunk_);
        share_ = std::max<std::size_t>(1, (std::size_t{64} << 10) / hunk_);
        const std::size_t threads = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 8u);
        for (std::size_t i = 0; i < threads; ++i) hunkers_.push_back(std::make_unique<chd::Hunker>(chd_));
    }

    std::uint64_t size() const { return size_; }

    // Returns the bytes read; fewer than asked for at the end of the disc and where the file is damaged.
    std::size_t read(std::uint64_t offset, void *out, std::size_t bytes) {
        const std::lock_guard lock(mutex_);
        if (offset >= size_) return 0;
        bytes = static_cast<std::size_t>(std::min<std::uint64_t>(bytes, size_ - offset));
        std::uint64_t at = first_ + offset;
        std::size_t done = 0;
        while (done < bytes) {
            const std::size_t h = static_cast<std::size_t>(at / hunk_), inside = static_cast<std::size_t>(at % hunk_);
            if (h < have_first_ || h >= have_last_) {
                const std::size_t need = (inside + (bytes - done) + hunk_ - 1) / hunk_;
                if (!load(h, std::min(need, span_))) break;
            }
            const std::size_t from = (h - have_first_) * hunk_ + inside;
            const std::size_t n = std::min(bytes - done, (have_last_ - have_first_) * hunk_ - from);
            std::memcpy(static_cast<std::uint8_t *>(out) + done, &data_[from], n);
            done += n;
            at += n;
        }
        return done;
    }

private:
    // A hunk needs no other one, so a big read (the game loads up to 4 MB at once, and waits for it) is shared out to several threads.
    void decode(std::size_t h, std::size_t last, std::size_t stored) {
        const std::size_t parts = std::clamp<std::size_t>((last - h) / share_, 1, hunkers_.size()), each = (last - h + parts - 1) / parts;
        const auto part = [&](std::size_t i) {
            const std::size_t a = std::min(last, h + i * each), b = std::min(last, a + each);
            if (a < b) hunkers_[i]->span(a, b, &data_[(a - h) * stored]);
        };
        std::vector<std::future<void>> others;
        for (std::size_t i = 1; i < parts; ++i) others.push_back(std::async(std::launch::async, part, i));
        part(0);  // if this throws, the futures wait for the other threads before the data goes away
        for (auto &o : others) o.get();
    }

    bool load(std::size_t h, std::size_t count) {
        const std::size_t last = std::min<std::size_t>(h + count, static_cast<std::size_t>(chd_.hunks)), stored = chd_.out_hunk_bytes();
        have_first_ = have_last_ = 0;
        if (h >= last) return false;
        try {
            data_.resize((last - h) * stored);
            decode(h, last, stored);
        } catch (const std::exception &e) {
            set_problem(e.what());
            if (errors_++ < 20) std::fprintf(stderr, "[disc-chd] %s\n", e.what());
            // the hunks before a damaged one are still good
            return count > 1 && load(h, 1);
        }
        if (track_) {  // keep the data of each sector; it moves towards the front, so it can stay in the same buffer
            const std::size_t sectors = (last - h) * chd_.frames_per_hunk;
            for (std::size_t i = 0; i < sectors; ++i) std::memmove(&data_[i * chd::SECTOR], chd::user_data(&data_[i * chd::CD_RAW], track_->kind), chd::SECTOR);
        }
        have_first_ = h;
        have_last_ = last;
        return true;
    }

    chd::Chd chd_;
    const chd::Track *track_;
    std::vector<std::unique_ptr<chd::Hunker>> hunkers_;  // one for each thread
    std::mutex mutex_;
    std::size_t hunk_ = 0;                // bytes of the disc in one hunk
    std::size_t span_ = 0, share_ = 0;    // the most hunks decoded at a time, and the fewest worth a thread
    std::uint64_t first_ = 0, size_ = 0;  // where the disc starts in the hunks, and its size
    std::vector<std::uint8_t> data_;      // the hunks have_first_ to have_last_ - 1
    std::size_t have_first_ = 0, have_last_ = 0;
    int errors_ = 0;
};

}  // namespace

bool is_chd(const std::string &path) {
    set_problem({});
    std::FILE *f = os::open(path, "rb");
    if (!f) return false;
    char magic[8];
    const bool yes = std::fread(magic, 1, sizeof magic, f) == sizeof magic && std::memcmp(magic, "MComprHD", 8) == 0;
    std::fclose(f);
    return yes;
}

bool open_chd(const std::string &path) {
    std::shared_ptr<ChdDisc> image;
    try {
        image = std::make_shared<ChdDisc>(path);
    } catch (const std::exception &e) {
        set_problem(e.what());
        std::fprintf(stderr, "[disc-chd] %s: %s\n", path.c_str(), e.what());
        return false;
    }
    return open(path, image->size(), [image](std::uint64_t offset, void *out, std::size_t bytes) { return image->read(offset, out, bytes); });
}

std::string chd_problem() {
    const std::lock_guard lock(g_problem_mutex);
    return g_problem;
}

}  // namespace ps2::disc
