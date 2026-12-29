// 1. reads the game's program, its overlays and its vector programs from the player's disc image (game_disc.cpp)
// 2. builder/eerecomp and builder/vurecomp turn them into C++
// 3. builder/zig compiles that and builder/gamelib into game/wa3_game.so or .dll
// A stamp beside it names everything it was made from, so it is built again only when this program changes. The rest is deleted.
#include "builder.hpp"

#include "game_disc.hpp"
#include "game_library.hpp"
#include "ps2/os.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

namespace fs = std::filesystem;

namespace wa3 {
namespace {

using ps2::os::utf8;

#ifdef _WIN32
constexpr const char *kExe = ".exe";
constexpr bool kWindowsProgram = true;
#else
constexpr const char *kExe = "";
constexpr bool kWindowsProgram = false;
#endif
// For testing the Windows program under Wine, where zig may not run: WA3_BUILD_FOR=windows lets the Linux program build the .dll.
bool for_windows() { return kWindowsProgram || ps2::os::env("WA3_BUILD_FOR") == "windows"; }
const char *target() { return for_windows() ? "x86_64-windows-gnu" : "x86_64-linux-gnu.2.31"; }
const char *library_name() { return for_windows() ? "wa3_game.dll" : "wa3_game.so"; }
constexpr const char *kStampName = "wa3_game.stamp", *kCancelled = "Cancelled.";
constexpr const char *kFlags[] = {"-mcpu=x86_64_v3", "-std=gnu++20", "-O2", "-DNDEBUG", "-DPS2_GPU", "-DPS2_GAME_CODE", "-g0", "-w", "-fno-sanitize=all",
                                  "-fno-stack-protector", "-ffp-contract=off", "-fvisibility=hidden", "-funwind-tables"};

// A Windows library is made without zig's own driver, by the clang and the lld in it: builder/winlibs has the C and C++ libraries ready
// (tools/make_winlibs.sh), and nothing goes through zig's cache, which needs a file lock that Wine and Proton do not have. The arguments
// are the ones zig gives them (ZIG_VERBOSE_CC=1, ZIG_VERBOSE_LINK=1).
std::vector<std::string> windows_compiler(const fs::path &zig) {
    std::vector<std::string> a = {utf8(zig), "clang", "--no-default-config", "-target", "x86_64-unknown-windows-gnu", "-fno-lto", "-fhosted", "-nostdinc", "-nostdinc++",
        "-D__MSVCRT_VERSION__=0xE00", "-D_WIN32_WINNT=0x0a00", "-D__CRT__NO_INLINE", "-D_LIBCPP_ABI_VERSION=1", "-D_LIBCPP_ABI_NAMESPACE=__1", "-D_LIBCPP_HAS_THREADS=1",
        "-D_LIBCPP_HAS_MONOTONIC_CLOCK", "-D_LIBCPP_HAS_TERMINAL", "-D_LIBCPP_HAS_MUSL_LIBC=0", "-D_LIBCXXABI_DISABLE_VISIBILITY_ANNOTATIONS",
        "-D_LIBCPP_DISABLE_VISIBILITY_ANNOTATIONS", "-D_LIBCPP_HAS_VENDOR_AVAILABILITY_ANNOTATIONS=0", "-D_LIBCPP_HAS_FILESYSTEM=1", "-D_LIBCPP_HAS_RANDOM_DEVICE",
        "-D_LIBCPP_HAS_LOCALIZATION", "-D_LIBCPP_HAS_UNICODE", "-D_LIBCPP_HAS_WIDE_CHARACTERS", "-D_LIBCPP_HAS_NO_STD_MODULES", "-D_LIBCPP_PSTL_BACKEND_SERIAL",
        "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_NONE", "-D_LIBCPP_ASSERTION_SEMANTIC_DEFAULT=_LIBCPP_ASSERTION_SEMANTIC_IGNORE",
        "-fno-omit-frame-pointer", "-fno-asynchronous-unwind-tables", "-Wno-pragma-pack"};
    const fs::path lib = zig.parent_path() / "lib";
    for (const char *d : {"libcxx/include", "libcxxabi/include", "include", "libc/include/x86_64-windows-gnu", "libc/include/generic-mingw",
                          "libc/include/x86_64-windows-any", "libc/include/any-windows-any", "libunwind/include"})
        a.insert(a.end(), {"-isystem", utf8(lib / d)});
    for (const char *f : kFlags) a.push_back(std::string(f) == "-mcpu=x86_64_v3" ? "-march=x86-64-v3" : f);
    return a;
}
std::vector<std::string> windows_linker(const fs::path &zig, const fs::path &made, const fs::path &objects) {
    return {utf8(zig), "lld-link", "-lldmingw", "-ERRORLIMIT:0", "-NOLOGO", "-BASE:6442450944", "-BUILD-ID:NO", "-MACHINE:X64", "-DLL", "-BREPRO", "-OUT:" + utf8(made),
            "-ALTERNATENAME:__image_base__=__ImageBase", "@" + utf8(objects)};
}

std::string read_text(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

bool write_text(const fs::path &p, const std::string &text) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
    f.close();
    return static_cast<bool>(f);
}

// Runs a program without a window, its output added to `log`. Its exit code, -1 when it could not start or was cancelled.
int run(const std::vector<std::string> &args, const fs::path &log, const fs::path &cache, const std::atomic<bool> &cancel) {
#ifdef _WIN32
    std::wstring line;
    for (const std::string &arg : args) {
        if (!line.empty()) line += L' ';
        line += L'"';
        std::size_t slashes = 0;
        for (const wchar_t c : ps2::os::path(arg).wstring()) {
            if (c == L'\\') {
                ++slashes;
                continue;
            }
            line.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
            slashes = 0;
            line += c;
        }
        line.append(slashes * 2, L'\\');
        line += L'"';
    }
    SetEnvironmentVariableW(L"ZIG_GLOBAL_CACHE_DIR", cache.c_str());
    SetEnvironmentVariableW(L"ZIG_LOCAL_CACHE_DIR", cache.c_str());
    static const HANDLE job = [] {  // everything started here ends with this program, or when it is cancelled
        const HANDLE j = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info, sizeof info);
        return j;
    }();
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    const HANDLE out = CreateFileW(log.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    const HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = si.hStdError = out;
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi);
    if (ok) AssignProcessToJobObject(job, pi.hProcess);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (!ok) return -1;
    while (WaitForSingleObject(pi.hProcess, 50) == WAIT_TIMEOUT)
        if (cancel) TerminateJobObject(job, 1);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return cancel ? -1 : static_cast<int>(code);
#else
    std::vector<std::string> env;
    for (char **e = environ; *e; ++e)
        if (const std::string s = *e; !s.starts_with("LD_LIBRARY_PATH=") && !s.starts_with("ZIG_")) env.push_back(s);  // an AppImage's own libraries are not for the compiler
    env.push_back("ZIG_GLOBAL_CACHE_DIR=" + cache.string());
    env.push_back("ZIG_LOCAL_CACHE_DIR=" + cache.string());
    std::vector<char *> envp, argv;
    for (std::string &e : env) envp.push_back(e.data());
    envp.push_back(nullptr);
    for (const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&files, 1, log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&files, 1, 2);
    posix_spawnattr_t attributes;  // a process group of its own: cancelling reaches what zig starts, too
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attributes, 0);
    pid_t pid = 0;
    const int error = posix_spawn(&pid, argv[0], &files, &attributes, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&attributes);
    if (error != 0) return -1;
    setpriority(PRIO_PGRP, static_cast<id_t>(pid), 5);
    int status = 0;
    for (bool killed = false;;) {
        const pid_t got = waitpid(pid, &status, WNOHANG);
        if (got == pid) break;
        if (got < 0 && errno != EINTR) return -1;
        if (cancel && !killed) kill(-pid, SIGKILL), killed = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return !cancel && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

// Memory that can be used now, in MB (0: not known).
std::uint64_t free_memory_mb() {
#ifdef _WIN32
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    return GlobalMemoryStatusEx(&m) ? m.ullAvailPhys >> 20 : 0;
#else
    std::ifstream f("/proc/meminfo");
    for (std::string l; std::getline(f, l);)
        if (l.starts_with("MemAvailable:")) return std::strtoull(l.c_str() + 13, nullptr, 10) >> 10;
    return 0;
#endif
}

}  // namespace

Builder::Builder(const fs::path &program_dir, const fs::path &data_dir) : builder_(program_dir / "builder"), work_(data_dir / "game"), log_(data_dir / "setup.log") {
    if (const std::string e = ps2::os::env("WA3_BUILDER_DIR"); !e.empty()) builder_ = ps2::os::path(e);
}

fs::path Builder::library() const { return work_ / library_name(); }

// FNV-1a over everything that decides the library: the translators, the glue, the headers, the entry points, the compiler's flags,
// and the code that finds the functions on the disc (WA3_DISC_READER: checksum of game_disc.cpp, launcher.cmake).
std::string Builder::stamp() const {
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](const std::string &s) {
        for (const unsigned char c : s) h = (h ^ c) * 1099511628211ull;
        h = (h ^ 0xFF) * 1099511628211ull;
    };
    mix(target());
    for (const char *f : kFlags) mix(f);
    mix(WA3_DISC_READER);
    std::vector<fs::path> files;
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(builder_, ec))
        if (e.is_regular_file(ec)) files.push_back(e.path());
    for (const char *dir : {"gamelib", "include", "winlibs"})
        for (fs::recursive_directory_iterator it(builder_ / dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec)) files.push_back(it->path());
    std::sort(files.begin(), files.end());
    for (const fs::path &f : files) mix(utf8(f.lexically_relative(builder_).generic_u8string())), mix(read_text(f));
    char text[64];
    std::snprintf(text, sizeof text, "wa3-game %016llx\n", static_cast<unsigned long long>(h));
    return text;
}

