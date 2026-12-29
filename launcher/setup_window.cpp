#include "setup_window.hpp"

#include "canvas.hpp"
#include "file_dialog.hpp"
#include "game_disc.hpp"
#include "ps2/os.hpp"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using ps2::os::utf8;

namespace quickmenu {  // canvas.hpp's drawing is local to each file, in this namespace
namespace {

using namespace wa3;

constexpr const char *kDiscNeeded = "Wild Arms 3 for PlayStation 2, USA release, SCUS-97203, as an .iso or .chd";
constexpr Color kNight{7, 14, 27}, kDeep{4, 7, 14}, kSoftText{190, 200, 218}, kHint{128, 141, 166}, kDust{84, 55, 50}, kError{255, 150, 128}, kGood{143, 220, 170};
constexpr const char *kButtonA = "\xE2\x86\xA7", *kButtonB = "\xE2\x86\xA6", *kCross = "\xE2\x87\xA3", *kCircle = "\xE2\x87\xA2";
constexpr float kRowHeight = 56, kFileRow = 40;
constexpr int kFileRows = 10;

enum Item { kPlay, kDisc, kFolder, kQuit, kItems };
enum class Screen { home, files, building };

struct File {
    std::string name;
    fs::path path;
    enum { use_folder, up, folder, disc } kind;
};

class Window {
public:
    explicit Window(Setup &s) : s_(s) {}
    ~Window() {
        if (worker_.joinable()) progress_->cancel = true, worker_.join();
        for (SDL_GameController *c : pads_) SDL_GameControllerClose(c);
        if (texture_) SDL_DestroyTexture(texture_);
        if (renderer_) SDL_DestroyRenderer(renderer_);
        if (window_) SDL_DestroyWindow(window_);
    }

