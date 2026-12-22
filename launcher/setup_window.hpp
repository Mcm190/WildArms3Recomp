#pragma once
// The program's first screen: which disc image, which folder, building the game, playing it.
#include "builder.hpp"

#include <filesystem>
#include <string>

namespace wa3 {

struct Setup {
    std::string disc, folder;            // chosen last time; changed by the player here
    std::filesystem::path program_dir;   // holds builder/
    std::string message;                 // shown at first, for example why the game did not start
    bool build_and_play = false;         // --no-launcher: only the building screen, then the game
};

enum class SetupResult { play, quit, no_window };
SetupResult run_setup(Setup &setup);

}  // namespace wa3
