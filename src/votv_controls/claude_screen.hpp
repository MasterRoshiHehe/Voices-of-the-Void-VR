// VOTV VR: Claude on an in-game computer screen, the pure part (no UEVR, no Windows): which face of which component the
// laser points at, the picture frame on that face, the user's offsets, laser -> window pixel.
// Engine side: claude_screen_game.hpp. Window capture and input: claude_capture.hpp. Design: docs/CLAUDE-SCREEN.md.
//
// Why a box face: the base's screens are StaticMeshComponents named screen_* on the signal desk (dumps
// test/analogDScreenTest: screen_play, screen_download, screen_coords, screen_comp) and a WidgetComponent "screen" on the
// main computer (objects/laptop). Their local bounds are the monitor; the face the laser enters is the glass side.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "grab.hpp"
#include "world_ui.hpp"

namespace claudescr {

using worldui::V3;
using worldui::Frame;

inline V3 gv3(grab::V v) { return {v.x, v.y, v.z}; }
inline V3 unit(V3 v) { const float l = v.len(); return l > 1e-6f ? v * (1.f / l) : V3{0, 0, 1}; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
// Rodrigues: v turned by deg around unit axis k.
inline V3 turn(V3 v, V3 k, float deg) {
    const float a = deg * 3.14159265f / 180.f, c = std::cos(a), s = std::sin(a);
    return v * c + cross(k, v) * s + k * (k.dot(v) * (1 - c));
}

inline std::string lower(std::string s) { for (auto& ch : s) ch = (char)std::tolower((unsigned char)ch); return s; }

// A component's name or class says it is a screen.
inline bool screen_name(const std::string& comp_name, bool widget) {
    if (widget) return true;
    const std::string n = lower(comp_name);
    for (const char* w : {"screen", "monitor", "display", "tv"}) if (n.find(w) != std::string::npos) return true;
    return false;
}

// Oriented box of a component: local bounds, world location, rotation, scale.
struct Box { V3 mn, mx, loc; grab::Rot rot; V3 scale{1, 1, 1}; };

struct FaceHit {
    bool ok = false;
    float t = 0;      // distance along the laser (cm)
    int axis = 0;     // local axis of the entered face
    int sign = 1;     // +1 = max side, -1 = min side
};

// Laser (p, unit d) against the box (slab test in the box's local space). Thin boxes (a widget plane) get 0.5 cm.
inline FaceHit ray_box(const Box& b, V3 p, V3 d, float reach) {
    const grab::M m = grab::from_rot(b.rot);
    const V3 ax[3] = {gv3(m.x), gv3(m.y), gv3(m.z)};
    const float sc[3] = {b.scale.x, b.scale.y, b.scale.z};
    float mn[3] = {b.mn.x, b.mn.y, b.mn.z}, mx[3] = {b.mx.x, b.mx.y, b.mx.z};
    const V3 q = p - b.loc;
    float tmin = -1e30f, tmax = 1e30f;
    FaceHit h;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(sc[i]) < 1e-6f) return h;
        if (mx[i] - mn[i] < 0.5f) { const float c = (mx[i] + mn[i]) * 0.5f; mn[i] = c - 0.25f; mx[i] = c + 0.25f; }
        const float o = q.dot(ax[i]) / sc[i], dl = d.dot(ax[i]) / sc[i];
        if (std::fabs(dl) < 1e-9f) { if (o < mn[i] || o > mx[i]) return h; continue; }
        float t0 = (mn[i] - o) / dl, t1 = (mx[i] - o) / dl;
        int s = -1;
        if (t0 > t1) { std::swap(t0, t1); s = 1; }
        if (t0 > tmin) { tmin = t0; h.axis = i; h.sign = s; }
        tmax = std::min(tmax, t1);
        if (tmin > tmax) return h;
    }
    if (tmin < 0 || tmin > reach) return h;
    h.ok = true; h.t = tmin;
    return h;
}

