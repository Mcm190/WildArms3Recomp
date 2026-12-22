#pragma once
// Everything the game build needs from a Wild Arms 3 (USA) disc image. The same work as tools/wa3disc.py, which explains the formats and
// is what development builds use; tests/test_game_disc.sh checks that both write the same files.

#include <filesystem>
#include <string>

namespace wa3 {

enum class DiscState { ok, unreadable, other_game };

// Looks at the disc image. `why` says it in words when it is not the right one.
DiscState check_disc(const std::string &iso, std::string &why);

// Writes into `out`: boot.elf, overlays/, entries.txt, vu1/ and vu0/, what eerecomp and vurecomp read. `more_entries` is config/entries.txt.
// The disc must have been checked. Returns an empty string or what went wrong.
std::string extract_disc(const std::string &iso, const std::filesystem::path &more_entries, const std::filesystem::path &out);

}  // namespace wa3
