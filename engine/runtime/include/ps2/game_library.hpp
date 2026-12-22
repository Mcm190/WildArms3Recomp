#pragma once

// The whole game's code as a library that the program loads when it starts (host/game_library.cpp). The program itself is shipped without
// game code; the player's own PC translates and compiles it from their disc (launcher/builder.cpp). As in ee_live_abi.hpp the library is
// not linked to the program: it is handed a table. The generated files are compiled with PS2_GAME_CODE, and launcher/gamelib/gamelib.cpp,
// which defines PS2_GAME_CODE_DEFINE, holds the forwarders.

#include "ee_live_abi.hpp"
#include "generated.hpp"
#include "vu_ops.hpp"

#include <cstdint>

namespace ps2 {

#define PS2_GAME_CODE_FUNCTIONS(X)                                                   \
    X(void, st8_other, (std::uint32_t a, std::uint8_t v), (a, v))                    \
    X(void, st16_other, (std::uint32_t a, std::uint16_t v), (a, v))                  \
    X(void, st32_other, (std::uint32_t a, std::uint32_t v), (a, v))                  \
    X(void, st64_other, (std::uint32_t a, std::uint64_t v), (a, v))                  \
    X(void, st128_other, (std::uint32_t a, const Reg128 &v), (a, v))                 \
    X(void, register_units, (const UnitInfo *units, std::uint32_t count), (units, count)) \
    X(void, register_modules, (const ModuleInfo *modules, std::uint32_t count), (modules, count))

struct GameHost {
    std::uint8_t *ram, *spr;
    std::uint32_t store_ram_end;
    void (*dispatch)(Cpu &c, std::uint32_t entry, std::uint32_t depth);
    vu::LiveHost vu;
    void (*register_programs)(const vu::Program *programs, std::uint32_t count);
#define X(R, name, params, args) R(*name) params;
    PS2_EE_LIVE_FUNCTIONS(X)
    PS2_GAME_CODE_FUNCTIONS(X)
#undef X
};

// Both sides must have been made from the same headers.
constexpr std::uint64_t kGameLayout = 1ull << 56 | static_cast<std::uint64_t>(sizeof(Cpu)) << 24 | sizeof(GameHost);

using GameLayoutFn = std::uint64_t (*)();           // wa3_game_layout
using GameInitFn = void (*)(const GameHost *host);  // wa3_game_init: registers everything

}  // namespace ps2