    SetupResult run() {
        SDL_DisplayMode mode{};
        SDL_GetDesktopDisplayMode(0, &mode);
        const int h = std::clamp(mode.h ? mode.h * 2 / 3 : 720, 480, 1440), w = std::min(h * 16 / 9, mode.w ? mode.w : 1280);
        window_ = SDL_CreateWindow("Wild Arms 3 Recompiled", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        if (window_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_PRESENTVSYNC);
        if (window_ && !renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
        if (!renderer_) return SetupResult::no_window;
        SDL_SetWindowMinimumSize(window_, 640, 360);
        look_at_disc();
        look_at_folder();
        if (!s_.message.empty()) say(s_.message, true);
        if (s_.build_and_play) start_building();
        else if (s_.disc.empty()) selected_ = kDisc;
        script_ = ps2::os::env("WA3_SETUP_KEYS");
        while (!result_) {
            SDL_Event e;
            if (SDL_WaitEventTimeout(&e, screen_ == Screen::building ? 60 : 150)) do handle(e);
                while (!result_ && SDL_PollEvent(&e));
            run_script();
            check_dialog();
            check_building();
            hold_direction();
            if (!result_ && (dirty_ || screen_ == Screen::building)) draw();
        }
        return *result_;
    }

private:
    // --- what is chosen ---

    void say(const std::string &text, bool error) { message_ = text, message_is_error_ = error, dirty_ = true; }

    void look_at_disc() {
        disc_ok_ = false;
        disc_problem_.clear();
        if (!s_.disc.empty()) disc_ok_ = check_image(s_.disc, disc_problem_) == DiscState::ok;
    }
    void look_at_folder() { built_ = !s_.folder.empty() && Builder(s_.program_dir, ps2::os::path(s_.folder)).up_to_date(); }

    void choose_disc(const std::string &path) {
        s_.disc = path;
        look_at_disc();
        say(disc_problem_, true);
        if (disc_ok_) selected_ = kPlay;
    }

    void choose_folder(const std::string &path) {
        fs::path p = ps2::os::path(path);
        std::error_code ec;
        // A folder with other things in it gets a folder of the game's own.
        if (fs::is_directory(p, ec) && !fs::is_empty(p, ec) && !fs::exists(p / "game", ec) && !fs::exists(p / "keys.ini", ec)) p /= "Wild Arms 3 Recompiled";
        s_.folder = utf8(p);
        look_at_folder();
        say("", false);
        selected_ = disc_ok_ ? kPlay : kDisc;
    }

    std::string start_folder(bool folder) const {
        std::error_code ec;
        fs::path p = folder ? ps2::os::path(s_.folder) : ps2::os::path(s_.disc).parent_path();
        while (!p.empty() && !fs::is_directory(p, ec) && p != p.parent_path()) p = p.parent_path();
        if (p.empty() || !fs::is_directory(p, ec)) p = ps2::os::path(home_folder());
        return utf8(p);
    }
    static std::string home_folder() {
#ifdef _WIN32
        const std::string h = ps2::os::env("USERPROFILE");
        return h.empty() ? "C:\\" : h;
#else
        const std::string h = ps2::os::env("HOME");
        return h.empty() ? "/" : h;
#endif
    }

    void ask(bool folder) {
        asking_folder_ = folder;
        say("", false);
        if (device_ != Device::keyboard) return browse(ps2::os::path(start_folder(folder)));  // no mouse at hand: the list in this window
        dialog_ = open_dialog(folder, folder ? "Choose the game folder" : "Choose your Wild Arms 3 (USA) disc image", start_folder(folder));
    }
    void check_dialog() {
        if (!dialog_ || !dialog_->finished) return;
        const auto d = std::move(dialog_);
        dialog_ = nullptr;
        dirty_ = true;
        SDL_RaiseWindow(window_);
        if (!d->available) return browse(ps2::os::path(start_folder(asking_folder_)));
        if (!d->path.empty()) asking_folder_ ? choose_folder(d->path) : choose_disc(d->path);
    }

    void browse(const fs::path &where) {
        std::error_code ec;
        std::vector<File> list;
        fs::directory_iterator it(where, fs::directory_options::skip_permission_denied, ec);
        if (ec) return say("That folder can't be opened.", true);
        for (const fs::directory_iterator end; !ec && it != end; it.increment(ec)) {
            const std::string name = utf8(it->path().filename());
            std::error_code e2;
            if (name.empty() || name[0] == '.' || name[0] == '$') continue;
            if (it->is_directory(e2)) list.push_back({name, it->path(), File::folder});
            else if (std::string end4 = name.size() > 4 ? name.substr(name.size() - 4) : ""; !asking_folder_ && (upper(end4) == ".ISO" || upper(end4) == ".CHD")) list.push_back({name, it->path(), File::disc});
        }
        std::sort(list.begin(), list.end(), [](const File &a, const File &b) { return a.kind != b.kind ? a.kind > b.kind : upper(a.name) < upper(b.name); });
        std::vector<File> head;
        if (asking_folder_) head.push_back({"Use this folder", where, File::use_folder});
        if (where.has_parent_path() && where != where.parent_path()) head.push_back({"Up", where.parent_path(), File::up});
#ifdef _WIN32
        else
            for (char c = 'A'; c <= 'Z'; ++c)
                if (const fs::path drive = std::string(1, c) + ":\\"; drive != where && fs::exists(drive, ec)) head.push_back({std::string(1, c) + ":", drive, File::folder});
#endif
        const std::size_t first = head.size();
        list.insert(list.begin(), head.begin(), head.end());
        files_ = std::move(list);
        where_ = where;
        file_ = static_cast<int>(asking_folder_ || files_.size() <= first ? 0 : first);
        top_ = 0;
        screen_ = Screen::files;
        dirty_ = true;
    }

    void start_building() {
        message_.clear();
        progress_ = std::make_unique<BuildProgress>();
        progress_->say("Starting");
        screen_ = Screen::building;
        began_ = std::chrono::steady_clock::now();
        std::error_code ec;
        fs::create_directories(ps2::os::path(s_.folder), ec);
        worker_ = std::thread([b = Builder(s_.program_dir, ps2::os::path(s_.folder)), disc = s_.disc, p = progress_.get()] { b.build(disc, *p); });
    }
    void check_building() {
        if (screen_ != Screen::building || !progress_->finished) return;
        worker_.join();
        const std::string error = progress_->error;
        screen_ = Screen::home;
        look_at_folder();
        selected_ = kPlay;
        if (error.empty() && s_.build_and_play) result_ = SetupResult::play;
        else if (error.empty()) say("Your game is ready.", false);
        else if (s_.build_and_play && progress_->cancel) result_ = SetupResult::quit;
        else say(error, !progress_->cancel);
        s_.build_and_play = false;
        if (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) return;
        SDL_FlashWindow(window_, SDL_FLASH_UNTIL_FOCUSED);
    }

    // --- input ---

    void move(int step) {
        dirty_ = true;
        if (screen_ == Screen::home) selected_ = (selected_ + step + kItems) % kItems;
        if (screen_ == Screen::files) {
            const int n = static_cast<int>(files_.size());
            file_ = std::abs(step) == 1 ? (file_ + step + n) % n : std::clamp(file_ + step, 0, n - 1);
            top_ = std::clamp(top_, file_ - kFileRows + 1, file_);
        }
    }
    void choose() {
        dirty_ = true;
        if (dialog_) return;
        if (screen_ == Screen::files) {
            const File f = files_[static_cast<std::size_t>(file_)];
            if (f.kind == File::up || f.kind == File::folder) return browse(f.path);
            screen_ = Screen::home;
            f.kind == File::disc ? choose_disc(utf8(f.path)) : choose_folder(utf8(f.path));
            return;
        }
        if (screen_ != Screen::home) return;
        switch (selected_) {
        case kPlay:
            if (!disc_ok_) {
                if (s_.disc.empty()) ask(false);
                else say(disc_problem_, true);
            } else if (built_) result_ = SetupResult::play;
            else start_building();
            break;
        case kDisc: ask(false); break;
        case kFolder: ask(true); break;
        default: result_ = SetupResult::quit;
        }
    }
    void back() {
        dirty_ = true;
        if (screen_ == Screen::building) progress_->cancel = true;
        else if (screen_ == Screen::files) screen_ = Screen::home;
        else if (selected_ == kQuit) result_ = SetupResult::quit;
        else selected_ = kQuit;
    }

    void key(SDL_Keycode k) {
        switch (k) {
        case SDLK_UP: case SDLK_w: move(-1); break;
        case SDLK_DOWN: case SDLK_s: move(1); break;
        case SDLK_PAGEUP: move(-kFileRows); break;
        case SDLK_PAGEDOWN: move(kFileRows); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: choose(); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: back(); break;
        default: break;
        }
    }

    void handle(const SDL_Event &e) {
        switch (e.type) {
        case SDL_QUIT:
            if (progress_) progress_->cancel = true;
            result_ = SetupResult::quit;
            break;
        case SDL_WINDOWEVENT: dirty_ = true; break;
        case SDL_KEYDOWN:
            device_ = Device::keyboard;
            if (e.key.keysym.sym == SDLK_F11 || (e.key.keysym.sym == SDLK_RETURN && e.key.keysym.mod & KMOD_ALT)) {
                SDL_SetWindowFullscreen(window_, SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                break;
            }
            key(e.key.keysym.sym);
            break;
        case SDL_CONTROLLERDEVICEADDED:
            if (SDL_GameController *c = SDL_GameControllerOpen(e.cdevice.which)) pads_.push_back(c);
            break;
        case SDL_CONTROLLERBUTTONDOWN: {
            SDL_GameController *c = SDL_GameControllerFromInstanceID(e.cbutton.which);
            const SDL_GameControllerType t = SDL_GameControllerGetType(c);
            device_ = t == SDL_CONTROLLER_TYPE_PS3 || t == SDL_CONTROLLER_TYPE_PS4 || t == SDL_CONTROLLER_TYPE_PS5 ? Device::playstation : Device::xbox;
            dirty_ = true;
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) move(-1);
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) move(1);
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) choose();
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_B) back();
            break;
        }
        case SDL_CONTROLLERAXISMOTION:
            if (e.caxis.axis != SDL_CONTROLLER_AXIS_LEFTY) break;
            if (const int d = e.caxis.value > 18000 ? 1 : e.caxis.value < -18000 ? -1 : 0; d != stick_) {
                stick_ = d;
                stick_next_ = SDL_GetTicks() + 400;
                if (d) device_ = device_ == Device::keyboard ? Device::xbox : device_, move(d);
            }
            break;
        case SDL_MOUSEMOTION: point(e.motion.x, e.motion.y, false); break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) device_ = Device::keyboard, point(e.button.x, e.button.y, true);
            break;
        case SDL_MOUSEWHEEL:
            if (screen_ == Screen::files) top_ = std::clamp(top_ - 3 * e.wheel.y, 0, std::max(0, static_cast<int>(files_.size()) - kFileRows)), dirty_ = true;
            break;
        case SDL_DROPFILE: {
            const std::string path = e.drop.file;
            SDL_free(e.drop.file);
            std::error_code ec;
            if (screen_ == Screen::building) break;
            screen_ = Screen::home;
            fs::is_directory(ps2::os::path(path), ec) ? choose_folder(path) : choose_disc(path);
            break;
        }
        default: break;
        }
    }
    void hold_direction() {
        if (!stick_ || SDL_GetTicks() < stick_next_) return;
        move(stick_);
        stick_next_ = SDL_GetTicks() + 120;
    }

