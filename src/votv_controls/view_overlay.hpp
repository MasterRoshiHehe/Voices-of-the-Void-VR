// VOTV VR: view overlays on the eyes (damage red, low-health edges, heal flash; later blackouts, flashbang...), the pure
// part (no UEVR). Game side: view_overlay_game.hpp. Overlay list: docs/VIEW-OVERLAYS.md.
//
// Method: one see-through WidgetComponent locked to the head, a short distance in front of the eyes and big enough to
// fill the view. It is a real object in the 3D scene, so both eyes see it with correct stereo on OpenXR and SteamVR
// alike (no runtime layer). It is moved in UEVR's eye-view callback of the same frame (the views are final there and
// the scene is drawn after it), so it doesn't trail behind head turns.
//
// WidgetComponent geometry (world_ui.hpp): front face = local +X, widget right = local -Y, widget up = local +Z.
// To face the viewer the component turns 180 degrees about the head's up axis: X' = -X, Y' = -Y, Z' = Z, so widget
// right = the head's right (+Y) and widget up = the head's up, with the head's roll.
#pragma once
#include <algorithm>
#include <cmath>

namespace viewov {

constexpr float kPi = 3.14159265f;

struct V3 { float x = 0, y = 0, z = 0; };
struct Rot { float pitch = 0, yaw = 0, roll = 0; };   // degrees, UE FRotator order

struct Axes { V3 x, y, z; };

// Exactly FRotationMatrix(pitch, yaw, roll) axes (UE 4.27 RotationMatrix.h).
inline Axes axes(Rot r) {
    const float p = r.pitch * kPi / 180.f, y = r.yaw * kPi / 180.f, rl = r.roll * kPi / 180.f;
    const float SP = std::sin(p), CP = std::cos(p), SY = std::sin(y), CY = std::cos(y), SR = std::sin(rl), CR = std::cos(rl);
    Axes a;
    a.x = {CP * CY, CP * SY, SP};
    a.y = {SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP};
    a.z = {-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP};
    return a;
}

inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Exactly FMatrix::Rotator() for an orthonormal axis set.
inline Rot rot_from(const Axes& a) {
    Rot r;
    r.pitch = std::atan2(a.x.z, std::sqrt(a.x.x * a.x.x + a.x.y * a.x.y)) * 180.f / kPi;
    r.yaw = std::atan2(a.x.y, a.x.x) * 180.f / kPi;
    const float yw = r.yaw * kPi / 180.f;
    const V3 sy{-std::sin(yw), std::cos(yw), 0};
    r.roll = std::atan2(dot(a.z, sy), dot(a.y, sy)) * 180.f / kPi;
    return r;
}

struct Placement {
    V3 c;          // component centre, world cm
    Rot r;         // component rotation
    float w = 0, h = 0;   // quad size, cm
};

// Quad `dist_cm` in front of the eye midpoint, filling `fov_w_deg` x `fov_h_deg` of the view.
inline Placement place(V3 eye, Rot view, float dist_cm, float fov_w_deg, float fov_h_deg) {
    dist_cm = std::clamp(dist_cm, 5.f, 200.f);
    fov_w_deg = std::clamp(fov_w_deg, 30.f, 170.f);
    fov_h_deg = std::clamp(fov_h_deg, 30.f, 170.f);
    const Axes h = axes(view);
    Placement p;
    p.c = {eye.x + h.x.x * dist_cm, eye.y + h.x.y * dist_cm, eye.z + h.x.z * dist_cm};
    Axes f{{-h.x.x, -h.x.y, -h.x.z}, {-h.y.x, -h.y.y, -h.y.z}, h.z};
    p.r = rot_from(f);
    p.w = 2.f * dist_cm * std::tan(fov_w_deg * 0.5f * kPi / 180.f);
    p.h = 2.f * dist_cm * std::tan(fov_h_deg * 0.5f * kPi / 180.f);
    return p;
}

// What the game's damage indicator (ui_damageIndicator_C) is showing right now, read from the game's own instance.
struct DamageState {
    float right = 0, left = 0, up = 0, down = 0;   // directional hit flashes (mainPlayer adds, widget fades /7.5 s)
    float heal = 0, heal_opacity = 0;              // heal flash (mainPlayer sets heal 1, widget fades 1/s)
    float health = 100;                            // mainPlayer.save_health; widget tunnel alpha = 1 - health/100
    bool dead = false;
};

struct DamageSettings {
    bool on = true;            // vov_on: overlays on the eyes (off: the game's flat version, as before)
    bool hit = true;  float hit_k = 1.f;       // vov_dmg / vov_dmg_k: hit flashes from the side you were hit
    bool tunnel = true; float tunnel_k = 1.f;  // vov_tunnel / vov_tunnel_k: red edges while health is low
    bool heal = true; float heal_k = 1.f;      // vov_heal / vov_heal_k: heal flash
};

// Something to draw at all (else the quad stays hidden and costs nothing).
inline bool damage_visible(const DamageState& d, const DamageSettings& s) {
    if (!s.on) return false;
    if (d.dead) return true;   // the game's own death look (full tunnel) stays
    const bool hit = s.hit && s.hit_k > 0.001f && std::max({d.right, d.left, d.up, d.down}) > 0.001f;
    const bool tun = s.tunnel && s.tunnel_k > 0.001f && d.health < 99.9f;
    const bool heal = s.heal && s.heal_k > 0.001f && d.heal > 0.001f && d.heal_opacity > 0.001f;
    return hit || tun || heal;
}

}  // namespace viewov
