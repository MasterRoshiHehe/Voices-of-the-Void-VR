// Keyboard typing hands (user 2026-11-29 18:40: "if I lay down my controllers to use my irl keyboard with the games
// interfaces ... my vr hands will be placed over the in game keyboard and when I press buttons my VR hands will
// press buttons on the keyboard in game").
//
// How the game does it (dumps): the base computer is laptop_C (objects/laptop). "enter laptop" calls
// mainPlayer.Enter Interface(widget, screen, lookAt_0), so the player's activeInterface is the computer's widget
// and isLookAt holds the view (votv_controls check_computer_view). The widget reads the real keyboard through UMG
// focus. The desk keyboard is a plain physics prop (pcpart_keyboard ChildActor = prop_C, one StaticMesh whose mesh
// comes from getPcPartsData), so it has no key components: keys are placed on its top face from a standard layout.
//
// This file is UEVR-free logic (unit tested in typing_test.cpp):
//   Idle      : both controllers still and no input for typing_idle_s while at a computer -> typing on;
//               any button/trigger/stick or leaving the computer -> off. Moving a controller more than typing_wake_cm
//               ends it only with typing_wake_move=1: a Quest switches to hand tracking a few seconds after the
//               controllers are put down, and the "controller" pose then jumps to the real hands on the keyboard
//               (user 2026-11-29 20:10: hands "work for a bit and then they just kinda snaps out of my view"; both
//               typing runs ended ~4.5 s after they started with no input). Lost poses also no longer end typing.
//   key_info  : Windows virtual key -> column/row on a full-size (104-key) board, hand and touch-typing finger.
#pragma once
#include <cmath>
#include <cstdint>