    void point(int px, int py, bool click) {
        int ww = 1, wh = 1;
        SDL_GetWindowSize(window_, &ww, &wh);
        const float x = static_cast<float>(px) * width_ / static_cast<float>(ww), y = static_cast<float>(py) * 720.0f / static_cast<float>(wh);
        for (const Spot &s : spots_) {
            if (x < s.x || x >= s.x + s.w || y < s.y || y >= s.y + s.h) continue;
            if (s.index < 0) {
                if (click) back();
                return;
            }
            int &at = screen_ == Screen::files ? file_ : selected_;
            if (at != s.index) at = s.index, dirty_ = true;
            if (click) choose();
            return;
        }
    }

    // For tests: WA3_SETUP_KEYS="down enter wait esc" presses keys, one every half second.
    void run_script() {
        if (script_.empty() || SDL_GetTicks() < script_next_) return;
        script_next_ = SDL_GetTicks() + 500;
        const std::size_t end = std::min(script_.find(' '), script_.size());
        const std::string word = script_.substr(0, end);
        script_.erase(0, end + 1);
        if (word == "down") key(SDLK_DOWN);
        if (word == "up") key(SDLK_UP);
        if (word == "enter") key(SDLK_RETURN);
        if (word == "esc") key(SDLK_ESCAPE);
        if (word == "pad") device_ = Device::xbox, dirty_ = true;
        if (word == "built" && screen_ == Screen::building) script_ = "built " + script_;  // waits for the end of the building
    }

