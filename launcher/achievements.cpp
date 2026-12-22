// Recomp Achievements (lib/recomp_achievements): RecompLauncher sends the list (tools/achievements.json) and the rules are checked against
// the game's memory once per frame. Started without the launcher this does nothing.
#include "achievements.hpp"

#include "ps2/memory.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"
#include "rl_achievements.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace {
// The rules' addresses are offsets into the console's 32 MB of memory, as RetroAchievements counts them.
std::uint32_t read_ram(std::uint32_t address, std::uint8_t *out, std::uint32_t n, void *) {
    if (address >= ps2::kRamSize) return 0;
    n = std::min(n, ps2::kRamSize - address);
    std::memcpy(out, ps2::g_ram + address, n);
    return n;
}
}  // namespace

void wa3::start_achievements() {
    rl_ach_set_info("wildarms3recomp", WA3_VERSION);
    rl_ach_init("ps2", read_ram, nullptr);
    ps2::os::at_exit([] { rl_ach_shutdown(); });
    // Development: WA3_ACH_TEST=tools/achievements.json checks the list without the launcher.
    if (const std::string path = ps2::os::env("WA3_ACH_TEST"); !path.empty()) {
        std::ifstream f(ps2::os::path(path), std::ios::binary);
        const std::string json((std::istreambuf_iterator<char>(f)), {});
        std::fprintf(stderr, "[achievements] %d rules loaded\n", rl_ach_load_list(json.c_str()));
        rl_ach_on_unlock([](std::uint32_t id, void *) { std::fprintf(stderr, "[achievements] unlocked %u at frame %llu\n", id, static_cast<unsigned long long>(ps2::frames_run())); }, nullptr);
    }
    ps2::g_options.on_frame = [] { rl_ach_frame(); };
    ps2::g_options.on_state_loaded = [] {  // a saved moment is no way to earn a Ranked one
        rl_ach_casual("save_state");
        rl_ach_save_loaded();
    };
}