namespace typing {

struct P3 { float x = 0, y = 0, z = 0; };
inline float dist(P3 a, P3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

struct Settings {
    bool on = true;
    bool need_computer = true;  // typing_need_computer: only while the game holds the view on a screen
    float idle_s = 1.5f;        // typing_idle_s
    float still_cm = 1.5f;      // typing_still_cm: movement below this counts as lying still
    float wake_cm = 3.0f;       // typing_wake_cm: moving a controller this far from where it lay ends typing
    bool wake_move = false;     // typing_wake_move: movement ends typing (off: only input or leaving the computer)
    // typing_hold (user 2026-11-29 19:18: "I can't really tweak the typing hands as I need to use the controller to do
    // the settings"): hands stay in the typing pose at a computer whatever the controllers do, for tuning in the menu.
    bool hold = false;
};

// Positions in metres (UEVR standing space).
class Idle {
public:
    Settings s;
    bool typing = false;

    // Returns +1 when typing starts, -1 when it ends, 0 otherwise. why: what ended it.
    const char* why = "";
    int update(double t_ms, P3 l, P3 r, bool poses_ok, bool input, bool at_computer) {
        const bool place_ok = at_computer || !s.need_computer;
        if (typing) {
            const float wake = s.wake_cm / 100.f;
            why = !s.on ? "typing switched off" : !place_ok ? "left the computer"
                : s.hold ? "" : input ? "controller input"
                : (s.wake_move && poses_ok && dist(l, lay_[0]) > wake) ? "left controller moved"
                : (s.wake_move && poses_ok && dist(r, lay_[1]) > wake) ? "right controller moved" : "";
            if (*why) { typing = false; reset(t_ms, l, r); return -1; }
            return 0;
        }
        const bool allowed = s.on && poses_ok && place_ok;
        if (s.hold && allowed) { typing = true; lay_[0] = l; lay_[1] = r; return 1; }
        const float still = s.still_cm / 100.f;
        if (!have_ || input || !poses_ok || dist(l, ref_[0]) > still || dist(r, ref_[1]) > still) { reset(t_ms, l, r); return 0; }
        if (allowed && t_ms - since_ >= s.idle_s * 1000.0) {
            typing = true; lay_[0] = l; lay_[1] = r; return 1;
        }
        return 0;
    }
    void force_off(double t_ms, P3 l, P3 r) { typing = false; reset(t_ms, l, r); }

private:
    P3 ref_[2], lay_[2];
    double since_ = 0;
    bool have_ = false;
    void reset(double t_ms, P3 l, P3 r) { ref_[0] = l; ref_[1] = r; since_ = t_ms; have_ = true; }
};

// Finger: 0 thumb, 1 index, 2 middle, 3 ring, 4 pinky. Side: 0 left, 1 right.
// col/row: key centre in key units (19 mm) from the board's left and front edges; rows 0.5 (space) .. 4.5
// (numbers), function row 6.0. Full board 22.5 x 6.5 (main 15, nav 18.25, numpad to 22.5).
struct KeyInfo { uint8_t vk; float col, row; uint8_t side, finger; };

// Home: where each finger rests (index on F / J, thumbs on the space bar).
inline void home(int side, int finger, float& col, float& row) {
    if (finger == 0) { col = side ? 7.6f : 6.1f; row = 0.5f; return; }
    col = side ? 8.25f + (finger - 1) : 5.25f - (finger - 1);
    row = 2.5f;
}

inline const KeyInfo* key_table(int& n) {
    static const KeyInfo k[] = {
        // function row
        {0x1B, 0.5f, 6.0f, 0, 4}, {0x70, 2.5f, 6.0f, 0, 3}, {0x71, 3.5f, 6.0f, 0, 3}, {0x72, 4.5f, 6.0f, 0, 2}, {0x73, 5.5f, 6.0f, 0, 1},
        {0x74, 7.0f, 6.0f, 1, 1}, {0x75, 8.0f, 6.0f, 1, 1}, {0x76, 9.0f, 6.0f, 1, 2}, {0x77, 10.0f, 6.0f, 1, 3},
        {0x78, 11.5f, 6.0f, 1, 4}, {0x79, 12.5f, 6.0f, 1, 4}, {0x7A, 13.5f, 6.0f, 1, 4}, {0x7B, 14.5f, 6.0f, 1, 4},
        // number row
        {0xC0, 0.5f, 4.5f, 0, 4}, {'1', 1.5f, 4.5f, 0, 4}, {'2', 2.5f, 4.5f, 0, 3}, {'3', 3.5f, 4.5f, 0, 2}, {'4', 4.5f, 4.5f, 0, 1},
        {'5', 5.5f, 4.5f, 0, 1}, {'6', 6.5f, 4.5f, 1, 1}, {'7', 7.5f, 4.5f, 1, 1}, {'8', 8.5f, 4.5f, 1, 2}, {'9', 9.5f, 4.5f, 1, 3},
        {'0', 10.5f, 4.5f, 1, 4}, {0xBD, 11.5f, 4.5f, 1, 4}, {0xBB, 12.5f, 4.5f, 1, 4}, {0x08, 14.0f, 4.5f, 1, 4},
        // top letter row
        {0x09, 0.75f, 3.5f, 0, 4}, {'Q', 2.0f, 3.5f, 0, 4}, {'W', 3.0f, 3.5f, 0, 3}, {'E', 4.0f, 3.5f, 0, 2}, {'R', 5.0f, 3.5f, 0, 1},
        {'T', 6.0f, 3.5f, 0, 1}, {'Y', 7.0f, 3.5f, 1, 1}, {'U', 8.0f, 3.5f, 1, 1}, {'I', 9.0f, 3.5f, 1, 2}, {'O', 10.0f, 3.5f, 1, 3},
        {'P', 11.0f, 3.5f, 1, 4}, {0xDB, 12.0f, 3.5f, 1, 4}, {0xDD, 13.0f, 3.5f, 1, 4}, {0xDC, 14.25f, 3.5f, 1, 4},
        // home row
        {0x14, 0.9f, 2.5f, 0, 4}, {'A', 2.25f, 2.5f, 0, 4}, {'S', 3.25f, 2.5f, 0, 3}, {'D', 4.25f, 2.5f, 0, 2}, {'F', 5.25f, 2.5f, 0, 1},
        {'G', 6.25f, 2.5f, 0, 1}, {'H', 7.25f, 2.5f, 1, 1}, {'J', 8.25f, 2.5f, 1, 1}, {'K', 9.25f, 2.5f, 1, 2}, {'L', 10.25f, 2.5f, 1, 3},
        {0xBA, 11.25f, 2.5f, 1, 4}, {0xDE, 12.25f, 2.5f, 1, 4}, {0x0D, 13.9f, 2.5f, 1, 4},
        // bottom letter row
        {0xA0, 1.1f, 1.5f, 0, 4}, {'Z', 2.75f, 1.5f, 0, 4}, {'X', 3.75f, 1.5f, 0, 3}, {'C', 4.75f, 1.5f, 0, 2}, {'V', 5.75f, 1.5f, 0, 1},
        {'B', 6.75f, 1.5f, 0, 1}, {'N', 7.75f, 1.5f, 1, 1}, {'M', 8.75f, 1.5f, 1, 1}, {0xBC, 9.75f, 1.5f, 1, 2}, {0xBE, 10.75f, 1.5f, 1, 3},
        {0xBF, 11.75f, 1.5f, 1, 4}, {0xA1, 13.6f, 1.5f, 1, 4},
        // space row
        {0xA2, 0.6f, 0.5f, 0, 4}, {0x5B, 1.9f, 0.5f, 0, 0}, {0xA4, 3.1f, 0.5f, 0, 0}, {0x20, 6.9f, 0.5f, 1, 0},
        {0xA5, 10.6f, 0.5f, 1, 0}, {0xA3, 14.4f, 0.5f, 1, 4},
        // navigation and arrows (right hand)
        {0x2D, 15.75f, 4.5f, 1, 1}, {0x24, 16.75f, 4.5f, 1, 2}, {0x21, 17.75f, 4.5f, 1, 3},
        {0x2E, 15.75f, 3.5f, 1, 1}, {0x23, 16.75f, 3.5f, 1, 2}, {0x22, 17.75f, 3.5f, 1, 3},
        {0x26, 16.75f, 1.5f, 1, 2}, {0x25, 15.75f, 0.5f, 1, 1}, {0x28, 16.75f, 0.5f, 1, 2}, {0x27, 17.75f, 0.5f, 1, 3},
        // numpad (right hand)
        {0x90, 19.0f, 4.5f, 1, 1}, {0x6F, 20.0f, 4.5f, 1, 2}, {0x6A, 21.0f, 4.5f, 1, 3}, {0x6D, 22.0f, 4.5f, 1, 4},
        {0x67, 19.0f, 3.5f, 1, 1}, {0x68, 20.0f, 3.5f, 1, 2}, {0x69, 21.0f, 3.5f, 1, 3}, {0x6B, 22.0f, 3.0f, 1, 4},
        {0x64, 19.0f, 2.5f, 1, 1}, {0x65, 20.0f, 2.5f, 1, 2}, {0x66, 21.0f, 2.5f, 1, 3},
        {0x61, 19.0f, 1.5f, 1, 1}, {0x62, 20.0f, 1.5f, 1, 2}, {0x63, 21.0f, 1.5f, 1, 3},
        {0x60, 19.5f, 0.5f, 1, 0}, {0x6E, 21.0f, 0.5f, 1, 3},
    };
    n = (int)(sizeof(k) / sizeof(k[0]));
    return k;
}

inline const KeyInfo* key_info(int vk) {
    int n = 0;
    const KeyInfo* k = key_table(n);
    for (int i = 0; i < n; ++i) if (k[i].vk == vk) return &k[i];
    return nullptr;
}

}  // namespace typing