    // --- drawing ---

    struct Spot {
        int index;
        float x, y, w, h;
    };

    // the middle of a long path is left out
    static std::string fitted(const Canvas &c, const std::string &s, float size, float room) {
        if (c.width(s, size) <= room) return s;
        std::vector<std::string> letters;
        for (std::size_t i = 0; i < s.size();) {
            const unsigned char b = static_cast<unsigned char>(s[i]);
            const std::size_t n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
            letters.push_back(s.substr(i, n));
            i += n;
        }
        std::string head, tail;
        for (std::size_t a = 0, b = letters.size(); a < b;) {
            if (c.width(head + letters[a] + "..." + tail, size) > room) break;
            head += letters[a++];
            for (int k = 0; k < 2 && a < b; ++k) {  // more of the end, which tells the files apart
                if (c.width(head + "..." + letters[b - 1] + tail, size) > room) break;
                tail = letters[--b] + tail;
            }
        }
        return head + "..." + tail;
    }

    void background(Canvas &c) {
        const float w = width_;
        c.box(0, 0, w, 720, kNight);
        c.box(0, 0, w, 22, kDeep);
        c.box(0, 144, w, 106, {11, 23, 45});
        c.box(0, 250, w, 60, {14, 29, 56});
        c.box(0, 310, w, 90, {17, 34, 63});
        c.box(0, 400, w, 58, {22, 41, 76});
        c.box(0, 458, w, 26, kDust);
        c.box(0, 690, w, 30, kDeep);
    }

    void footer(Canvas &c, const char *yes, const char *no) {
        c.box(0, 690, width_, 30, kDeep);
        c.text(12, 705, std::string("Wild Arms 3 Recompiled ") + WA3_VERSION, 13, kSoftText);
        float x = width_ - 14;
        const auto hint = [&](const char *button, const char *symbol, const char *what) {
            x -= c.width(what, 13);
            c.text(x, 705, what, 13, kHint);
            x -= 7;
            if (device_ == Device::keyboard) {
                const float w = c.width(button, 11, kBold) + 12;
                x -= w;
                c.frame(x, 696, w, 18, kFaint, 4, 1);
                c.text(x + 6, 705, button, 11, kSoftText, kBold);
            } else {
                x -= c.width(symbol, 19, kSymbols);
                c.text(x, 705, symbol, 19, kSoftText, kSymbols);
            }
            x -= 22;
        };
        const bool sony = device_ == Device::playstation;
        if (no) hint("Esc", sony ? kCircle : kButtonB, no);
        if (yes) hint("Enter", sony ? kCross : kButtonA, yes);
    }

