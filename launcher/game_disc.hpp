#pragma once
// Everything the game build needs from a Wild Arms 3 (USA) disc image. The same work as tools/wa3disc.py, which explains the formats and
// is what development builds use.

#include "disc_chd.hpp"

#include <filesystem>
#include <string>

namespace wa3 {

enum class DiscState { ok, unreadable, other_game };

// Looks at the disc image, an .iso or a .chd. `why` says it in words when it is not the right one.
DiscState check_disc(const std::string &iso, std::string &why);

// The same, and says what is wrong with a .chd that cannot be read. It is here and not in game_disc.cpp because a change of that file
// makes every player build the game again (launcher.cmake).
inline DiscState check_image(const std::string &path, std::string &why) {
    const DiscState state = check_disc(path, why);
    if (state == DiscState::unreadable)
        if (const std::string problem = ps2::disc::chd_problem(); !problem.empty()) why = "That .chd can't be used: " + problem + ".";
    return state;
}

// Writes into `out`: boot.elf, overlays/, entries.txt, vu1/ and vu0/, what eerecomp and vurecomp read. `more_entries` is config/entries.txt.
// The disc must have been checked. Returns an empty string or what went wrong.
std::string extract_disc(const std::string &iso, const std::filesystem::path &more_entries, const std::filesystem::path &out);

}  // namespace wa3