// The entered face as a picture frame: front = out of the face, up = the face axis closest to world up (or, on a flat
// face, the one pointing away from the laser), width/height = the face's size.
inline Frame face_frame(const Box& b, const FaceHit& h, V3 laser_dir) {
    const grab::M m = grab::from_rot(b.rot);
    const V3 ax[3] = {gv3(m.x), gv3(m.y), gv3(m.z)};
    const float sc[3] = {std::fabs(b.scale.x), std::fabs(b.scale.y), std::fabs(b.scale.z)};
    const float mn[3] = {b.mn.x, b.mn.y, b.mn.z}, mx[3] = {b.mx.x, b.mx.y, b.mx.z};
    float cl[3];
    for (int i = 0; i < 3; ++i) cl[i] = (mn[i] + mx[i]) * 0.5f;
    cl[h.axis] = h.sign > 0 ? mx[h.axis] : mn[h.axis];
    const float bsc[3] = {b.scale.x, b.scale.y, b.scale.z};
    V3 c = b.loc;
    for (int i = 0; i < 3; ++i) c = c + ax[i] * (cl[i] * bsc[i]);
    const V3 n = unit(ax[h.axis] * (float)h.sign * (bsc[h.axis] < 0 ? -1.f : 1.f));
    const int a1 = (h.axis + 1) % 3, a2 = (h.axis + 2) % 3;
    const float s1 = (mx[a1] - mn[a1]) * sc[a1], s2 = (mx[a2] - mn[a2]) * sc[a2];
    int ua = a1;
    if (std::fabs(ax[a2].z) > std::fabs(ax[a1].z) + 0.05f) ua = a2;
    else if (std::fabs(ax[a1].z) <= std::fabs(ax[a2].z) + 0.05f && std::fabs(ax[a1].z) < 0.2f && std::fabs(ax[a2].z) < 0.2f)
        ua = std::fabs(ax[a2].dot(laser_dir)) > std::fabs(ax[a1].dot(laser_dir)) ? a2 : a1;   // flat face: up = away from you
    V3 up = ax[ua];
    if (std::fabs(up.z) >= 0.2f) { if (up.z < 0) up = up * -1.f; }
    else if (up.dot(laser_dir) < 0) up = up * -1.f;
    const float h_cm = ua == a1 ? s1 : s2, w_cm = ua == a1 ? s2 : s1;
    return worldui::frame_xz(c, n, up, w_cm, h_cm);
}

// The user's fine placement ("the usual" offsets): forward (towards you), right, up in cm; tilt (top towards you),
// rotation (turn left/right), spin (in the screen plane) in degrees; sw / sh 1 = the face's width / height.
struct Adjust { float fwd = 0.4f, right = 0, up = 0, tilt = 0, rot = 0, spin = 0, sw = 1, sh = 1; };

inline Frame adjusted(const Frame& f, const Adjust& a) {
    V3 n = f.n, u = f.u;
    const V3 r = f.r;
    n = turn(n, r, -a.tilt); u = turn(u, r, -a.tilt);   // tilt: top comes towards you
    n = turn(n, u, a.rot);                              // rotation about the screen's up
    u = turn(u, n, -a.spin);                            // spin in the screen plane (clockwise as seen)
    const V3 c = f.c + f.n * a.fwd + f.r * a.right + f.u * a.up;
    return worldui::frame_xz(c, n, u, f.w * a.sw, f.h * a.sh);
}

// Picture size in pixels for a frame: px wide, height from the frame's aspect (even numbers, 240..2160).
inline void picture_size(const Frame& f, int px, int& w, int& h) {
    w = std::clamp(px, 320, 3840) & ~1;
    const float asp = f.w > 1e-3f ? f.h / f.w : 0.625f;
    h = std::clamp((int)std::lround(w * std::clamp(asp, 0.2f, 3.f)), 240, 2160) & ~1;
}

}  // namespace claudescr
