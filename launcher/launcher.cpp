// The shipped program: it has no game code in it. The first start asks for the disc image and a folder and builds the game there
// (builder.cpp); then the game's code is loaded from that folder and the engine's own main (engine/host/main.cpp) runs it.
//
//   --data <folder>      the game folder (built code, saves, settings) instead of the one chosen last
//   --rom <iso or chd>   the disc image instead of the one chosen last
//   --no-launcher        no first screen: builds if that is needed, then starts the game
//   --prepare            only builds, without a window: RecompLauncher's setup step. Prints "progress <0 to 1> <what>"
//   --version
// Everything else goes to the engine (--fullscreen, --load-state <file>, ...).
// Exit codes: 2 the disc image cannot be read, 3 another game, 4 cancelled, 5 no game code.
#include "achievements.hpp"
#include "builder.hpp"
#include "game_disc.hpp"
#include "game_library.hpp"
#include "ps2/os.hpp"
#include "setup_window.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

int ps2_host_main(int argc, char **argv);  // engine/host/main.cpp
#ifdef _WIN32
void ps2_connect_output();
#endif

namespace fs = std::filesystem;
using ps2::os::utf8;

namespace {

std::atomic<bool> g_stop{false};

fs::path program_file() {
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    return name;
#else
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec);
#endif
}

// <variable>, else <home>/<below>
fs::path user_folder(const char *variable, const char *below) {
    if (const std::string v = ps2::os::env(variable); !v.empty()) return ps2::os::path(v);
    return ps2::os::path(ps2::os::env("HOME")) / below;
}
#ifdef _WIN32
fs::path choices_file() { return user_folder("APPDATA", "") / "Wild Arms 3 Recompiled" / "launcher.ini"; }
fs::path default_folder() { return user_folder("LOCALAPPDATA", "") / "Wild Arms 3 Recompiled"; }
#else
fs::path choices_file() { return user_folder("XDG_CONFIG_HOME", ".config") / "wildarms3recomp" / "launcher.ini"; }
fs::path default_folder() { return user_folder("XDG_DATA_HOME", ".local/share") / "wildarms3recomp"; }
#endif

void read_choices(std::string &disc, std::string &folder) {
    std::ifstream f(choices_file(), std::ios::binary);
    for (std::string l; std::getline(f, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.starts_with("disc=")) disc = l.substr(5);
        if (l.starts_with("folder=")) folder = l.substr(7);
    }
}
void write_choices(const std::string &disc, const std::string &folder) {
    std::error_code ec;
    fs::create_directories(choices_file().parent_path(), ec);
    std::ofstream(choices_file(), std::ios::binary | std::ios::trunc) << "disc=" << disc << "\nfolder=" << folder << "\n";
}

std::string absolute(const std::string &path) {
    std::error_code ec;
    const fs::path p = fs::absolute(ps2::os::path(path), ec);
    return path.empty() || ec ? path : utf8(p.lexically_normal());
}

void print(const std::string &line) {
    std::fputs((line + "\n").c_str(), stdout);
    std::fflush(stdout);
}

int prepare(const std::string &disc, const std::string &folder, const wa3::Builder &builder) {
    std::string why;
    print("progress 0.000 Checking your disc");
    if (const auto state = wa3::check_image(disc, why); state != wa3::DiscState::ok) {
        print("wrong-input game " + why);
        return state == wa3::DiscState::unreadable ? 2 : 3;
    }
    if (!builder.up_to_date()) {
        std::error_code ec;
        fs::create_directories(ps2::os::path(folder), ec);
        wa3::BuildProgress p;
        std::signal(SIGINT, [](int) { g_stop = true; });
        std::signal(SIGTERM, [](int) { g_stop = true; });
        std::thread worker([&] { builder.build(disc, p); });
        for (float last = 0; !p.finished; std::this_thread::sleep_for(std::chrono::milliseconds(100))) {
            if (g_stop) p.cancel = true;
            if (const float f = p.fraction; f - last >= 0.005f) {
                char line[128];
                std::snprintf(line, sizeof line, "progress %.3f %s", static_cast<double>(last = f), p.text().c_str());
                print(line);
            }
        }
        worker.join();
        if (!p.error.empty()) {
            print(p.error);
            return p.cancel ? 4 : 5;
        }
    }
    print("progress 1.000 Ready");
    return 0;
}

