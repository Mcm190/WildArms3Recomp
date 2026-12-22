#pragma once
// Builds the library with the game's code on the player's PC from their own disc: the program is shipped without game code.
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>

namespace wa3 {

struct BuildProgress {
    std::atomic<float> fraction{0.0f};
    std::atomic<bool> finished{false}, cancel{false};
    std::string error;  // read once `finished`; empty: it worked
    void say(const std::string &t) { std::lock_guard l(m_); text_ = t; }
    std::string text() { std::lock_guard l(m_); return text_; }

private:
    std::mutex m_;
    std::string text_;
};

class Builder {
public:
    // `program_dir` holds builder/; `data_dir`, the folder the player chose, gets game/ and setup.log.
    Builder(const std::filesystem::path &program_dir, const std::filesystem::path &data_dir);
    std::filesystem::path library() const;
    bool up_to_date() const;
    // Runs to the end on the calling thread; the outcome is in `p`.
    void build(const std::string &disc, BuildProgress &p) const;

private:
    std::string stamp() const;
    std::string steps(const std::string &disc, BuildProgress &p) const;
    std::filesystem::path builder_, work_, log_;
};

}  // namespace wa3
