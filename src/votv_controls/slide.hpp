// VOTV VR: open the sliding base doors by touching a red handle and pressing grip. Logic only (no UEVR).
// Game side: slide_game.hpp.
//
// The base doors are door_C (/Game/objects/door, children door_scaled_C, door_pryable_C): two leaves (door_L /
// door_R) slid by a timeline; the red handles sit where the leaves meet, in the middle of the door. The handles
// are part of the leaf meshes (one material, no sockets), so the handle area is a box in the door's own frame:
// the `coll` box (extent 100 x 5 x 125 cm before the actor's scale), narrowed to the seam and a height band.
#pragma once
#include <algorithm>
#include <cmath>

namespace slide {

struct Settings {
    bool on = true;
    float reach_cm = 5;         // palm or index fingertip this close to the handle area counts as touching
    float half_w_cm = 5;       // handle area: this far left and right of the middle seam
    float low_cm = 115;        // handle area: from this height above the bottom of the door...
    float high_cm = 130;       // ...up to this height
    bool haptic = false;       // short buzz when the hand reaches a handle (haptics off by default)
    float haptic_amp = 0.25f;
    float scan_cm = 400;       // doors farther than this from the head are not checked
    bool log = true;
};

// p: hand point in the door's frame (cm from the centre of its `coll` box, along the box's forward/right/up axes).
// ext: the box's scaled half size. Returns the distance (cm) from p to the handle area; 0 inside it.
inline float handle_dist(const Settings& s, float px, float py, float pz, float ex, float ey, float ez) {
    const float w = std::min(s.half_w_cm, ex);
    const float z0 = s.low_cm - ez, z1 = std::max(s.high_cm, s.low_cm) - ez;   // heights from the box bottom
    const float dx = std::max(std::fabs(px) - w, 0.f);
    const float dy = std::max(std::fabs(py) - ey, 0.f);
    const float dz = pz < z0 ? z0 - pz : (pz > z1 ? pz - z1 : 0.f);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Distance from p to the whole door (same frame), for "grip near the door but off the handle" log lines.
inline float door_dist(float px, float py, float pz, float ex, float ey, float ez) {
    const float dx = std::max(std::fabs(px) - ex, 0.f), dy = std::max(std::fabs(py) - ey, 0.f), dz = std::max(std::fabs(pz) - ez, 0.f);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

}  // namespace slide
