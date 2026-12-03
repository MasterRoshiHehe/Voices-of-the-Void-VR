// VOTV VR: broom sweeping by motion (pure logic, no UEVR; tested in grab_test.cpp). Game side: broom_game.hpp.
//
// The broom head (bristle end) is fed in world cm every tick with its height above the floor. While it is on the floor
// (within near_cm) and moves sideways faster than speed_cm_s, the horizontal distance it travels adds up; every
// stroke_cm of that (and at most one per gap_ms) is one sweep. Lifting the head off the floor starts the count again.
#pragma once
#include <algorithm>
#include <cmath>

#include "grab.hpp"

namespace broom {

using grab::V;

struct Settings {
    bool on = true;            // broom_on: sweep by moving the broom head along the floor
    float near_cm = 8;         // broom_near_cm: head this close to the floor counts as on it
    float speed_cm_s = 40;     // broom_speed: horizontal head speed that counts as a stroke
    float stroke_cm = 15;      // broom_stroke_cm: one sweep per this much stroke
    float gap_ms = 250;        // broom_gap_ms: at most one sweep per this (the game's own rate is its mop montage's notify)
    bool click = false;        // broom_click: the carrying hand's trigger sweeps too (and no longer throws the broom)
    float click_ms = 400;      // broom_click_ms: trigger held = one sweep per this
    bool log = true;           // broom_log
};

class Stroke {
public:
    Settings s;
    float speed = 0;    // last horizontal head speed (cm/s)
    float stroke = 0;   // stroke length of the last sweep (cm)
    V dir{1, 0, 0};     // horizontal direction of the last sweep
    // t ms, head world cm, gap = head height above the floor (cm, < 0 = no floor found). True = sweep now.
    bool update(double t, V p, float gap) {
        // horizontal velocity, smoothed over ~40 ms (gestures.hpp's Vel can't be used here: <windows.h> defines `near`)
        if (have_v_ && t > vt_ && t - vt_ < 100) {
            const float k = (float)std::min(1.0, (t - vt_) / 40.0), inv = (float)(1000.0 / (t - vt_));
            v_.x += ((p.x - vp_.x) * inv - v_.x) * k; v_.y += ((p.y - vp_.y) * inv - v_.y) * k;
        } else v_ = {};
        vp_ = p; vt_ = t; have_v_ = true;
        const V v = v_;
        speed = std::sqrt(v.x * v.x + v.y * v.y);
        const bool on_floor = gap >= 0 && gap <= s.near_cm;
        if (!on_floor) { acc_ = 0; have_ = false; return false; }
        if (have_ && speed >= s.speed_cm_s) acc_ += std::sqrt((p.x - last_.x) * (p.x - last_.x) + (p.y - last_.y) * (p.y - last_.y));
        last_ = p; have_ = true;
        if (acc_ < s.stroke_cm || t - fired_ < s.gap_ms) return false;
        stroke = acc_; acc_ = 0; fired_ = t;
        if (speed > 1e-3f) dir = {v.x / speed, v.y / speed, 0};
        return true;
    }
    void reset() { have_v_ = false; v_ = {}; acc_ = 0; have_ = false; }
private:
    V v_{}, vp_{};
    double vt_ = 0;
    bool have_v_ = false;
    float acc_ = 0;
    V last_{};
    bool have_ = false;
    double fired_ = -1e9;
};

}  // namespace broom
