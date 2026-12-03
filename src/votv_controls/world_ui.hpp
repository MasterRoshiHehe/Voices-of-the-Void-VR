// VOTV VR: world screens ("3D HUD"), the pure part (no UEVR): panel frame facing the player, laser hit on the panel,
// and the laser's buttons as mouse presses. Engine side: world_ui_game.hpp. Plan and HUD list: docs/HUD-INVENTORY.md.
//
// How a game screen piece gets into the world (method A in docs/HUD-INVENTORY.md): the game shows every screen as its
// own UserWidget added to the viewport (dumps: ~40 WidgetBlueprintLibrary::Create + AddToViewport sites, e.g.
// mainGamemode ABDA ui_FLI_inventory.AddToViewport(1)). The mod takes that one widget off the viewport and gives it to
// a WidgetComponent in the world, the engine's own in-world screen (the game uses it for its computers: panelBase,
// laptop, arcade). Clicks go to it through a WidgetInteractionComponent, as mainPlayer_C clicks the computer screens
// (WidgetInteraction.PressPointerKey). Nothing is cropped, so no other HUD bit can show on it.
//
// WidgetComponent geometry (UE 4.27, UWidgetComponent::GetLocalHitLocation): widget pixel x = -local Y + W*pivot.x,
// y = -local Z + H*pivot.y, 1 px = 1 local unit; the front faces local +X. So with +X pointing at the viewer and roll 0,
// widget right = the viewer's right and widget down = world down.
#pragma once
#include <algorithm>
#include <cmath>

