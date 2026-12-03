// VOTV VR: drive box lids taken off and put back by hand. Pure logic (no UEVR): settings and the lid zone.
// Game side and the why: lid_game.hpp.
#pragma once
#include <cmath>

namespace lid {

struct Settings {
    bool on = true;
    float reach_cm = 13;   // palm this far outside the box's top area (sides and above) still grips the lid. 13: the collision
                           // mod stops the hand ~7 cm above a loose box and the mesh top is 2.6 cm over the overlap box (run 2026-12-03 02:24)
    float band_cm = 4;     // how far down from the box's top the lid area goes (below: a grip there takes the whole box)
    float put_cm = 10;     // a let-go lid whose centre is this close to an open box's top goes back on
    bool log = true;
};

struct V { float x, y, z; };
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Box top area from the box's overlap BoxComponent (prop_box_C.overlap: extent 21 x 13 x 5 cm, its top = the lid).
// p: point (world); c: box centre; f/r/u: its unit axes; e: half extents. Inside: within the box's footprint plus
// reach, up to reach above the top, down to band below the top. dist_out: how far from the top centre (for picking).
inline bool in_zone(V p, V c, V f, V r, V u, V e, float reach, float band, float* dist_out = nullptr) {
    const V d{p.x - c.x, p.y - c.y, p.z - c.z};
    const float lx = dot(d, f), ly = dot(d, r), lz = dot(d, u);
    if (dist_out) { const float dz = lz - e.z; *dist_out = std::sqrt(lx * lx + ly * ly + dz * dz); }
    return std::fabs(lx) <= e.x + reach && std::fabs(ly) <= e.y + reach && lz <= e.z + reach && lz >= e.z - band;
}

}  // namespace lid
