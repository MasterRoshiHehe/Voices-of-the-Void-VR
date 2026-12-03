// Terminal controls (user 2026-12-01: "configure the controller controls for all the different terminals from the
// debug menu ... I could do most things, but not the enter key"). Pure data + logic, no UEVR; shared by the VR menu
// rows (settings_rows.hpp) and the plugin (votv_controls.cpp), so the menu defaults and the code defaults are one table.
//
// How the game does it (dumps): every sit-down terminal calls mainPlayer.Enter Interface(widget, ...), which sets
// mainPlayer.activeInterface to that widget and isLookAt (the plugin's "computer view"). The widget then reads the
// keyboard itself: the signal desk's coordinates panel is ui_consolesAtlas_C.OnKeyDown/OnKeyUp with the keybinds
// coord_up/down/left/right W/S/A/D, coord_quickScan LeftShift, coord_ping Enter, coord_switchTarget LeftAlt,
// coord_bringTarget_1..3 One/Two/Three (DataTable keybinds, dumps/derived/datatables.json). Run 2026-12-01_23-35-20
// (00:00:34-00:04:18 at a terminal) sent W A S D LeftShift LeftAlt but never Enter: the controller map had no Enter.
// So: while the computer view is on, the terminal is told apart by the activeInterface widget's class, and each
// controller input can send a chosen key instead of its normal action (mapper.hpp term_keys).
#pragma once

#include <array>
#include <functional>
#include <map>
#include <string>

namespace votv::term {

// Controller inputs a terminal can remap (logical hands, after the left-handed swap), mapper.hpp source names.
struct Src { const char* id; const char* label; };
inline const std::array<Src, 8> kSrc = {{
    {"a", "A button"}, {"b", "B button"}, {"x", "X button"}, {"y", "Y button"},
    {"l_trigger", "Left trigger"}, {"r_trigger", "Right trigger"}, {"l_thumb", "Left stick click"}, {"r_thumb", "Right stick click"},
}};

// Menu choices: index 0 = Normal (the input's usual action), 1 = Nothing, then keys (game key names for send_key).
struct Key { const char* label; const char* key; };
inline const std::array<Key, 26> kKeys = {{
    {"Normal", nullptr}, {"Nothing", ""}, {"Enter", "Enter"}, {"Backspace", "BackSpace"}, {"Space", "SpaceBar"},
    {"Tab", "Tab"}, {"Esc", "Escape"}, {"Left Shift", "LeftShift"}, {"Left Alt", "LeftAlt"}, {"Left Ctrl", "LeftControl"},
    {"E", "E"}, {"W", "W"}, {"A", "A"}, {"S", "S"}, {"D", "D"}, {"1", "One"}, {"2", "Two"}, {"3", "Three"},
    {"Arrow up", "Up"}, {"Arrow down", "Down"}, {"Arrow left", "Left"}, {"Arrow right", "Right"},
    {"Mouse click", "LeftMouseButton"}, {"Right mouse click", "RightMouseButton"}, {"Wheel up", "MouseScrollUp"},
    {"Wheel down", "MouseScrollDown"},
}};
inline int key_index(const char* label) {
    for (int i = 0; i < (int)kKeys.size(); ++i) if (std::string(kKeys[i].label) == label) return i;
    return 0;
}

struct Terminal {
    const char* id;        // settings key part: term_<id>_<src>
    const char* name;      // menu page name
    const char* widget;    // activeInterface widget class (FName), "" = any other screen
    const char* tip;
    std::array<const char*, 8> defaults;   // per kSrc, a kKeys label
};
inline const std::array<Terminal, 6> kTerminals = {{
    {"coords", "Coordinates computer", "ui_consolesAtlas_C",
     "The signal desk's coordinates panel (finding signals). Game keys: W A S D move the cursor, Enter pings, Left Shift quick scan, Left Alt switches dish group, 1 2 3 bring a dish group.",
     {"Enter", "3", "1", "2", "Left Alt", "Normal", "Left Shift", "Normal"}},
    {"pc", "Main computer", "ui_laptop_C",
     "The base computer (email, shop, cameras). The mouse and keyboard work its desktop.",
     {"Enter", "Backspace", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal"}},
    {"console", "Server alert console", "ui_console_C",
     "The typing console (server and radar status, typed commands such as help).",
     {"Enter", "Backspace", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal"}},
    {"radar", "Radar panel", "ui_radar_C",
     "The wall radar panel's screen.",
     {"Normal", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal"}},
    {"transformer", "Transformer panel", "uiwindow_transformerScreens_C",
     "The transformer repair panel outside (slider mini-game).",
     {"Normal", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal"}},
    {"other", "Other screens", "",
     "Any other screen the game sits you at that is not listed above.",
     {"Normal", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal", "Normal"}},
}};

inline std::string setting_key(const Terminal& t, const Src& s) { return std::string("term_") + t.id + "_" + s.id; }

// Which terminal a widget class is: index into kTerminals (the last one, "other", for any unlisted class).
inline int find(const std::string& widget_class) {
    for (int i = 0; i < (int)kTerminals.size(); ++i)
        if (kTerminals[i].widget[0] && widget_class == kTerminals[i].widget) return i;
    return (int)kTerminals.size() - 1;
}

// The mapper table for terminal i. get(key, default_index) returns the stored menu choice.
inline std::map<std::string, std::string> keys_for(int i, const std::function<int(const std::string&, int)>& get) {
    std::map<std::string, std::string> m;
    if (i < 0 || i >= (int)kTerminals.size()) return m;
    const auto& t = kTerminals[i];
    for (int s = 0; s < (int)kSrc.size(); ++s) {
        int c = get(setting_key(t, kSrc[s]), key_index(t.defaults[s]));
        if (c <= 0 || c >= (int)kKeys.size()) continue;   // Normal (or out of range): keep the usual action
        m[kSrc[s].id] = kKeys[c].key;
    }
    return m;
}

// One line for the log: "A=Enter B=Three ...".
inline std::string describe(const std::map<std::string, std::string>& m) {
    std::string s;
    for (auto& [k, v] : m) s += (s.empty() ? "" : " ") + k + "=" + (v.empty() ? std::string("nothing") : v);
    return s.empty() ? "all normal" : s;
}

}  // namespace votv::term