int start(std::vector<std::string> args) {
    const auto flag = [&](const std::string &name) {
        const auto it = std::find(args.begin() + 1, args.end(), name);
        return it != args.end() ? args.erase(it), true : false;
    };
    const auto value = [&](const std::string &name) {
        for (auto it = args.begin() + 1; it != args.end(); ++it) {
            std::string v;
            if (it->starts_with(name + "=")) v = it->substr(name.size() + 1), args.erase(it);
            else if (*it == name && it + 1 != args.end()) v = *(it + 1), args.erase(it, it + 2);
            else continue;
            return v;
        }
        return std::string();
    };
    if (flag("--help"))
        return print("Usage: WildArms3Recomp [--rom <disc.iso or .chd>] [--data <game folder>] [option]\n"
                     "  (none)         the first screen: choose the disc and folder, build, play\n"
                     "  --no-launcher  start the game at once; the game must be built already\n"
                     "  --prepare      build the game without a window, then stop\n"
                     "  --version      show the version\n"
                     "The disc needed is Wild Arms 3 for PlayStation 2, USA release, SCUS-97203."), 0;
    if (flag("--version")) return print(std::string("Wild Arms 3 Recompiled ") + WA3_VERSION), 0;

    wa3::Setup setup;
    setup.program_dir = program_file().parent_path();
    read_choices(setup.disc, setup.folder);
    if (setup.folder.empty()) setup.folder = utf8(default_folder());
    const std::string data = absolute(value("--data")), rom = absolute(value("--rom"));
    if (!data.empty()) setup.folder = data;
    if (!rom.empty()) setup.disc = rom;
    const bool no_launcher = flag("--no-launcher");
    if (flag("--prepare")) return prepare(setup.disc, setup.folder, wa3::Builder(setup.program_dir, ps2::os::path(setup.folder)));

    std::string why;
    if (no_launcher) {
        if (const auto state = wa3::check_image(setup.disc, why); state != wa3::DiscState::ok) {
            std::fprintf(stderr, "[setup] %s: %s\n", setup.disc.c_str(), why.c_str());
            return state == wa3::DiscState::unreadable ? 2 : 3;
        }
        setup.build_and_play = !wa3::Builder(setup.program_dir, ps2::os::path(setup.folder)).up_to_date();
    }
    for (bool show = !no_launcher || setup.build_and_play;; show = true) {
        if (show) {
            const wa3::SetupResult result = wa3::run_setup(setup);
            if (result == wa3::SetupResult::no_window) return std::fprintf(stderr, "[setup] this needs a screen; --prepare builds without one\n"), 1;
            if (data.empty() && rom.empty()) write_choices(setup.disc, setup.folder);  // (a launcher that names them keeps them itself)
            if (result == wa3::SetupResult::quit) return no_launcher ? 4 : 0;
        }
        const wa3::Builder builder(setup.program_dir, ps2::os::path(setup.folder));
        if (load_game_library(utf8(builder.library()), why)) break;
        std::fprintf(stderr, "[setup] the game code cannot be loaded: %s\n", why.c_str());
        if (no_launcher) return 5;
        std::error_code ec;
        fs::remove(builder.library(), ec);  // so that it is built again
        setup.message = "The built game can't be loaded. Build it again.";
    }

    const fs::path folder = ps2::os::path(setup.folder);
    // Everything was translated before the first start: the engine's translators for code found while playing stay off.
    for (const auto &[name, v] : {std::pair{"PS2_EE_LIVE", "0"}, {"PS2_VU_LIVE", "0"}, {"PS2_RECORD", "0"}, {"PS2_WINDOW_TITLE", "Wild Arms 3 Recompiled"}})
        if (ps2::os::env(name).empty()) ps2::os::set_env(name, v);
    wa3::start_achievements();
    std::vector<std::string> host = {args[0], "--disc", setup.disc, "--game-dir", setup.folder, "--memcard", utf8(folder / "memcard.ps2")};
    const bool headless = std::find(args.begin(), args.end(), "--headless") != args.end();  // for tests
    if (!headless) host.push_back("--window");
    for (std::size_t i = 1; i < args.size(); ++i)
        if (args[i] != "--headless") host.push_back(args[i]);
    std::vector<char *> argv;
    for (std::string &a : host) argv.push_back(a.data());
    argv.push_back(nullptr);
    return ps2_host_main(static_cast<int>(host.size()), argv.data());
}

}  // namespace

int main(int argc, char **argv) {
    std::vector<std::string> args(argv, argv + argc);
#ifdef _WIN32
    ps2_connect_output();
    int n = 0;
    if (wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &n)) {  // argv is in the ANSI code page
        args.clear();
        for (int i = 0; i < n; ++i) args.push_back(utf8(wide[i]));
        LocalFree(wide);
    }
#endif
    return start(std::move(args));
}
