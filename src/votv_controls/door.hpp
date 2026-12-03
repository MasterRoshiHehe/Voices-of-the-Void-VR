// VOTV VR: push hinged doors open with the hand (Amnesia style), logic only (no UEVR). Game side: door_game.hpp.
//
// The game's hinged doors are prop_swinger_C (and children): a simulated StaticMesh leaf on a PhysicsConstraint.
// Vanilla needs E first (playerGrabbed -> mouse torque). Here the hand touches the leaf and the mod gives the leaf
// the impulse that brings the touched point up to the hand's speed (push), or, with grip held on the leaf, pulls
// the grabbed point towards the hand (pull / drag). Impulse at the contact point, so lever arm and hinge side come
// from the physics engine itself.
#pragma once
#include <algorithm>
#include <cmath>

namespace door {

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
    float dot(V o) const { return x * o.x + y * o.y + z * o.z; }
    float len() const { return std::sqrt(dot(*this)); }
};

struct Settings {
    bool on = true;
    float touch_cm = 4;         // hand point this close to the leaf surface counts as touching
    float push_k = 1.0f;        // share of the speed difference given per tick (1 = touched point moves at hand speed)
    float min_speed = 8;        // cm/s: slower pushes are ignored (resting a hand on a door doesn't move it)
    float max_speed = 400;      // cm/s: cap on the hand speed used (tracking glitches don't slam doors)
    bool grip_pull = true;      // grip with the hand on a leaf holds it, so you can pull doors towards you
    bool grab_trigger = true;   // door_grab_trigger: grab needs grip + trigger together (user 2026-12-03), else grip alone
    float grab_cm = 8;          // door_grab_cm: palm this close to the leaf can grab it (handle sticks out)
    bool touch_unlatch = false; // door_touch_unlatch: a touch frees a latched (shut) door; off = only a grab opens it
    float drag_gain = 12;       // 1/s: how hard a held door follows the hand (turn speed = angle gap x gain)
    float drag_break_cm = 35;   // the held point gets this far from the hand: let go (door blocked)
    bool open_locked_feedback = true;   // locked door: play the game's locked sound when pushed
    bool haptic = false;        // short buzz on first touch (haptics off by default)
    float haptic_amp = 0.25f;
    float scan_cm = 300;        // doors farther than this from the head are not checked
    bool heavy = true;          // isHeavy swingers (cremator door, village gate) can be pushed too
    bool log = true;
};

// Impulse (kg*cm/s) for a push: only along n (from hand into the leaf) and only when the hand moves into it
// faster than the touched point already moves away. 0 when nothing to do.
inline V push_impulse(const Settings& s, float mass, V hand_vel, V point_vel, V n_in) {
    const float hl = hand_vel.len();
    if (hl > s.max_speed) hand_vel = hand_vel * (s.max_speed / hl);
    const float nl = n_in.len();
    if (nl < 1e-4f || mass <= 0) return {};
    n_in = n_in * (1.f / nl);
    const float hv = hand_vel.dot(n_in);
    if (hv < s.min_speed) return {};
    const float rel = hv - point_vel.dot(n_in);
    if (rel <= 0) return {};
    return n_in * (mass * s.push_k * rel);
}

// Impulse for a held (gripped) point: target speed = gap x gain (capped), impulse toward that speed.
inline V drag_impulse(const Settings& s, float mass, V hand, V point, V point_vel) {
    if (mass <= 0) return {};
    V want = (hand - point) * s.drag_gain;
    const float wl = want.len();
    if (wl > s.max_speed) want = want * (s.max_speed / wl);
    return (want - point_vel) * (mass * s.push_k);
}

// ---- hinge maths: the leaf turns about unit `axis` through `pivot` (prop_swinger_C.getAxis + PhysicsConstraint) ----
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V perp(V p, V pivot, V axis) { const V r = p - pivot; return r - axis * r.dot(axis); }
inline float angle_about(V a, V b, V axis) { return std::atan2(axis.dot(cross(a, b)), a.dot(b)); }

// Push: turn rate (rad/s about axis) that moves the touched point pt along n_in as fast as the hand moves into the
// leaf. w_now = current turn rate. false = leave the leaf alone (slow hand, pushing along the leaf, at the hinge,
// or the leaf already turns that way at least as fast).
inline bool push_omega(const Settings& s, V hand_vel, V pt, V pivot, V axis, V n_in, float w_now, float& w_out) {
    const float hl = hand_vel.len();
    if (hl > s.max_speed) hand_vel = hand_vel * (s.max_speed / hl);
    const float nl = n_in.len();
    if (nl < 1e-4f) return false;
    n_in = n_in * (1.f / nl);
    const float hv = hand_vel.dot(n_in);
    if (hv < s.min_speed) return false;
    const V r = perp(pt, pivot, axis);
    const float rl = r.len();
    if (rl < 3) return false;
    const float tn = cross(axis, r).dot(n_in) / rl;   // how much of the point's swing goes along n_in
    if (std::fabs(tn) < 0.2f) return false;
    const float w = hv / (rl * tn);
    if (w * w_now > 0 && std::fabs(w_now) >= std::fabs(w)) return false;
    w_out = w_now + (w - w_now) * s.push_k;
    return true;
}

// Held: turn rate (rad/s) that swings the held point towards the hand's angle around the hinge, capped so the
// point never moves faster than max_speed. 0 when the hand or point is at the hinge line.
inline float drag_omega(const Settings& s, V hand, V held_pt, V pivot, V axis) {
    const V a = perp(held_pt, pivot, axis), b = perp(hand, pivot, axis);
    const float al = a.len();
    if (al < 3 || b.len() < 3) return 0;
    const float w = angle_about(a, b, axis) * s.drag_gain;
    const float wmax = s.max_speed / al;
    return std::clamp(w, -wmax, wmax);
}

// Hand velocity from two samples (cm, ms), smoothed. Large dt (hitch / first tick) resets.
struct Vel {
    V last, vel;
    double t = -1;
    V step(V p, double t_ms) {
        const double dt = (t_ms - t) / 1000.0;
        if (t < 0 || dt <= 0 || dt > 0.1) vel = {};
        else vel = vel * 0.4f + (p - last) * (float)(0.6 / dt);
        last = p; t = t_ms;
        return vel;
    }
};

}  // namespace door
