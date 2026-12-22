// Compiled on the player's PC together with the C++ made from their disc (launcher/builder.cpp): what connects that code to the program.
#include "ps2/game_library.hpp"

namespace ps2 {
namespace {
const GameHost *g_host = nullptr;
}

std::uint8_t *g_live_ram = nullptr, *g_live_spr = nullptr;
bool g_watch_on = false;
std::uint32_t g_watch_base = 0, g_watch_end = 0;

void dispatch(Cpu &c, std::uint32_t entry, std::uint32_t depth) { [[clang::musttail]] return g_host->dispatch(c, entry, depth); }
#define X(R, name, params, args) \
    R name params { return g_host->name args; }
PS2_EE_LIVE_FUNCTIONS(X)
PS2_GAME_CODE_FUNCTIONS(X)
#undef X

namespace vu {
const std::atomic<bool> *g_stop = nullptr;
void interpret(int unit, std::uint32_t pc) { g_host->vu.interpret(unit, pc); }
void interpret_pipe(int unit, std::uint32_t pc, const vuops::FlagPipe *pipe) { g_host->vu.interpret_pipe(unit, pc, pipe); }
void kick(int unit, std::uint32_t address) { g_host->vu.kick(unit, address); }
std::uint32_t top() { return g_host->vu.top(); }
std::uint32_t itop() { return g_host->vu.itop(); }
std::uint32_t itop(int unit) { return g_host->vu.itop_unit(unit); }
std::uint32_t entry() { return g_host->vu.entry(); }
bool stopped() { return g_host->vu.stopped(); }
std::uint64_t vu0_key(std::uint32_t entry) { return g_host->vu.vu0_key(entry); }
void vu0_restart(std::uint32_t entry) { g_host->vu.vu0_restart(entry); }
void vu0_yield(std::uint32_t mask) { g_host->vu.vu0_yield(mask); }
void register_programs(const Program *programs, std::uint32_t count) { g_host->register_programs(programs, count); }
}  // namespace vu
}  // namespace ps2

void register_generated_code();
void register_generated_vu();

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C" __attribute__((visibility("default")))
#endif

EXPORT std::uint64_t wa3_game_layout() { return ps2::kGameLayout; }

EXPORT void wa3_game_init(const ps2::GameHost *host) {
    ps2::g_host = host;
    ps2::g_live_ram = host->ram;
    ps2::g_live_spr = host->spr;
    ps2::g_store_ram_end = host->store_ram_end;
    ps2::vu::g_stop = host->vu.stop;
    register_generated_code();
    register_generated_vu();
}