bool Builder::up_to_date() const {
    std::error_code ec;
    return fs::is_regular_file(library(), ec) && read_text(work_ / kStampName) == stamp();
}

void Builder::build(const std::string &disc, BuildProgress &p) const {
    const auto start = std::chrono::steady_clock::now();
    p.error = steps(disc, p);
    if (p.cancel) p.error = kCancelled;
    std::error_code ec;
    if (!p.error.empty() && ps2::os::env("WA3_KEEP").empty())
        for (const char *d : {"disc", "generated", "obj", "zig-cache"}) fs::remove_all(work_ / d, ec);
    char line[160];
    std::snprintf(line, sizeof line, "[setup] %s after %.1f s\n", p.error.empty() ? "built" : p.error.c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    std::fputs(line, stderr);
    std::ofstream(log_, std::ios::app | std::ios::binary) << line;
    p.finished = true;
}

std::string Builder::steps(const std::string &disc, BuildProgress &p) const {
    std::error_code ec;
    const fs::path in = work_ / "disc", gen = work_ / "generated", obj = work_ / "obj", cache = work_ / "zig-cache";
    const fs::path zig = builder_ / "zig" / (std::string("zig") + kExe), eerecomp = builder_ / (std::string("eerecomp") + kExe), vurecomp = builder_ / (std::string("vurecomp") + kExe);
    for (const fs::path &tool : {zig, eerecomp, vurecomp})
        if (!fs::exists(tool, ec)) return "Part of this program is missing (" + utf8(tool) + "). Unpack the whole download again.";
    fs::create_directories(work_, ec);
    if (ec) return "Can't write to " + utf8(work_) + ". Choose another folder.";
    if (const auto space = fs::space(work_, ec); !ec && space.available < 1500ull << 20) return "Building the game needs 1.5 GB of free space in that folder.";
    fs::remove(work_ / kStampName, ec);
    fs::remove(library(), ec);
    if (ec) return "Can't replace " + utf8(library()) + ". Is the game still running?";
    for (const fs::path &d : {in, gen, obj}) {
        fs::remove_all(d, ec);
        fs::create_directories(d, ec);
        if (ec) return "Can't write to " + utf8(work_) + ". Choose another folder.";
    }
    fs::remove(log_, ec);

    p.say("Checking your disc");
    std::string why;
    if (check_image(disc, why) != DiscState::ok) return why;
    p.fraction = 0.01f;
    p.say("Reading the game code from your disc");
    if (why = extract_disc(disc, builder_ / "entries.txt", in); !why.empty()) return why;
    p.fraction = 0.02f;
    if (p.cancel) return kCancelled;

    p.say("Translating the game code");
    if (run({utf8(eerecomp), utf8(in / "boot.elf"), "--entries", utf8(in / "entries.txt"), "--overlays", utf8(in / "overlays"), "--probes", utf8(builder_ / "probes.txt"), "--out", utf8(gen)}, log_, cache, p.cancel) != 0)
        return "Translating the game code failed. setup.log in the game folder says why.";
    p.fraction = 0.04f;
    if (run({utf8(vurecomp), utf8(in / "vu1"), utf8(gen), "--vu0-dir", utf8(in / "vu0"), "--elf", utf8(in / "boot.elf")}, log_, cache, p.cancel) != 0)
        return "Translating the vector code failed. setup.log in the game folder says why.";
    p.fraction = 0.05f;

    constexpr double kFixed = 60000;  // what a file costs whatever its size, in bytes of C++
    std::vector<std::pair<std::uintmax_t, fs::path>> jobs{{0, builder_ / "gamelib" / "gamelib.cpp"}};
    for (const auto &e : fs::directory_iterator(gen, ec))
        if (e.path().extension() == ".cpp") jobs.emplace_back(e.file_size(ec), e.path());
    if (jobs.size() < 3) return "Translating the game code made nothing. setup.log in the game folder says why.";
    std::sort(jobs.begin(), jobs.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    double total = 0;
    for (const auto &j : jobs) total += static_cast<double>(j.first) + kFixed;

    p.say("Compiling the game for your PC");
    std::vector<std::string> flags = windows_compiler(zig);
    if (!for_windows()) {
        flags = {utf8(zig), "c++", "-target", target(), "-fPIC"};
        flags.insert(flags.end(), std::begin(kFlags), std::end(kFlags));
    }
    for (const fs::path &d : {builder_ / "include", gen}) flags.push_back("-I" + utf8(d));
    unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 64u);
    if (const std::uint64_t mb = free_memory_mb()) workers = std::clamp(static_cast<unsigned>(mb / 600), 1u, workers);  // a compiler takes up to about 500 MB
    std::atomic<std::size_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex lock;
    double done = 0;
    std::vector<fs::path> objects(jobs.size()), logs;
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < workers; ++t) logs.push_back(obj / ("log" + std::to_string(t) + ".txt"));
    for (unsigned t = 0; t < workers; ++t)
        pool.emplace_back([&, t] {
            for (std::size_t i; !failed && !p.cancel && (i = next++) < jobs.size();) {
                objects[i] = obj / (utf8(jobs[i].second.stem()) + ".o");
                std::vector<std::string> args = flags;
                args.insert(args.end(), {"-c", utf8(jobs[i].second), "-o", utf8(objects[i])});
                if (run(args, logs[t], cache, p.cancel) != 0) failed = true;
                std::lock_guard l(lock);
                done += static_cast<double>(jobs[i].first) + kFixed;
                p.fraction = 0.05f + 0.92f * static_cast<float>(done / total);
            }
        });
    for (std::thread &t : pool) t.join();
    {
        std::ofstream all(log_, std::ios::app | std::ios::binary);
        for (const fs::path &l : logs) all << read_text(l);
    }
    if (p.cancel) return kCancelled;
    if (failed) return "Compiling the game code failed. setup.log in the game folder says why.";

    p.say("Putting it together");
    std::string list;  // in a file: the names are too long for a Windows command line
    for (const fs::path &o : objects) list += "\"" + utf8(o.generic_u8string()) + "\"\n";
    if (for_windows()) {
        std::istringstream libs(read_text(builder_ / "winlibs" / "libs.txt"));
        for (std::string l; std::getline(libs, l);) list += "\"" + utf8((builder_ / "winlibs" / l).generic_u8string()) + "\"\n";
    }
    if (!write_text(obj / "objects.txt", list)) return "Can't write to " + utf8(work_) + ".";
    const fs::path made = work_ / (std::string("new_") + library_name());
    const std::vector<std::string> link = for_windows() ? windows_linker(zig, made, obj / "objects.txt")
                                                        : std::vector<std::string>{utf8(zig), "c++", "-target", target(), "-shared", "-s", "-o", utf8(made), "@" + utf8(obj / "objects.txt")};
    if (run(link, log_, cache, p.cancel) != 0)
        return "Linking the game code failed. setup.log in the game folder says why.";
    for (const auto &e : fs::directory_iterator(work_, ec))  // the linker's import library and symbols are of no use here
        if (e.path().extension() == ".lib" || e.path().extension() == ".pdb") fs::remove(e.path(), ec);
    fs::rename(made, library(), ec);
    if (ec) return "Can't write " + utf8(library()) + ".";
    if (ps2::os::env("WA3_KEEP").empty())
        for (const fs::path &d : {in, gen, obj, cache}) fs::remove_all(d, ec);
    if (!write_text(work_ / kStampName, stamp())) return "Can't write to " + utf8(work_) + ".";
    p.fraction = 1.0f;
    p.say("Ready");
    return {};
}

}  // namespace wa3
