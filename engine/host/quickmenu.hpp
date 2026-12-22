#pragma once

// The PC options (Esc, F1, both sticks pressed in, or Guide on a controller): a large panel with tabs drawn over the game's picture while
// the game waits. This file knows the tabs, the highlight, the pointer and how the panel looks. What the rows are and what they do is
// host/window.cpp's: it hands over the tabs before each drawing and gets an Event back when the player changes something. The panel is a
// picture made here on the CPU, which the window lays over the game's picture. The game, its saved pictures and its save states never see it.

#include <cstdint>
#include <string>
#include <vector>

namespace quickmenu {

enum class Id {
    none, close, quit,
    resume, save, load, report,
    resolution, vsync, frame_rate, aspect, fullscreen, renderer, look, sharp_2d, overscan,
    volume, mute,
    scheme, mouse_camera, mouse_speed, mouse_invert, stick_camera, rumble, defaults,
    binding,        // a line of the table of buttons
    capture         // a line of that table waits for a key or button now
};

struct Chip {
    std::string text;
    bool symbol = false;  // a character of the symbol font (a controller's button), not a word
};

struct Row {
    enum class Kind { heading, button, choice, dropdown, slider, binding } kind = Kind::button;
    Id id = Id::none;
    std::string label;
    std::string text, note;            // the right side while the row is highlighted; *stars* make bold, a new line stays one
    std::string badge;                 // a small word next to the label
    std::vector<std::string> options;  // choice and dropdown: the words
    int chosen = 0;                    // choice: which one (-1 none); slider: 0 to steps
    int steps = 10;
    std::string value;                 // slider: the number in words
    int action = 0;                    // binding: which button of the console's controller
    std::string symbol;                // binding: that button's picture
    std::vector<Chip> keys, pads;
    bool pad_fixed = false;            // binding: the controller's side cannot be changed
};

struct Tab {
    std::string name;
    std::vector<Row> rows;
};

struct Event {
    Id id = Id::none;
    int value = 0;     // choice and slider: the new position
    int action = 0;    // binding
    bool pad = false;  // binding: the controller's column
};

// straight (not premultiplied) RGBA, red in the low byte, placed at x, y in window pixels
struct Picture {
    std::vector<std::uint32_t> rgba;
    int width = 0, height = 0, x = 0, y = 0;
};

enum class Device { keyboard, xbox, playstation };  // whose buttons the bottom line shows

class Menu {
public:
    bool is_open() const { return open_; }
    void open();
    void close() { open_ = capturing_ = false; }
    void set_tabs(std::vector<Tab> tabs);
    void set_device(Device d) { device_ = d; }
    Device device() const { return device_; }
    void set_message(const std::string &text) { message_ = text; }  // what the last change did, under the description

    int tab() const { return tab_; }
    void turn_tab(int step);
    void move(int step);      // up and down; above the first row are Quit Game and the cross
    Event side(int step);     // left and right
    Event choose();           // Enter, Cross
    const Row *row() const;   // the highlighted one
    bool capturing() const { return capturing_; }
    bool capturing_pad() const { return capturing_ && pad_column_; }
    void stop_capture() { capturing_ = false; }
    bool back();              // Esc, Circle: closes an open list; false when there is none

    bool hover(int x, int y);               // window pixels; true when something looks different now
    Event click(int x, int y);
    Event drag(int x, int y);               // the pointer moves with the button down: sliders
    void release() { dragging_ = false; }
    void wheel(int step);

    void draw(int window_width, int window_height, Picture &out);
    // one line of text at the top of the window for a moment after the menu is closed: "Saved", "Loaded"
    static void draw_note(int window_width, int window_height, const std::string &text, Picture &out);

private:
    struct Hit {
        enum class What { tab, quit, close, row, option, slider, key, pad, box, item } what;
        int index, option;
        float x, y, w, h;
    };
    const Hit *at(int x, int y) const;
    float row_top(int index) const;
    static float row_height(const Row &r);
    void keep_visible();
    void clamp_scroll();
    int slider_value(const Hit &h, int x) const;

    bool open_ = false, quit_armed_ = false, capturing_ = false, pad_column_ = false, dragging_ = false;
    std::vector<Tab> tabs_;
    std::vector<Hit> hits_;
    std::string message_;
    Device device_ = Device::keyboard;
    int tab_ = 0;
    int selected_ = 0;   // -1: the header (Quit Game, the cross)
    int header_ = 0;     // 0 Quit Game, 1 the cross
    int drag_row_ = 0;
    bool list_open_ = false;  // a dropdown's list, over the rows
    int list_at_ = 0;
    float scroll_ = 0, body_height_ = 480;
};

}  // namespace quickmenu