namespace worldui {

struct V3 {
    float x = 0, y = 0, z = 0;
    V3 operator+(V3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(V3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float dot(V3 o) const { return x * o.x + y * o.y + z * o.z; }
    float len() const { return std::sqrt(dot(*this)); }
};

// A panel in the world: centre, axes as UE builds them from (pitch, yaw, roll 0), size in cm.
struct Frame {
    V3 c;
    V3 n{1, 0, 0};    // local +X: towards the viewer (front face)
    V3 r{0, -1, 0};   // widget right = local -Y
    V3 u{0, 0, 1};    // widget up = local +Z
    float pitch = 0, yaw = 0;   // degrees, the component rotation
    float roll = 0;             // degrees; 0 for every panel built by frame_from / facing (frame_xz sets it)
    float w = 60, h = 33.75f;   // cm
};

constexpr float kPi = 3.14159265f;

// Axes exactly as FRotationMatrix(pitch, yaw, 0): X = (cp cy, cp sy, sp), Y = (-sy, cy, 0), Z = (-sp cy, -sp sy, cp).
inline Frame frame_from(V3 centre, float pitch_deg, float yaw_deg, float w_cm, float h_cm) {
    const float p = pitch_deg * kPi / 180.f, y = yaw_deg * kPi / 180.f;
    const float cp = std::cos(p), sp = std::sin(p), cy = std::cos(y), sy = std::sin(y);
    Frame f;
    f.c = centre;
    f.n = {cp * cy, cp * sy, sp};
    f.r = {sy, -cy, 0};             // -Y
    f.u = {-sp * cy, -sp * sy, cp}; // +Z
    f.pitch = pitch_deg; f.yaw = yaw_deg; f.w = w_cm; f.h = h_cm;
    return f;
}

// Panel with its front along `n` and its text-up along `up` (made square to n), any roll. Rotator as UE's
// FRotationMatrix::MakeFromXZ + FMatrix::Rotator: Y = Z x X; roll = atan2(Z . Y0, Y . Y0) with Y0 = (-sy, cy, 0).
inline Frame frame_xz(V3 centre, V3 n, V3 up, float w_cm, float h_cm) {
    auto unit = [](V3 v) { const float l = v.len(); return l > 1e-6f ? v * (1.f / l) : V3{0, 0, 1}; };
    auto cross = [](V3 a, V3 b) { return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
    const V3 X = unit(n);
    V3 Z = up - X * up.dot(X);
    if (Z.len() < 1e-4f) Z = std::fabs(X.z) < 0.9f ? V3{0, 0, 1} - X * X.z : V3{1, 0, 0} - X * X.x;
    Z = unit(Z);
    const V3 Y = cross(Z, X);
    Frame f;
    f.c = centre; f.n = X; f.r = Y * -1.f; f.u = Z; f.w = w_cm; f.h = h_cm;
    f.pitch = std::atan2(X.z, std::sqrt(X.x * X.x + X.y * X.y)) * 180.f / kPi;
    f.yaw = std::atan2(X.y, X.x) * 180.f / kPi;
    const float y = f.yaw * kPi / 180.f;
    const V3 Y0{-std::sin(y), std::cos(y), 0};
    f.roll = std::atan2(Z.dot(Y0), Y.dot(Y0)) * 180.f / kPi;
    return f;
}

// Where the game's compass points, flat (z 0), unit (ui_UI.compassAngle): ui_UI.compassLocation when not (0,0,0),
// else gamemode.compassTarget's location, else north. North: with no target the game turns img_compass by
// DegAtan2(-fwd.X, -fwd.Y); with a target by yaw(target - camera) - camera yaw + 180. Both agree when the needle points
// at world yaw 90, so north = +Y. target_kind: 0 north, 1 location, 2 target actor.
inline V3 compass_dir(V3 from, bool have_loc, V3 loc, bool have_actor, V3 actor, int& target_kind) {
    V3 d{0, 1, 0};
    target_kind = 0;
    if (have_loc && (loc.x != 0 || loc.y != 0 || loc.z != 0)) { d = loc - from; target_kind = 1; }
    else if (have_actor) { d = actor - from; target_kind = 2; }
    d.z = 0;
    const float l = d.len();
    if (l < 1e-3f) { target_kind = 0; return {0, 1, 0}; }
    return d * (1.f / l);
}

// Panel at `centre` turned to face `eye` (yaw always; pitch only when tilt is on, clamped to +-max_pitch).
inline Frame facing(V3 centre, V3 eye, float w_cm, float h_cm, bool tilt, float max_pitch = 60.f) {
    const V3 d = eye - centre;
    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    const float yaw = flat > 1e-3f ? std::atan2(d.y, d.x) * 180.f / kPi : 0.f;
    float pitch = tilt ? std::atan2(d.z, std::max(flat, 1e-3f)) * 180.f / kPi : 0.f;
    pitch = std::clamp(pitch, -max_pitch, max_pitch);
    return frame_from(centre, pitch, yaw, w_cm, h_cm);
}

// The game's look-at square in 3D (ui_UI.calcSize: bpCodeLib::BoundingBox2D of ui_UI.hovertextComp = the screen rect of
// that component's bounds). Here: the 8 corners of the world bounds box (origin, extent) projected in perspective onto
// the plane facing the eye, then moved to the box's near side (sphere radius towards the eye, at least near_min cm from
// the eye) and scaled so it covers the same angle. pad adds cm on each side; min_cm is the smallest side. False when the
// eye is inside the box centre (< 1 cm).
inline bool look_rect(V3 o, V3 ext, float radius, V3 eye, float pad, float min_cm, Frame& f, float near_min = 10.f) {
    const float dist = (eye - o).len();
    if (dist < 1.f) return false;
    const Frame f0 = facing(o, eye, 1, 1, true, 89.f);
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 8; ++i) {
        const V3 rel{(i & 1 ? 1 : -1) * ext.x, (i & 2 ? 1 : -1) * ext.y, (i & 4 ? 1 : -1) * ext.z};
        const float k = dist / std::max(dist - rel.dot(f0.n), 1.f);   // nearer corners look bigger
        const float x = rel.dot(f0.r) * k, y = rel.dot(f0.u) * k;
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    const float dn = std::clamp(dist - radius, std::min(near_min, dist * 0.5f), dist), k = dn / dist;
    f = f0;
    f.c = o + (f0.r * ((x0 + x1) * 0.5f) + f0.u * ((y0 + y1) * 0.5f)) * k + f0.n * (dist - dn);
    f.w = std::max((x1 - x0) * k + 2 * pad, min_cm);
    f.h = std::max((y1 - y0) * k + 2 * pad, min_cm);
    return true;
}

// Corner brackets of a w x h rect (cm) in the panel plane (local YZ, front +X, as Card): 4 corners x 2 bars, each bar
// th thick and arm long, both faces. 32 vertices, 96 indices, written into caller arrays (no allocation).
inline void bracket_mesh(float w, float h, float th, float arm, V3 (&p)[32], int32_t (&tri)[96]) {
    const float hw = w / 2, hh = h / 2;
    arm = std::min(arm, std::min(hw, hh));
    int v = 0, t = 0;
    auto quad = [&](float y0, float z0, float y1, float z1) {
        p[v] = {0, y0, z0}; p[v + 1] = {0, y1, z0}; p[v + 2] = {0, y1, z1}; p[v + 3] = {0, y0, z1};
        const int32_t q[12] = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
        for (int32_t i : q) tri[t++] = v + i;
        v += 4;
    };
    for (int sy : {-1, 1}) for (int sz : {-1, 1}) {
        const float cy = sy * hw, cz = sz * hh;
        quad(cy, cz, cy - sy * arm, cz - sz * th);   // horizontal bar along the edge
        quad(cy, cz, cy - sy * th, cz - sz * arm);   // vertical bar
    }
}

// Laser (origin p, unit direction d) against the panel's front. u, v from the top-left corner (0..1), world point,
// distance. True only for a front hit inside the panel (plus `margin` of its size) and closer than max_cm.
inline bool hit(const Frame& f, V3 p, V3 d, float max_cm, float& u, float& v, V3& w, float& dist, float margin = 0.f) {
    const float dn = d.dot(f.n);
    if (dn > -1e-4f) return false;   // pointing away from the front or parallel
    const float t = (f.c - p).dot(f.n) / dn;
    if (t < 0 || t > max_cm) return false;
    w = p + d * t;
    const V3 rel = w - f.c;
    u = 0.5f + rel.dot(f.r) / f.w;
    v = 0.5f - rel.dot(f.u) / f.h;
    dist = t;
    return u >= -margin && u <= 1 + margin && v >= -margin && v <= 1 + margin;
}

// Laser hand buttons -> mouse buttons and wheel. Trigger = left button, the hand's lower face button (A / X) = right
// button, stick up/down = wheel notches. A press only starts on the panel; a held button is released wherever the
// laser is (so a drag can end off the panel and nothing stays pressed).
struct ClickIn {
    bool trig = false, alt = false;   // trigger past its press point (caller's hysteresis), face button
    float stick_y = 0;                // -1..1, + = up
    bool on_panel = false;
    double t = 0;                     // ms
    float u = 0, v = 0;               // where the laser is on the panel (0..1)
};
struct ClickOut {
    int lmb = 0, rmb = 0;   // +1 press, -1 release
    int wheel = 0;          // notches, + = up (away from you)
    bool dbl = false;       // this left press is the second of a double-click (send it before the press)
};
struct ClickSettings {
    float wheel_threshold = 0.6f;
    float wheel_repeat_ms = 200;
    float dbl_ms = 400;      // hud3d_dbl_ms: second press within this time = double-click (0 = never); game window 500 ms
    float dbl_dist = 0.02f;  // and within this part of the panel of the first press
};

class Clicks {
public:
    ClickSettings s;
    bool lmb_down() const { return lmb_; }
    bool rmb_down() const { return rmb_; }
    bool busy() const { return lmb_ || rmb_; }

    ClickOut update(const ClickIn& in) {
        ClickOut o;
        if (in.trig && !trig_was_ && in.on_panel && !lmb_) {
            lmb_ = true; o.lmb = 1;
            if (s.dbl_ms > 0 && in.t - press_t_ <= s.dbl_ms && std::fabs(in.u - press_u_) <= s.dbl_dist && std::fabs(in.v - press_v_) <= s.dbl_dist) {
                o.dbl = true; press_t_ = -1e18;   // a third press starts a new pair
            } else { press_t_ = in.t; press_u_ = in.u; press_v_ = in.v; }
        }
        if (!in.trig && lmb_) { lmb_ = false; o.lmb = -1; }
        if (in.alt && !alt_was_ && in.on_panel && !rmb_) { rmb_ = true; o.rmb = 1; }
        if (!in.alt && rmb_) { rmb_ = false; o.rmb = -1; }
        trig_was_ = in.trig; alt_was_ = in.alt;
        const float a = std::fabs(in.stick_y);
        if (!in.on_panel || a < s.wheel_threshold) { wheel_t_ = -1e18; }
        else if (in.t - wheel_t_ >= s.wheel_repeat_ms) { wheel_t_ = in.t; o.wheel = in.stick_y > 0 ? 1 : -1; }
        return o;
    }
    // Everything up (panel closed): what must still be released.
    ClickOut release_all() {
        ClickOut o;
        if (lmb_) { lmb_ = false; o.lmb = -1; }
        if (rmb_) { rmb_ = false; o.rmb = -1; }
        wheel_t_ = -1e18; press_t_ = -1e18;
        return o;
    }

private:
    bool lmb_ = false, rmb_ = false, trig_was_ = true, alt_was_ = true;   // a button held when the panel opens doesn't press
    double wheel_t_ = -1e18, press_t_ = -1e18;
    float press_u_ = 0, press_v_ = 0;
};

// Smoothly follows a target point (k = dt / smooth, 0 smooth = exact).
inline V3 follow(V3 cur, V3 target, float dt, float smooth) {
    const float k = smooth > 0.001f ? std::min(1.f, dt / smooth) : 1.f;
    return cur + (target - cur) * k;
}

}  // namespace worldui
