// VOTV VR: switches and buttons pressed by touch (hand, held item, pushed object). Logic only, no UEVR (switch_test).
// Game side: switch_game.hpp. Menu VR settings > Switches (keys switch_*).
//
// A switch's press area is an oriented box (the game's own component: light switch plate, the red garage button's
// Box, a cargo lift button box). Every tick each nearby switch gets the smallest distance from anything touching it
// (fingertips, palms, the carried item, a moving loose object). One press = that distance going from "away" to
// "touching" (<= touch_cm) while armed. The switch arms again only after everything has backed off past
// touch_cm + rearm_cm, so resting, shaking or pulling the hand back never presses twice; cool_ms is a floor on top.
// A switch seen for the first time with something already touching it is not armed until it is clear (no press
// when a game loads with a box leaning on a switch).
#pragma once
#include <algorithm>
#include <cmath>

namespace sw {

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
    float dot(V o) const { return x * o.x + y * o.y + z * o.z; }
};
inline float len(V v) { return std::sqrt(v.dot(v)); }

// Oriented box: centre, unit axes, half sizes along them (cm).
struct Box {
    V c, ax[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float e[3] = {0, 0, 0};
};

// Box from a component's local bounds (Min/Max, before scale), world location, unit forward/right/up and scale.
inline Box box_from(V mn, V mx, V loc, V fx, V fy, V fz, V sc) {
    Box b;
    const V mid = (mn + mx) * 0.5f;
    b.c = loc + fx * (mid.x * sc.x) + fy * (mid.y * sc.y) + fz * (mid.z * sc.z);
    b.ax[0] = fx; b.ax[1] = fy; b.ax[2] = fz;
    b.e[0] = std::fabs((mx.x - mn.x) * 0.5f * sc.x);
    b.e[1] = std::fabs((mx.y - mn.y) * 0.5f * sc.y);
    b.e[2] = std::fabs((mx.z - mn.z) * 0.5f * sc.z);
    return b;
}

inline V closest(const Box& b, V p) {
    const V d = p - b.c;
    V q = b.c;
    for (int i = 0; i < 3; ++i) q = q + b.ax[i] * std::clamp(d.dot(b.ax[i]), -b.e[i], b.e[i]);
    return q;
}
inline float dist(const Box& b, V p) { return len(p - closest(b, p)); }

// Distance between a switch box and a convex shape given by its closest-point function (alternating projection,
// exact for convex shapes in the limit; 4 rounds are within a millimetre for switch-sized boxes).
template <class F> float dist_shape(const Box& b, F&& shape_closest, V start) {
    V s = closest(b, start), q = start;
    float d = 1e9f;
    for (int i = 0; i < 4; ++i) {
        V nq;
        if (!shape_closest(s, nq)) return 1e9f;
        q = nq;
        const V ns = closest(b, q);
        d = len(q - ns);
        if (len(ns - s) < 0.05f) break;
        s = ns;
    }
    return d;
}

struct Settings {
    bool on = true;            // switch_on: hands, carried items and pushed objects press switches and buttons
    float touch_cm = 3;        // switch_touch_cm: this close counts as touching
    float rearm_cm = 3;        // switch_rearm_cm: back off this much further before the next press
    float cool_ms = 600;       // switch_cool_ms: shortest time between two presses of one switch
    bool items = true;         // switch_items: the carried item (or tool in the hand) presses too
    bool props = true;         // switch_props: loose objects moving into a switch press it
    float prop_speed = 50;     // switch_prop_speed cm/s: slower loose objects don't press
    bool grip_block = true;    // switch_grip_block: a grip on a switch the hand just pressed is kept from the game
    bool haptic = false;       // switch_haptic
    float haptic_amp = 0.3f;   // switch_haptic_amp
    bool log = true;           // switch_log
};

struct State {
    bool seen = false;   // had one tick
    bool armed = false;
    bool touching = false;
    double t = -1e9;     // last press (ms)
};

// One tick for one switch. d: smallest distance of anything touching it (1e9 = nothing near). Returns true = press.
inline bool step(State& st, float d, double t, const Settings& s) {
    const bool touch = d <= s.touch_cm;
    const bool clear = d > s.touch_cm + s.rearm_cm;
    if (!st.seen) { st.seen = true; st.armed = clear; st.touching = touch; return false; }
    bool press = false;
    if (touch && !st.touching && st.armed && t - st.t >= s.cool_ms) { press = true; st.armed = false; st.t = t; }
    if (clear) st.armed = true;
    st.touching = touch;
    return press;
}

}  // namespace sw