    void draw_home(Canvas &c) {
        const float w = width_;
        background(c);
        c.centred(0, 104, w, "Wild Arms 3", 58, kWhite, kBold, 5);
        c.centred(0, 176, w, "RECOMPILED", 16, kGold, kBold, 7);
        const char *names[] = {built_ || !disc_ok_ ? "Play" : "Build the Game", "Disc Image", "Game Folder", "Quit"};
        const float top = 232;
        for (int i = 0; i < kItems; ++i) {
            const float y = top + static_cast<float>(i) * kRowHeight;
            if (i == selected_) {
                c.box(0, y, w, kRowHeight, {255, 255, 255, 26});
                c.box(0, y, 4, kRowHeight, kGold);
            }
            c.centred(0, y + kRowHeight / 2, w, names[i], 29, i == selected_ ? kWhite : kSoftText, kRegular, 2);
            spots_.push_back({i, 0, y, w, kRowHeight});
        }
        std::string hint;
        switch (selected_) {
        case kPlay:
            hint = !disc_ok_ ? "Choose your disc image first." : built_ ? "Start the game." : "Turns the code on your disc into a program for this PC. This happens once.";
            break;
        case kDisc: hint = "The .iso or .chd you made of your own disc. You can also drop it on this window."; break;
        case kFolder: hint = "The game is built here, about 60 MB. Your saves and settings are kept here too."; break;
        default: hint = "Close this window.";
        }
        if (dialog_) hint = "Choose in the window that opened.";
        if (!message_.empty()) c.centred(0, 506, w, message_, 16, message_is_error_ ? kError : kGood, kBold);
        c.centred(0, message_.empty() ? 518 : 534, w, hint, 15, kHint);
        const float left = std::max(40.0f, w / 2 - 380), room = std::min(w - 80, 760.0f);
        const auto line = [&](float y, const char *what, const std::string &value, const char *state, Color state_color) {
            c.text(left, y, what, 14, kHint);
            const float right = *state ? c.width(state, 14, kBold) + 16 : 0;
            c.text(left + 110, y, fitted(c, value, 14, room - 110 - right), 14, kSoftText);
            if (*state) c.text(left + room - right + 16, y, state, 14, state_color, kBold);
        };
        c.box(left, 564, room, 1, kLine);
        c.text(left, 588, "Disc needed", 14, kGold, kBold);
        c.text(left + 110, 588, kDiscNeeded, 14, kWhite, kBold);
        line(616, "Disc image", s_.disc.empty() ? "none yet" : s_.disc, s_.disc.empty() ? "" : disc_ok_ ? "USA" : "Not usable", disc_ok_ ? kGood : kError);
        line(644, "Game folder", s_.folder, built_ ? "Built" : "Not built yet", built_ ? kGood : kHint);
        footer(c, "Select", "Quit");
    }

    void draw_files(Canvas &c) {
        const float w = width_, left = std::max(40.0f, w / 2 - 440), room = std::min(w - 80, 880.0f);
        c.box(0, 0, w, 720, kNight);
        c.box(0, 0, w, 124, {11, 23, 45});
        c.text(left, 50, asking_folder_ ? "Game folder" : "Disc image", 32, kWhite, kBold, 2);
        c.text(left, 92, fitted(c, utf8(where_), 15, room), 15, kGold);
        for (int i = top_; i < std::min(top_ + kFileRows, static_cast<int>(files_.size())); ++i) {
            const File &f = files_[static_cast<std::size_t>(i)];
            const float y = 146 + static_cast<float>(i - top_) * (kFileRow + 10);
            if (i == file_) c.box(left - 14, y, room + 28, kFileRow + 6, {255, 255, 255, 26}, 6), c.box(left - 14, y, 4, kFileRow + 6, kGold);
            const bool folder = f.kind == File::folder;
            c.text(left, y + 23, fitted(c, f.name, 20, room - 100), 20, i == file_ ? kWhite : kSoftText, f.kind == File::use_folder ? kBold : kRegular);
            if (folder) c.text(left + room - 50, y + 23, "folder", 13, kFaint);
            spots_.push_back({i, left - 14, y, room + 28, kFileRow + 6});
        }
        if (static_cast<int>(files_.size()) > kFileRows) {
            const float all = static_cast<float>(files_.size()), h = 500;
            c.box(left + room + 24, 146, 4, h, kTrack, 2);
            c.box(left + room + 24, 146 + h * static_cast<float>(top_) / all, 4, h * kFileRows / all, kSoft, 2);
        }
        if (files_.size() <= 1 && !asking_folder_) c.text(left, 220, "No disc images here.", 16, kHint);
        if (!asking_folder_) c.text(left, 670, std::string("Disc needed: ") + kDiscNeeded, 14, kGold);
        footer(c, "Select", "Back");
    }

