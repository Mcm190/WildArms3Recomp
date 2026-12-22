#include "keymap.hpp"

#include "ps2/pace.hpp"

#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace keymap {
namespace {

struct Info {
    const char *name;     // the word in keys.ini
    const char *comment;  // the line in keys.ini
};

// One row for every Action, in the order of the enum.
constexpr Info kInfo[ActionCount] = {
    {"dpad_up", "D-pad: walking, and the choices in menus"},
    {"dpad_down", ""},
    {"dpad_left", ""},
    {"dpad_right", ""},
    {"left_up", "left stick (walking): all the way in one direction; two keys make a diagonal"},
    {"left_down", ""},
    {"left_left", ""},
    {"left_right", ""},
    {"right_up", "right stick: aiming"},
    {"right_down", ""},
    {"right_left", ""},
    {"right_right", ""},
    {"cross", "Cross: talk, confirm. Circle: dash, cancel. Square: use the tool. Triangle: the menu"},
    {"circle", ""},
    {"square", ""},
    {"triangle", ""},
    {"l1", "L1 and R1 turn the camera, L2 changes the character, R2 keeps the character"},
    {"r1", ""},
    {"l2", ""},
    {"r2", ""},
    {"l3", "the sticks pressed in"},
    {"r3", ""},
    {"start", "Start: choose a tool. Select: the map"},
    {"select", ""},
    {"roll", "for other games: while it is held, the walk keys push the right stick as well"},
    {"rage", "one key that presses L3 and R3 together"},
    {"help", "a key that shows the key card at once (none by default: F1 opens the quick menu, whose Keys entry shows the card)"},
    {"menu", "another key for the quick menu (none by default: Esc and F1 open it; on a controller: press both sticks in, L3 + R3, or the Guide button)"},
};

constexpr int kScancodes = SDL_NUM_SCANCODES;

std::string squash(const std::string &text) {
    std::string out;
    for (unsigned char c : text)
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
    return out;
}

std::string trim(const std::string &s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// every name a key or mouse button may be written with, squashed (lower case, letters and digits only) -> input
const std::map<std::string, int> &names() {
    static const std::map<std::string, int> table = [] {
        std::map<std::string, int> t;
        for (int sc = 1; sc < kScancodes; ++sc) {
            const char *name = SDL_GetScancodeName(static_cast<SDL_Scancode>(sc));
            if (name && *name && !squash(name).empty()) t.emplace(squash(name), sc);
        }
        const auto add = [&](const char *name, int input) { t[squash(name)] = input; };
        add("Ctrl", SDL_SCANCODE_LCTRL), add("Control", SDL_SCANCODE_LCTRL), add("Strg", SDL_SCANCODE_LCTRL);
        add("LCtrl", SDL_SCANCODE_LCTRL), add("RCtrl", SDL_SCANCODE_RCTRL);
        add("Shift", SDL_SCANCODE_LSHIFT), add("LShift", SDL_SCANCODE_LSHIFT), add("RShift", SDL_SCANCODE_RSHIFT);
        add("Alt", SDL_SCANCODE_LALT), add("LAlt", SDL_SCANCODE_LALT), add("RAlt", SDL_SCANCODE_RALT);
        add("Enter", SDL_SCANCODE_RETURN), add("Esc", SDL_SCANCODE_ESCAPE), add("Leertaste", SDL_SCANCODE_SPACE);
        add("KPEnter", SDL_SCANCODE_KP_ENTER), add("NumEnter", SDL_SCANCODE_KP_ENTER), add("NumpadEnter", SDL_SCANCODE_KP_ENTER);
        add("Del", SDL_SCANCODE_DELETE), add("Ins", SDL_SCANCODE_INSERT), add("PgUp", SDL_SCANCODE_PAGEUP), add("PgDn", SDL_SCANCODE_PAGEDOWN);
        add("Caps", SDL_SCANCODE_CAPSLOCK), add("Comma", SDL_SCANCODE_COMMA), add("Period", SDL_SCANCODE_PERIOD);
        add("Semicolon", SDL_SCANCODE_SEMICOLON), add("Minus", SDL_SCANCODE_MINUS), add("Plus", SDL_SCANCODE_EQUALS);
        add("Left Mouse", kMouseLeft), add("LMB", kMouseLeft), add("Mouse1", kMouseLeft), add("MouseLeft", kMouseLeft);
        add("Right Mouse", kMouseRight), add("RMB", kMouseRight), add("Mouse2", kMouseRight), add("MouseRight", kMouseRight);
        add("Middle Mouse", kMouseMiddle), add("MMB", kMouseMiddle), add("Mouse3", kMouseMiddle), add("MouseMiddle", kMouseMiddle);
        add("Wheel Click", kMouseMiddle);
        add("Mouse X1", kMouseX1), add("Mouse4", kMouseX1), add("MouseBack", kMouseX1), add("Mouse Side 1", kMouseX1);
        add("Mouse X2", kMouseX2), add("Mouse5", kMouseX2), add("MouseForward", kMouseX2), add("Mouse Side 2", kMouseX2);
        add("Wheel Up", kWheelUp), add("Mouse Wheel Up", kWheelUp), add("Wheel Down", kWheelDown), add("Mouse Wheel Down", kWheelDown);
        return t;
    }();
    return table;
}

bool lookup(const std::string &text, int &input) {
    const std::string key = squash(text);
    if (key.empty()) return false;
    const auto it = names().find(key);
    if (it == names().end()) {
        // "key 123": a key by its SDL scancode number, which is how keys.ini holds a key that has no name (written by the quick menu's Change keys)
        if (key.size() > 3 && key.size() <= 6 && key.compare(0, 3, "key") == 0 && std::all_of(key.begin() + 3, key.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
            const int number = std::atoi(key.c_str() + 3);
            if (number > 0 && number < kScancodes) {
                input = number;
                return true;
            }
        }
        return false;
    }
    input = it->second;
    return true;
}

}  // namespace

const char *action_name(int action) { return kInfo[action].name; }

const char *look_name(int look) {
    static const char *const names[kLookCount] = {"Crisp", "Crisp + smooth edges", "Soft", "Soft + smooth edges", "Sharp", "Sharp + smooth edges"};
    return names[look < 0 || look >= kLookCount ? 0 : look];
}

const char *look_word(int look) {
    static const char *const words[kLookCount] = {"crisp", "crisp_edges", "soft", "soft_edges", "sharp", "sharp_edges"};
    return words[look < 0 || look >= kLookCount ? 0 : look];
}

namespace {
// keys.ini text with its `name` line set to `line` (other lines untouched; the line is added at the end when missing). When the name
// stands on several lines the last one is replaced, because the reader lets a later line win.
std::string with_line(const std::string &file_text, const std::string &name, const std::string &line) {
    std::vector<std::string> rows;
    std::size_t pos = 0;
    while (pos < file_text.size()) {
        const std::size_t end = file_text.find('\n', pos);
        rows.push_back(file_text.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
        pos = end == std::string::npos ? file_text.size() : end + 1;
    }
    const bool final_newline = file_text.empty() || file_text.back() == '\n';
    int found = -1;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const std::string t = trim(rows[i]);
        const std::size_t eq = t.find('=');
        if (eq != std::string::npos && t[0] != '#' && t[0] != ';' && squash(t.substr(0, eq)) == name) found = i;
    }
    if (found >= 0) rows[found] = line + (!rows[found].empty() && rows[found].back() == '\r' ? "\r" : "");
    else rows.push_back(line);
    std::string out;
    for (std::size_t i = 0; i < rows.size(); ++i) out += rows[i] + (i + 1 < rows.size() || final_newline || found < 0 ? "\n" : "");
    return out;
}

}  // namespace

std::string with_look(const std::string &file_text, int look) { return with_line(file_text, "look", std::string("look = ") + look_word(look)); }

std::string with_scale(const std::string &file_text, int scale) { return with_line(file_text, "scale", "scale = " + std::to_string(scale)); }

const char *renderer_word(int renderer) { return renderer == 1 ? "pcsx2" : "classic"; }

std::string with_renderer(const std::string &file_text, int renderer) { return with_line(file_text, "renderer", std::string("renderer = ") + renderer_word(renderer)); }

const char *sharp_2d_word(int sharp) {
    static const char *const kWords[] = {"soft", "sharp", "sharpest"};
    return kWords[sharp >= 0 && sharp <= 2 ? sharp : 1];
}

std::string with_sharp_2d(const std::string &file_text, int sharp) { return with_line(file_text, "sharp2d", std::string("sharp_2d = ") + sharp_2d_word(sharp)); }

std::string with_widescreen(const std::string &file_text, bool on) { return with_line(file_text, "widescreen", std::string("widescreen = ") + (on ? "on" : "off")); }

bool is_reserved(int input) {
    return input == SDL_SCANCODE_ESCAPE || input == SDL_SCANCODE_F1 || input == SDL_SCANCODE_F2 || input == SDL_SCANCODE_F5 || input == SDL_SCANCODE_F8 || input == SDL_SCANCODE_F9 || input == SDL_SCANCODE_F11;
}

std::string with_setting(const std::string &file_text, const std::string &name, const std::string &value) {
    return with_line(file_text, squash(name), name + " = " + value);
}

namespace {

using Inputs = std::vector<int>;

const Inputs *scheme_inputs(int scheme) {
    static const auto table = [] {
        std::vector<std::vector<Inputs>> t(kSchemeCount, std::vector<Inputs>(ActionCount));
        const auto set = [&](int s, Action a, Inputs in) { t[static_cast<std::size_t>(s)][a] = std::move(in); };
        for (int s : {0, 1}) {  // the left hand walks with W A S D and has everything else around it
            set(s, DpadUp, {SDL_SCANCODE_UP}), set(s, DpadDown, {SDL_SCANCODE_DOWN}), set(s, DpadLeft, {SDL_SCANCODE_LEFT}), set(s, DpadRight, {SDL_SCANCODE_RIGHT});
            set(s, LeftUp, {SDL_SCANCODE_W}), set(s, LeftDown, {SDL_SCANCODE_S}), set(s, LeftLeft, {SDL_SCANCODE_A}), set(s, LeftRight, {SDL_SCANCODE_D});
            set(s, RightUp, {SDL_SCANCODE_I}), set(s, RightDown, {SDL_SCANCODE_K}), set(s, RightLeft, {SDL_SCANCODE_J}), set(s, RightRight, {SDL_SCANCODE_L});
            set(s, Cross, {SDL_SCANCODE_SPACE, SDL_SCANCODE_KP_ENTER});
            set(s, Circle, {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_BACKSPACE});
            set(s, Square, {SDL_SCANCODE_F});
            set(s, Triangle, {SDL_SCANCODE_TAB});
            set(s, L1, {SDL_SCANCODE_Q}), set(s, R1, {SDL_SCANCODE_E});
            set(s, L2, {SDL_SCANCODE_R}), set(s, R2, {SDL_SCANCODE_T});
            set(s, L3, {SDL_SCANCODE_Z}), set(s, R3, {SDL_SCANCODE_X});
            set(s, Start, {SDL_SCANCODE_RETURN}), set(s, Select, {SDL_SCANCODE_M});
        }
        set(0, Cross, {kMouseLeft, SDL_SCANCODE_SPACE, SDL_SCANCODE_KP_ENTER});
        set(0, Circle, {kMouseRight, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_BACKSPACE});
        set(0, Square, {SDL_SCANCODE_F, kMouseMiddle});
        set(0, L2, {SDL_SCANCODE_R, kMouseX1}), set(0, R2, {SDL_SCANCODE_T, kMouseX2});
        // the arrow keys and Z X A S, as emulators have it
        set(2, DpadUp, {SDL_SCANCODE_UP}), set(2, DpadDown, {SDL_SCANCODE_DOWN}), set(2, DpadLeft, {SDL_SCANCODE_LEFT}), set(2, DpadRight, {SDL_SCANCODE_RIGHT});
        set(2, RightUp, {SDL_SCANCODE_I}), set(2, RightDown, {SDL_SCANCODE_K}), set(2, RightLeft, {SDL_SCANCODE_J}), set(2, RightRight, {SDL_SCANCODE_L});
        set(2, Cross, {SDL_SCANCODE_Z}), set(2, Circle, {SDL_SCANCODE_X}), set(2, Square, {SDL_SCANCODE_A}), set(2, Triangle, {SDL_SCANCODE_S});
        set(2, L1, {SDL_SCANCODE_Q}), set(2, R1, {SDL_SCANCODE_W}), set(2, L2, {SDL_SCANCODE_1}), set(2, R2, {SDL_SCANCODE_2});
        set(2, L3, {SDL_SCANCODE_3}), set(2, R3, {SDL_SCANCODE_4});
        set(2, Start, {SDL_SCANCODE_RETURN}), set(2, Select, {SDL_SCANCODE_RSHIFT});
        return t;
    }();
    return table[static_cast<std::size_t>(scheme)].data();
}

const Inputs *default_pads() {
    static const auto table = [] {
        std::vector<Inputs> t(ActionCount);
        t[DpadUp] = {SDL_CONTROLLER_BUTTON_DPAD_UP}, t[DpadDown] = {SDL_CONTROLLER_BUTTON_DPAD_DOWN};
        t[DpadLeft] = {SDL_CONTROLLER_BUTTON_DPAD_LEFT}, t[DpadRight] = {SDL_CONTROLLER_BUTTON_DPAD_RIGHT};
        t[Cross] = {SDL_CONTROLLER_BUTTON_A}, t[Circle] = {SDL_CONTROLLER_BUTTON_B}, t[Square] = {SDL_CONTROLLER_BUTTON_X}, t[Triangle] = {SDL_CONTROLLER_BUTTON_Y};
        t[L1] = {SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, t[R1] = {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}, t[L2] = {kPadLeftTrigger}, t[R2] = {kPadRightTrigger};
        t[L3] = {SDL_CONTROLLER_BUTTON_LEFTSTICK}, t[R3] = {SDL_CONTROLLER_BUTTON_RIGHTSTICK};
        t[Start] = {SDL_CONTROLLER_BUTTON_START}, t[Select] = {SDL_CONTROLLER_BUTTON_BACK};
        return t;
    }();
    return table.data();
}

int pad_input(const std::string &word) {
    const std::string w = squash(word);
    if (w == "lefttrigger") return kPadLeftTrigger;
    if (w == "righttrigger") return kPadRightTrigger;
    const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(w.c_str());
    return b == SDL_CONTROLLER_BUTTON_INVALID ? -1 : static_cast<int>(b);
}

}  // namespace

const char *scheme_name(int scheme) {
    static const char *const names[kSchemeCount] = {"Keyboard + mouse", "Keyboard", "Classic"};
    return names[scheme];
}

int scheme_of(const Config &config) {
    for (int s = 0; s < kSchemeCount; ++s) {
        const Inputs *in = scheme_inputs(s);
        bool same = config.mouse_stick == 0 && config.mouse_camera == (s == 0);
        for (int a = 0; a < kMenuCount && same; ++a) same = config.inputs[a] == in[a];
        if (same) return s;
    }
    return -1;
}

void apply_scheme(Config &config, int scheme, std::vector<int> &changed) {
    changed.clear();
    const Inputs *in = scheme_inputs(scheme);
    for (int a = 0; a < kChangeableCount; ++a) {
        if (config.inputs[a] == in[a]) continue;
        config.inputs[a] = in[a];
        changed.push_back(a);
    }
    config.mouse_camera = scheme == 0;
    config.mouse_stick = 0;
}

std::string pad_name(int input) {
    if (input == kPadLeftTrigger) return "lefttrigger";
    if (input == kPadRightTrigger) return "righttrigger";
    const char *name = SDL_GameControllerGetStringForButton(static_cast<SDL_GameControllerButton>(input));
    return name ? name : "none";
}

Config defaults() {
    Config c;
    std::vector<int> changed;
    apply_scheme(c, 0, changed);
    for (int a = 0; a < ActionCount; ++a) c.pads[a] = default_pads()[a];
    return c;
}

std::string input_name(int input) {
    switch (input) {
    case kMouseLeft: return "Left Mouse";
    case kMouseRight: return "Right Mouse";
    case kMouseMiddle: return "Middle Mouse";
    case kMouseX1: return "Mouse X1";
    case kMouseX2: return "Mouse X2";
    case kWheelUp: return "Wheel Up";
    case kWheelDown: return "Wheel Down";
    case SDL_SCANCODE_RETURN: return "Enter";
    case SDL_SCANCODE_ESCAPE: return "Esc";
    case SDL_SCANCODE_KP_ENTER: return "Keypad Enter";
    default: break;
    }
    if (input > 0 && input < kScancodes) {
        const char *name = SDL_GetScancodeName(static_cast<SDL_Scancode>(input));
        if (name && *name) return name;
    }
    return "key " + std::to_string(input);
}

void parse(const std::string &text, Config &config, std::vector<std::string> &problems) {
    std::map<std::string, int> actions;
    for (int a = 0; a < ActionCount; ++a) actions[kInfo[a].name] = a;
    // a few spellings people will try
    actions["jump"] = Cross, actions["x"] = Cross, actions["pause"] = Start, actions["keycard"] = Help;
    int number = 0;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        ++number;
        const auto bad = [&](const std::string &why) { problems.push_back("line " + std::to_string(number) + " (" + line + "): " + why); };
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        // a comment after the value: " # ..."
        if (const std::size_t hash = line.find(" #"); hash != std::string::npos) line = trim(line.substr(0, hash));
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            bad("not 'name = keys', ignored");
            continue;
        }
        const std::string name = squash(line.substr(0, eq));
        std::string name_with_underscore;
        for (char c : trim(line.substr(0, eq))) name_with_underscore += c == ' ' || c == '-' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const std::string value = trim(line.substr(eq + 1));
        if (name == "mousestick") {
            const std::string v = squash(value);
            if (v == "off" || v == "no" || v == "none" || v == "0") config.mouse_stick = 0;
            else if (v == "left") config.mouse_stick = 1;
            else if (v == "right") config.mouse_stick = 2;
            else bad("mouse_stick is off, left or right, ignored");
            continue;
        }
        if (name == "mouseinvert") {
            const std::string v = squash(value);
            if (v == "off" || v == "no" || v == "none" || v == "0") config.mouse_invert = 0;
            else if (v == "x") config.mouse_invert = 1;
            else if (v == "y") config.mouse_invert = 2;
            else if (v == "both" || v == "xy") config.mouse_invert = 3;
            else bad("mouse_invert is off, x, y or both, ignored");
            continue;
        }
        if (name == "mousedeadzone") {
            char *tail = nullptr;
            const double v = std::strtod(value.c_str(), &tail);
            if (value.empty() || *tail || !(v >= 0 && v <= 90)) bad("mouse_deadzone is a number from 0 to 90 (percent), ignored");
            else config.mouse_deadzone = v / 100.0;
            continue;
        }
        if (name == "look") {
            const std::string v = squash(value);
            int found = -1;
            for (int i = 0; i < kLookCount; ++i)
                if (v == squash(look_word(i)) || v == std::to_string(i)) found = i;
            if (found < 0) bad("look is sharp edges, sharp, crisp, crisp edges, soft or soft edges, ignored");
            else config.look = found;
            continue;
        }
        if (name == "scale") {
            const std::string v = squash(value);
            if (v.size() == 1 && v[0] >= '1' && v[0] <= '8') config.scale = v[0] - '0';
            else bad("scale is a number from 1 to 8, ignored");
            continue;
        }
        if (name == "renderer") {
            const std::string v = squash(value);
            if (v == "classic" || v == "pcsx2") config.renderer = v == "pcsx2";
            else bad("renderer is classic or pcsx2, ignored");
            continue;
        }
        if (name == "sharp2d") {
            const std::string v = squash(value);
            int found = -1;
            for (int i = 0; i < 3; ++i)
                if (v == squash(sharp_2d_word(i)) || v == std::to_string(i)) found = i;
            if (found < 0) bad("sharp_2d is soft, sharp or sharpest, ignored");
            else config.sharp_2d = found;
            continue;
        }
        const auto number_setting = [&](int &to, int low, int high) {
            char *tail = nullptr;
            const long v = std::strtol(value.c_str(), &tail, 10);
            if (value.empty() || *tail || v < low || v > high) bad(name + " is a number from " + std::to_string(low) + " to " + std::to_string(high) + ", ignored");
            else to = static_cast<int>(v);
        };
        const auto switch_setting = [&](int &to) {
            const std::string v = squash(value);
            if (v == "on" || v == "yes" || v == "1") to = 1;
            else if (v == "off" || v == "no" || v == "0") to = 0;
            else bad(name_with_underscore + " is on or off, ignored");
        };
        if (name == "volume" || name == "rumble") {
            number_setting(name == "volume" ? config.volume : config.rumble, 0, 100);
            continue;
        }
        if (name == "mutebackground" || name == "mousecamera" || name == "stickcamera" || name == "fullscreen") {
            switch_setting(name == "mutebackground" ? config.mute_background : name == "mousecamera" ? config.mouse_camera : name == "stickcamera" ? config.stick_camera : config.fullscreen);
            continue;
        }
        if (name == "resolution") {
            if (squash(value) == "window") config.resolution = 0;
            else if (squash(value) == "original") config.resolution = 448;
            else number_setting(config.resolution, 448, 4320);
            continue;
        }
        if (name == "vsync") {
            const std::string v = squash(value);
            if (v == "off" || v == "on" || v == "fast") config.vsync = v == "off" ? 0 : v == "on" ? 1 : 2;
            else bad("vsync is off, on or fast, ignored");
            continue;
        }
        if (name == "framerate") {
            const std::string v = squash(value);
            if (v == "30" || v == "60" || v == "120" || v == "screen") config.frame_rate = v == "screen" ? 0 : std::atoi(v.c_str());
            else bad("frame_rate is 30, 60, 120 or screen, ignored");
            continue;
        }
        if (name == "aspect") {
            double w = 0, h = 1;
            if (squash(value) == "window") config.aspect = 0;
            else if (std::sscanf(value.c_str(), "%lf:%lf", &w, &h) >= 1 && h > 0 && w / h >= 1.33 && w / h <= 4.0) config.aspect = std::fabs(w / h - 21.0 / 9.0) < 0.001 ? 64.0f / 27.0f : static_cast<float>(w / h);  // what is sold as 21:9
            else bad("aspect is window or a shape from 4:3 to 4:1, ignored");
            continue;
        }
        if (name.size() > 3 && name.compare(0, 3, "pad") == 0) {
            int action = -1;
            for (int a = 0; a < ActionCount; ++a)
                if (on_pad(a) && name.substr(3) == squash(kInfo[a].name)) action = a;
            std::vector<int> buttons;
            bool fine = action >= 0;
            for (std::size_t from = 0; fine && squash(value) != "none" && from <= value.size();) {
                const std::size_t comma = std::min(value.find(',', from), value.size());
                const int input = pad_input(value.substr(from, comma - from));
                if (input < 0) fine = false;
                else buttons.push_back(input);
                from = comma + 1;
            }
            if (fine) config.pads[action] = buttons;
            else bad("not a button of a controller, ignored");
            continue;
        }
        if (name == "widescreen") {
            const std::string v = squash(value);
            if (v == "on" || v == "1" || v == "169") config.widescreen = 1;
            else if (v == "off" || v == "0" || v == "43") config.widescreen = 0;
            else bad("widescreen is on or off, ignored");
            continue;
        }
        if (name == "pace") {
            if (ps2::pace::parse(value)) config.pace = value;
            else bad("pace is 30, 20, 15, 60 or off (30 copy for a game with one shown buffer), ignored");
            continue;
        }
        if (name == "mousespeed") {
            char *tail = nullptr;
            const double v = std::strtod(value.c_str(), &tail);
            if (value.empty() || *tail || !(v >= 0.1 && v <= 10.0)) bad("mouse_speed is a number from 0.1 to 10, ignored");
            else config.mouse_speed = v;
            continue;
        }
        auto it = actions.find(name_with_underscore);
        if (it == actions.end()) it = actions.find(name);
        if (it == actions.end()) {
            bad("unknown name '" + trim(line.substr(0, eq)) + "', ignored");
            continue;
        }
        std::vector<int> inputs;
        // 'help = H' and 'menu = M' were the keys of earlier versions (H showed the key card and was easy to hit by mistake): files
        // that still have them from the old default are not honoured; any other key written there is
        if (squash(value) == "h" && it->second == Help) continue;
        if (squash(value) == "m" && it->second == Menu) continue;
        const bool none = squash(value) == "none" || value.empty();
        std::size_t from = 0;
        while (!none && from <= value.size()) {
            std::size_t comma = value.find(',', from);
            if (comma == std::string::npos) comma = value.size();
            std::string token = trim(value.substr(from, comma - from));
            from = comma + 1;
            if (token.empty()) continue;  // the comma key itself is written "Comma"
            int input = 0;
            if (!lookup(token, input)) {
                bad("'" + token + "' is not a key or mouse button, that one is ignored");
            } else if (is_reserved(input)) {
                bad("'" + token + "' is one of the program's own keys (Esc, F1, F2, F5, F8, F9, F11), that one is ignored");
            } else if (std::find(inputs.begin(), inputs.end(), input) == inputs.end()) {
                inputs.push_back(input);
            }
        }
        if (inputs.empty() && !none) {
            problems.push_back("line " + std::to_string(number) + ": nothing usable for " + kInfo[it->second].name + ", the default stays");
            continue;
        }
        config.inputs[it->second] = inputs;
    }
}

namespace {

std::string list(const Config &c, int action) {
    std::string out;
    for (int input : c.inputs[action]) out += (out.empty() ? "" : ", ") + input_name(input);
    return out.empty() ? "none" : out;
}

}  // namespace

std::string default_file_text() {
    const Config c = defaults();
    std::string t =
        "# keys.ini: which key or mouse button works which button of the game's controller.\n"
        "#\n"
        "# Change a line, save the file, click back into the game window: the new keys are used at once.\n"
        "# Delete the file to get the original keys back (it is written again the next time the game starts).\n"
        "#\n"
        "# A line is   name = key, key, key   (several keys for one button are fine; 'none' means no key).\n"
        "# Keys are written the English way: Space, Enter, Esc, Tab, Left Shift, Left Ctrl, Backspace, Up, Down, A, B, 1, 2, ...\n"
        "# and mean the place on the keyboard, whatever is printed there: on a German keyboard 'Z' is the key labelled Y.\n"
        "# Mouse: Left Mouse, Right Mouse, Middle Mouse, Mouse X1 and Mouse X2 (the two side buttons), Wheel Up, Wheel Down.\n"
        "# Esc, F1, F2, F5, F8, F9 and F11 belong to the program (PC options twice, picture look, quick save, quick load, problem report,\n"
        "# full screen). On some laptops they need the Fn key: Esc opens the PC options without it.\n"
        "# A line that cannot be read is ignored and written to the log (logs folder); the rest still works.\n"
        "\n";
    for (int a = 0; a < ActionCount; ++a) {
        if (kInfo[a].comment[0]) t += std::string(a ? "\n" : "") + "# " + kInfo[a].comment + "\n";
        t += std::string(kInfo[a].name) + std::string(12 - std::min<std::size_t>(11, std::strlen(kInfo[a].name)), ' ') + "= " + list(c, a) + "\n";
    }
    t += "\n# The same for a controller (as an Xbox one: a, b, x, y, leftshoulder, lefttrigger, leftstick, back, start, dpup, ...). The sticks are fixed.\n";
    for (int a = 0; a < ActionCount; ++a) {
        if (!on_pad(a)) continue;
        std::string buttons;
        for (int input : c.pads[a]) buttons += (buttons.empty() ? "" : ", ") + pad_name(input);
        t += "pad_" + std::string(kInfo[a].name) + " = " + buttons + "\n";
    }
    t +=
        "\n# The game turns its camera with L1 and R1. mouse_camera and stick_camera let the mouse and the right stick do it as well.\n"
        "mouse_camera = " + std::string(c.mouse_camera ? "on" : "off") + "\n"
        "stick_camera = " + std::string(c.stick_camera ? "on" : "off") + "\n"
        "\n# How strong the controller shakes and how loud the game is (0 to 100), and whether it is silent behind other windows.\n"
        "rumble = 100\n"
        "volume = 100\n"
        "mute_background = off\n"
        "\n# The shape of the picture: window (as the window is), 4:3 (as on the console), 16:9, 21:9, 32:9. The game's camera shows more\n"
        "# to the sides in a wide picture. fullscreen is on or off.\n"
        "# aspect = window\n"
        "\n# How many lines the picture is drawn with: window (as many as the window needs), original (448), 720, 1080, 1440, 2160 (4K), 2880.\n"
        "# resolution = window\n"
        "# vsync is fast (no tearing, no waiting), on (waits for the screen) or off. frame_rate is 30, 60 (the game's own), 120 or screen;\n"
        "# above 60, mixtures of two pictures are shown between the game's.\n"
        "# vsync = fast\n"
        "# frame_rate = 60\n"
        "# fullscreen = off\n";
    t +=
        "\n# The mouse can also push a stick (off, left or right). Off: the mouse only clicks. On: the pointer is locked in the window\n"
        "# and moving the mouse pushes that stick; mouse_speed is how far (1 is a good start). mouse_invert turns a direction\n"
        "# round: off, x (left and right), y (up and down) or both. mouse_deadzone (0 to 90 percent) pushes the stick that far\n"
        "# as soon as the mouse moves, for games that ignore a stick pushed only a little.\n"
        "mouse_stick = off\n"
        "mouse_speed = 1\n"
        "mouse_invert = off\n"
        "mouse_deadzone = 0\n"
        "\n# How the picture is enlarged to the window (F2 in the game goes through these and writes the choice here):\n"
        "#   sharp_edges   sharp, and the jagged stairs along edges are smoothed (the default)\n"
        "#   sharp         a cubic enlargement plus light sharpening: text and the health bar keep their edges\n"
        "#   crisp         hard pixels, only their borders blend\n"
        "#   crisp_edges   crisp, and the jagged stairs along edges are smoothed\n"
        "#   soft          a smooth blend, like an old TV\n"
        "#   soft_edges    soft, and the jagged stairs along edges are smoothed\n"
        "look = " + std::string(look_word(kDefaultLook)) + "\n"
        "\n# Who draws the picture: pcsx2 (PCSX2's renderer, the default) or classic (a simpler one). Used when the game starts;\n"
        "# the quick menu (F1) changes it while the game runs and writes it here. PS2_GS, when it is set, wins over this line.\n"
        "# renderer = pcsx2\n"
        "\n# Text, icons and menus drawn at the console's own size, when the inner resolution is above 1: soft (plain bilinear, as\n"
        "# before), sharp (the default: each texel keeps its colour, its edges stay smooth) or sharpest. Used when the game starts;\n"
        "# the quick menu (F1) writes it here. PS2_SHARP_2D (0, 1, 2), when it is set, wins over this line.\n"
        "# sharp_2d = sharp\n"
        "\n# The picture pace, for a game that runs too fast because it moves on once per picture: 30 holds it to one new picture every\n"
        "# second TV refresh, as a real PS2 shows it (20: every third). 60 or off turns it off, also for a game the program paces by\n"
        "# itself. Used when the game starts. PS2_PACE, when it is set, wins over this line. When the log's last [pace] line says the game\n"
        "# copies its pictures into one buffer, write 'copy' after the number (pace = 30 copy).\n"
        "# pace = 30\n";
    return t;
}

std::string card_text(const Config &c) {
    std::string t = "The game window must be in front.\n\n";
    const auto line = [&](const std::string &label, const std::string &keys) { t += label + ":  " + keys + "\n"; };
    line("Walk (up, left, down, right)", list(c, LeftUp) + ", " + list(c, LeftLeft) + ", " + list(c, LeftDown) + ", " + list(c, LeftRight));
    line("D-pad (walk, menus)", list(c, DpadUp) + ", " + list(c, DpadLeft) + ", " + list(c, DpadDown) + ", " + list(c, DpadRight));
    line("Cross (talk, confirm)", list(c, Cross));
    line("Circle (dash, cancel)", list(c, Circle));
    line("Square (use the tool)", list(c, Square));
    line("Triangle (menu)", list(c, Triangle));
    line("L1, R1 (turn the camera)", list(c, L1) + ", " + list(c, R1) + (c.mouse_camera ? ", the mouse" : ""));
    line("L2 (change the character)", list(c, L2));
    line("R2 (keep the character)", list(c, R2));
    line("Start (choose a tool)", list(c, Start));
    line("Select (map)", list(c, Select));
    line("L3, R3 (sticks pressed in)", list(c, L3) + ", " + list(c, R3));
    t += "\nEsc or F1: the PC options (save, load, picture look, resolution, full screen, show or change keys, quit)";
    if (!c.inputs[Menu].empty()) t += "; also " + list(c, Menu);
    t += "\nOn a controller: press both sticks in, L3 + R3 (or the Guide button)\n";
    t += "F5 quick save   F8 quick load   F9 something is wrong   F11 full screen\n";
    t += "F2 picture look, now: " + std::string(look_name(c.look < 0 ? kDefaultLook : c.look)) + " (sharp + smooth edges, sharp, crisp, crisp + smooth edges, soft, soft + smooth edges)\n";
    t += "On some laptops the F keys need the Fn key held down: Esc opens the PC options without it. The buttons below work without Fn.\n";
    if (!c.inputs[Help].empty()) t += "This card at once: " + list(c, Help) + "\n";
    return t;
}

const char *action_label(int action) {
    static const char *const labels[kChangeableCount] = {
        "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right", "Left stick Up", "Left stick Down", "Left stick Left", "Left stick Right",
        "Right stick Up", "Right stick Down", "Right stick Left", "Right stick Right", "Cross", "Circle", "Square", "Triangle",
        "L1", "R1", "L2", "R2", "L3", "R3", "Start", "Select", "Roll", "Rage (L3 + R3)"};
    return action >= 0 && action < kChangeableCount ? labels[action] : action_name(action);
}

std::string keys_text(const Config &config, int action) { return list(config, action); }

namespace {

// the way a key is written in keys.ini: its name when reading that name gives the key back, else "key <scancode number>"
std::string file_name(int input) {
    const std::string name = input_name(input);
    int back = 0;
    if (lookup(name, back) && back == input) return name;
    return "key " + std::to_string(input);
}

}  // namespace

std::string with_inputs(const std::string &file_text, int action, const std::vector<int> &inputs) {
    std::string keys;
    for (int input : inputs) keys += (keys.empty() ? "" : ", ") + file_name(input);
    if (keys.empty()) keys = "none";
    const std::string name = kInfo[action].name;
    return with_line(file_text, squash(name), name + std::string(12 - std::min<std::size_t>(11, name.size()), ' ') + "= " + keys);
}

bool assign_input(Config &config, int action, int input, std::vector<int> &changed, std::string &message) {
    changed.clear();
    if (action < 0 || action >= kChangeableCount) return false;
    if (is_reserved(input)) {
        message = input_name(input) + " belongs to the program. Press another key.";
        return false;
    }
    const std::vector<int> old = config.inputs[action];
    if (old.size() == 1 && old[0] == input) {
        message = std::string(action_label(action)) + " already has " + input_name(input) + ".";
        return true;
    }
    // what moves to the other button: the keys this line had (without the one it takes)
    std::vector<int> moved;
    for (int k : old)
        if (k != input) moved.push_back(k);
    config.inputs[action] = {input};
    changed.push_back(action);
    std::string swapped;
    for (int other = 0; other < ActionCount; ++other) {
        if (other == action) continue;
        std::vector<int> &keys = config.inputs[other];
        if (std::find(keys.begin(), keys.end(), input) == keys.end()) continue;
        keys.erase(std::remove(keys.begin(), keys.end(), input), keys.end());
        if (other < kChangeableCount)  // (help and menu only lose the key)
            for (int k : moved)
                if (std::find(keys.begin(), keys.end(), k) == keys.end()) keys.push_back(k);
        changed.push_back(other);
        std::string what;
        for (int k : moved)
            if (std::find(keys.begin(), keys.end(), k) != keys.end()) what += (what.empty() ? "" : ", ") + input_name(k);
        swapped += std::string(" ") + action_label(other) + (what.empty() ? " lost it." : " got " + what + ".");
    }
    message = std::string(action_label(action)) + " now has " + input_name(input) + "." + swapped;
    return true;
}

void restore_default_inputs(Config &config, std::vector<int> &changed) {
    changed.clear();
    const Config d = defaults();
    for (int a = 0; a < kChangeableCount; ++a) {
        if (config.inputs[a] == d.inputs[a]) continue;
        config.inputs[a] = d.inputs[a];
        changed.push_back(a);
    }
}

std::string with_pads(const std::string &file_text, int action, const std::vector<int> &inputs) {
    std::string buttons;
    for (int input : inputs) buttons += (buttons.empty() ? "" : ", ") + pad_name(input);
    return with_setting(file_text, std::string("pad_") + kInfo[action].name, buttons.empty() ? "none" : buttons);
}

bool assign_pad(Config &config, int action, int input, std::vector<int> &changed, std::string &message) {
    changed.clear();
    if (!on_pad(action) || pad_name(input) == "none") return false;
    if (config.pads[action] == std::vector<int>{input}) {
        message = std::string(action_label(action)) + " is on that button already.";
        return true;
    }
    std::vector<int> moved;
    for (int b : config.pads[action])
        if (b != input) moved.push_back(b);
    config.pads[action] = {input};
    changed.push_back(action);
    message = std::string(action_label(action)) + " is changed.";
    for (int other = 0; other < ActionCount; ++other) {
        std::vector<int> &buttons = config.pads[other];
        if (other == action || std::find(buttons.begin(), buttons.end(), input) == buttons.end()) continue;
        buttons.erase(std::remove(buttons.begin(), buttons.end(), input), buttons.end());
        buttons.insert(buttons.end(), moved.begin(), moved.end());
        changed.push_back(other);
        message += std::string(" ") + action_label(other) + (moved.empty() ? " lost its button." : " got the old button.");
    }
    return true;
}

void restore_default_pads(Config &config, std::vector<int> &changed) {
    changed.clear();
    for (int a = 0; a < ActionCount; ++a) {
        if (config.pads[a] == default_pads()[a]) continue;
        config.pads[a] = default_pads()[a];
        changed.push_back(a);
    }
}

}  // namespace keymap
