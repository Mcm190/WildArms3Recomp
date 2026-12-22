#pragma once
#include <string>

// Loads the library with the game's code (ps2/game_library.hpp). False: why says what is wrong.
bool load_game_library(const std::string &path, std::string &why);
