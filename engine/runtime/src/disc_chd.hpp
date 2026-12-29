#pragma once

#include <string>

namespace ps2::disc {

// True when the file at `path` starts like a .chd disc image (MAME's compressed hunks).
bool is_chd(const std::string &path);

// Opens a .chd image without unpacking it: every read decodes the hunks it needs. DVD images, and CD images with 2048 bytes of data in
// a sector of their first data track. Returns false when the file cannot be used; chd_problem() then says why.
bool open_chd(const std::string &path);

// Why the last .chd image could not be opened or read, in plain words without a full stop; empty when there was nothing wrong.
std::string chd_problem();

}
