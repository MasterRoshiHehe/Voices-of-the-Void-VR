// VOTV VR: climbing with the hands (no UEVR here; game side in climb_game.hpp, tests in climb_test.cpp).
//
// How the game climbs (dumps/blueprints/main/mainPlayer.txt, checked 2026-12-03):
// - processClimb() runs from ReceiveTick (mainPlayer ticks in TG_PostUpdateWork) while save_canClimb: sphere traces
//   for a top 135 cm up / 35 cm ahead; result calClimb (crosshair red) and climbLoc (top + 30).
// - Jump pressed while falling (InpActEvt_jump_..._18, ubergraph C4E4) with calClimb: energy (save_sleep) > 15 or
//   lib_C.addHint("I'm too tired", 0, false, 10, self), costs 0.5, Crouch(), MovementMode None (2682), isClimbing,
//   getUpTimeline lerps the actor to climbLoc: Z Ease(EaseInOut, 1.5), XY Ease(EaseIn, 5) (1A813), then Falling.
// - No separate stamina: save_sleep is the energy bar ("+5 stamina" in toilet.txt adds to it); isExhausted() also
//   checks it (<= 15) for other actions.
// VR (climb_style 0): the game's double-jump climb is blocked (calClimb cleared before its input runs). Hands hold
// the body; letting go of a ledge top/edge lifts the body onto it ourselves with the game's ease.
#pragma once

#include <algorithm>
#include <cmath>

namespace climb {

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
};
inline float len(V v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

constexpr float kMinEnergy = 15;   // the game's climb needs save_sleep > 15 (mainPlayer C6A6)

struct Settings {
    bool on = true;            // climb_style 0 = VR climbing (on), 1 = vanilla (off, the game's own climb)
    float reach = 6;           // climb_reach_cm: surface this close to the palm can be gripped
    float edge = 25;           // climb_edge_cm: palm on a wall side this far under its top grips the ledge edge (0 = off)
    float thin = 12;           // climb_thin_cm: parts thinner than this can be wrapped by the hand (pipes, rails, rungs)
    float top_z = 0.5f;        // from climb_slope_deg: surface normal Z at least this = a ledge top
    bool mantle = true;        // climb_mantle: letting go of a ledge top/edge lifts the body onto it
    float over_ms = 400;       // climb_over_ms: climb-over duration
    float over_cost = 0.5f;    // climb_over_cost: energy per climb-over (the game's climb costs 0.5)
    float cost_one = 0.10f;    // climb_cost_one: energy per second hanging on one hand
    float cost_two = 0.05f;    // climb_cost_two: energy per second hanging on two hands
    float fling = 1;           // climb_fling: body speed kept on letting go (0 = drop straight down)
    float fling_max = 350;     // climb_fling_max cm/s
    float let_go = 60;         // climb_let_go_cm: hand this far from where it holds (body blocked) = grip lost
    bool log = true;           // climb_log
};

// Which rule lets a hand hold the surface at the palm (first that fits wins), or why not.
enum class Rule { None, Top, Edge, Thin, Door, Moving };
inline const char* rule_name(Rule r) {
    switch (r) {
        case Rule::Top: return "top surface";
        case Rule::Edge: return "ledge edge";
        case Rule::Thin: return "thin part (hand wraps it)";
        case Rule::Door: return "refused: a door (door mods own it)";
        case Rule::Moving: return "refused: a physics object";
        default: return "refused: flat wall/floor/ceiling, no edge in reach, not thin";
    }
}
// normal_z: the face at the palm; edge: a top found within edge reach above the palm; thin: back face found within thin.
inline Rule grip_rule(const Settings& s, float normal_z, bool door, bool simulating, bool edge, bool thin) {
    if (simulating) return Rule::Moving;
    if (door) return Rule::Door;
    if (normal_z >= s.top_z) return Rule::Top;
    if (s.edge > 0 && edge) return Rule::Edge;
    if (s.thin > 0 && thin) return Rule::Thin;
    return Rule::None;
}
// Thin: the trace back from behind the face hit the same part facing the other way.
inline bool thin_back(float back_dot_face, bool same_part) { return same_part && back_dot_face < -0.5f; }

inline bool can_grip(float energy) { return energy > kMinEnergy; }
// Energy per second while hanging (hands holding: 0, 1 or 2).
inline float cost_per_s(const Settings& s, int hands) { return hands >= 2 ? s.cost_two : hands == 1 ? s.cost_one : 0.f; }

// One holding hand: where it holds (world) and when it gripped (newest leads the body).
struct Hold { bool on = false; V anchor; int seq = 0; };

inline int lead(const Hold h[2]) {
    if (h[0].on && h[1].on) return h[1].seq > h[0].seq ? 1 : 0;
    return h[0].on ? 0 : h[1].on ? 1 : -1;
}

// Body move that puts the leading (newest) hand's palm back on its anchor. The other holding hand is rebased to where
// its palm will be after that move, so it never drifts to "lose grip" (hand over hand).
inline bool body_delta(Hold h[2], const V palm[2], V& d) {
    const int l = lead(h);
    if (l < 0) return false;
    d = h[l].anchor - palm[l];
    const int o = 1 - l;
    if (h[o].on) h[o].anchor = palm[o] + d;
    return true;
}

// Speed given to the body on letting go (Climbey-style throw), capped.
inline V fling(const Settings& s, V vel) {
    V v = vel * s.fling;
    const float l = len(v);
    if (l > s.fling_max && l > 0) v = v * (s.fling_max / l);
    return v;
}

// Smoothed body speed from the moves made (cm/s); dt in s.
struct Speed {
    V v;
    void step(V moved, float dt) {
        if (dt <= 0.0005f || dt > 0.1f) return;
        const V now = moved * (1.f / dt);
        v = v + (now - v) * 0.4f;
    }
    void reset() { v = {}; }
};

// Climb-over is tried when the last hand held a ledge top/edge that is not above the head, there is energy, and the
// capsule bottom is under the top (else letting go just lands there).
inline bool over_try(const Settings& s, bool was_ledge, float top_z, float head_z, float bottom_z, float energy) {
    return s.mantle && was_ledge && top_z <= head_z && bottom_z < top_z + 2.f && can_grip(energy);
}

// The game's Ease (UKismetMathLibrary::Ease, EaseIn / EaseInOut with an exponent).
inline float ease_in(float a, float e) { return std::pow(std::clamp(a, 0.f, 1.f), e); }
inline float ease_in_out(float a, float e) {
    a = std::clamp(a, 0.f, 1.f);
    return a < 0.5f ? 0.5f * std::pow(2 * a, e) : 1 - 0.5f * std::pow(2 * (1 - a), e);
}
// Body position during a climb-over at alpha 0..1, from start to end: Z eased faster than XY like getUpTimeline.
inline V over_pos(V a, V b, float alpha) {
    const float z = ease_in_out(alpha, 1.5f), xy = ease_in(alpha, 5.f);
    return {a.x + (b.x - a.x) * xy, a.y + (b.y - a.y) * xy, a.z + (b.z - a.z) * z};
}

}  // namespace climb
