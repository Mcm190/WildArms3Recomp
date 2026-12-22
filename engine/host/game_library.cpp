// The program without game code in it: the code is in a library that the player's PC made from their disc (ps2/game_library.hpp).
#include "game_library.hpp"

#include "ps2/crash.hpp"
#include "ps2/game_library.hpp"
#include "ps2/os.hpp"

#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {
ps2::GameInitFn g_init = nullptr;
}

bool load_game_library(const std::string &path, std::string &why) {
#ifdef _WIN32
    const HMODULE library = LoadLibraryW(ps2::os::path(path).c_str());
    if (!library) return why = "Windows error " + std::to_string(GetLastError()), false;
    const auto symbol = [&](const char *name) { return reinterpret_cast<void *>(GetProcAddress(library, name)); };
#else
    void *library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library) return why = dlerror(), false;
    const auto symbol = [&](const char *name) { return dlsym(library, name); };
#endif
    const auto layout = reinterpret_cast<ps2::GameLayoutFn>(symbol("wa3_game_layout"));
    g_init = reinterpret_cast<ps2::GameInitFn>(symbol("wa3_game_init"));
    if (!layout || !g_init || layout() != ps2::kGameLayout) return g_init = nullptr, why = "it was made by another version of this program", false;
    return true;
}

void register_generated_code() {
    if (!g_init) {
        std::fprintf(stderr, "[game] no game code is loaded\n");
        std::exit(5);
    }
    static const ps2::GameHost host = {
        ps2::g_ram, ps2::g_spr, ps2::g_store_ram_end, &ps2::dispatch,
        {&ps2::vu::interpret, &ps2::vu::interpret_pipe, &ps2::vu::kick, &ps2::vu::top, static_cast<std::uint32_t (*)()>(&ps2::vu::itop),
         static_cast<std::uint32_t (*)(int)>(&ps2::vu::itop), &ps2::vu::entry, ps2::vu::g_stop, &ps2::vu::stopped, &ps2::vu::vu0_key,
         &ps2::vu::vu0_restart, &ps2::vu::vu0_yield},
        &ps2::vu::register_programs,
#define X(R, name, params, args) &ps2::name,
        PS2_EE_LIVE_FUNCTIONS(X) PS2_GAME_CODE_FUNCTIONS(X)
#undef X
    };
    g_init(&host);
}
void register_generated_vu() {}  // the library did both