    void draw_building(Canvas &c) {
        const float w = width_, bar = std::min(720.0f, w - 80), left = (w - bar) / 2, done = std::clamp(progress_->fraction.load(), 0.0f, 1.0f);
        const int s = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - began_).count());
        c.box(0, 0, w, 720, kDeep);
        c.centred(0, 268, w, "Building your game", 34, kWhite, kBold, 1);
        char text[64];
        std::snprintf(text, sizeof text, " \xC2\xB7 %d%%", static_cast<int>(done * 100));
        c.centred(0, 322, w, progress_->cancel ? "Stopping" : progress_->text() + text, 19, kText);
        c.box(left, 356, bar, 12, kTrack, 6);
        if (done > 0) c.box(left, 356, std::max(12.0f, bar * done), 12, kGold, 6);
        c.centred(0, 398, w, "The code on your disc is being turned into a program for this PC. This happens once", 16, kHint);
        c.centred(0, 420, w, "and takes a few minutes, depending on your processor.", 16, kHint);
        std::snprintf(text, sizeof text, "%d:%02d", s / 60, s % 60);
        c.centred(0, 462, w, text, 15, kFaint);
        footer(c, nullptr, "Cancel");
        spots_.push_back({-1, w - 120, 690, 120, 30});
    }

    void draw() {
        dirty_ = false;
        int w = 0, h = 0;
        SDL_GetRendererOutputSize(renderer_, &w, &h);
        if (w < 16 || h < 16) return;
        if (!texture_ || picture_.width != w || picture_.height != h) {
            if (texture_) SDL_DestroyTexture(texture_);
            texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            picture_.width = w, picture_.height = h;
        }
        picture_.rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0xFF000000u);
        const float unit = static_cast<float>(h) / 720.0f;
        width_ = static_cast<float>(w) / unit;
        Canvas c(picture_, unit);
        spots_.clear();
        if (screen_ == Screen::home) draw_home(c);
        else if (screen_ == Screen::files) draw_files(c);
        else draw_building(c);
        SDL_UpdateTexture(texture_, nullptr, picture_.rgba.data(), w * 4);
        SDL_RenderClear(renderer_);
        SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
        SDL_RenderPresent(renderer_);
    }

    Setup &s_;
    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
    SDL_Texture *texture_ = nullptr;
    Picture picture_;
    float width_ = 1280;  // of the window in dp; its height is 720
    std::vector<Spot> spots_;
    std::vector<SDL_GameController *> pads_;
    Device device_ = Device::keyboard;
    Screen screen_ = Screen::home;
    std::optional<SetupResult> result_;
    bool dirty_ = true, disc_ok_ = false, built_ = false, message_is_error_ = false, asking_folder_ = false;
    std::string message_, disc_problem_, script_;
    Uint32 script_next_ = 1000, stick_next_ = 0;
    int stick_ = 0, selected_ = kPlay, file_ = 0, top_ = 0;
    std::vector<File> files_;
    fs::path where_;
    std::shared_ptr<FileDialog> dialog_;
    std::unique_ptr<BuildProgress> progress_;
    std::thread worker_;
    std::chrono::steady_clock::time_point began_;
};

}  // namespace
}  // namespace quickmenu

namespace wa3 {

SetupResult run_setup(Setup &setup) {
    SDL_SetHint(SDL_HINT_APP_NAME, "Wild Arms 3 Recompiled");
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "[setup] no window: %s\n", SDL_GetError());
        return SetupResult::no_window;
    }
    SetupResult result;
    {
        quickmenu::Window window(setup);
        result = window.run();
    }
    SDL_Quit();
    return result;
}

}  // namespace wa3
