// VR hand mesh: PolyOne Studio's "Free Pack - VR Hands (Rigged)" (CC-BY 4.0, https://skfb.ly/pMPEH), converted
// by src/handmesh/polyone_convert.py into scripts\votv_hand_mesh.txt. The game cannot load new skeletal meshes
// without a cooked pak, but it ships the ProceduralMeshComponent plugin (dumps: ProceduralMeshComponent.lua), so:
//   votv_hands.lua (hands_style 4) spawns one ProceduralMeshComponent per hand on the controller frame and marks it
//   by setting BoundsScale to 9000 + side (0 left, 1 right; Lua has no other channel to the plugin);
//   this file finds the marked components, creates the mesh section, and every tick skins the vertices on the CPU
//   (linear blend, 4 bones per vertex) from finger curls driven by the controller (trigger, grip, face buttons)
//   and calls UpdateMeshSection_LinearColor.
// Parameters are written into the UFunction's parameter block at offsets read from its properties, so nothing
// depends on a guessed struct layout. Settings (votv_controls.txt): handsp_* (see HandSettings).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

#include "uevr/API.hpp"

namespace handmesh {
using namespace uevr;

struct V3 {
    float x = 0, y = 0, z = 0;
    V3 operator+(V3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(V3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float dot(V3 o) const { return x * o.x + y * o.y + z * o.z; }
    V3 cross(V3 o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
};
struct M3 {  // columns c[0..2]
    V3 c[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    V3 mul(V3 v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z; }
    V3 tmul(V3 v) const { return {c[0].dot(v), c[1].dot(v), c[2].dot(v)}; }  // transpose * v
    M3 mul(const M3& o) const { M3 r; for (int i = 0; i < 3; ++i) r.c[i] = mul(o.c[i]); return r; }
    M3 tmul(const M3& o) const { M3 r; for (int i = 0; i < 3; ++i) r.c[i] = tmul(o.c[i]); return r; }
};
inline M3 transpose(const M3& m) {
    M3 r;
    r.c[0] = {m.c[0].x, m.c[1].x, m.c[2].x};
    r.c[1] = {m.c[0].y, m.c[1].y, m.c[2].y};
    r.c[2] = {m.c[0].z, m.c[1].z, m.c[2].z};
    return r;
}
inline M3 axis_angle(V3 a, float rad) {  // Rodrigues, right-hand rule on the coordinates
    float c = std::cos(rad), s = std::sin(rad), t = 1 - c;
    M3 m;
    m.c[0] = {t * a.x * a.x + c, t * a.x * a.y + s * a.z, t * a.x * a.z - s * a.y};
    m.c[1] = {t * a.x * a.y - s * a.z, t * a.y * a.y + c, t * a.y * a.z + s * a.x};
    m.c[2] = {t * a.x * a.z + s * a.y, t * a.y * a.z - s * a.x, t * a.z * a.z + c};
    return m;
}

struct Bone { int parent = -1, finger = -1, seg = 0; V3 head; M3 rest; V3 curl{0, 1, 0}; V3 t_local; M3 r_local; };
struct Vert { V3 p, n; float u = 0, v = 0; int b[4]{}; float w[4]{}; };

template <class T> struct TArr { T* data; int32_t num, max; };

struct Hand {
    std::vector<Bone> bones;
    std::vector<Vert> verts;
    std::vector<int32_t> tris;
    std::vector<V3> out_p, out_n;
    std::vector<float> uv;  // FVector2D pairs
    API::UObject* comp = nullptr;
    bool section = false;
    float curl[5] = {0, 0, 0, 0, 0};  // smoothed 0..1 per finger
    float hold = 0;                   // smoothed 0..1 blend into the flashlight grip
    float mirror = 1;                 // -1 on the left hand (hand space keeps +Y right, so swings flip)
    int tip = -1;                     // vertex at the index fingertip (finger touch, votv_touch.lua)
    bool point = false;               // pointing pose active (trigger held, touch_point)
    bool ovr_on = false;              // pose set by the hand pickup (grab_game.hpp): holding a prop / catching
    float ovr[5] = {0, 0, 0, 0, 0};
    bool ovr_bar = false;             // with ovr_on: the flashlight power grip (holding a prop by its handle)
    double press_until[5] = {0, 0, 0, 0, 0};  // typing: finger pressing a key until this time (ms)
    // ATV handlebar copy (votv_atv.lua, 2026-12-01): while the player sits on the ATV the game hides the player actor
    // (ATV_C sit: player.SetActorHiddenInGame(true)), and with it these hands. votv_atv.lua spawns a second
    // ProceduralMeshComponent on the ATV marked BoundsScale 9100 + side; it gets the same skinned mesh every tick, in
    // the grip pose (hold), and Lua keeps it on the handlebar grip.
    API::UObject* twin = nullptr;
    bool twin_section = false;
    // Optimization pass 2026-12-01: the pose last skinned and uploaded. The mesh is re-skinned only when a curl or the
    // hold blend moved more than 0.001, or every 250 ms (picks up menu edits of the pose settings).
    float sk_curl[5] = {-1, -1, -1, -1, -1};
    float sk_hold = -1;
    double sk_t = -1e9;
};

struct HandSettings {
    bool on = true;
    float relax = 0.12f;                     // open hand curl
    float trig_max = 0.85f, grip_max = 0.85f, thumb_press = 0.4f, thumb_grip = 0.25f;
    // Flashlight grip (votv_hands.lua sets BoundsScale 21): absolute joint angles (deg, knuckle..tip) per finger,
    // fitted offline around the game's flashlight barrel (r 3.1 cm, hand scale 0.88; src/handmesh/grip_fit),
    // and the thumb swung onto the top of the barrel: degrees about hand Z (palm normal), then hand X.
    float hold_deg[5][3] = {{0, -15, 15}, {35, 55, 50}, {45, 50, 50}, {35, 50, 50}, {30, 50, 30}};
    float hold_thumb_swing[2] = {-30, 40};
    float seg_deg[3] = {65, 85, 55};         // full curl per joint, fingers
    float thumb_deg[3] = {25, 30, 30};       // full curl per joint, thumb (bends across the palm)
    float speed = 18;                        // smoothing (1/s)
    int winding = 2;                         // triangle order sent to UE: 0 file, 1 flipped, 2 both (handsp_winding)
    int thumb_src = 0;                       // 0 = UEVR per-hand actions, 1 = XInput bit masks below
    uint16_t thumb_bits_r = 0x5080, thumb_bits_l = 0xA040;  // fallback masks (A|X|RTHUMB, B|Y|LTHUMB)
    // Finger touch (user 2026-11-29 16:58, correcting "trigger": "my finger to be pointing and then when I physically
    // push my finger into the keypad it should register"): GRIP held with the trigger released = pointing pose (index
    // straight, other fingers and thumb curled); pulling the trigger as well curls the index (fist).
    // touch_point, touch_point_trig (trigger above this = not pointing), touch_point_curl, touch_point_thumb.
    bool point = true;
    float point_trig = 0.3f, point_curl = 0.9f, point_thumb = 0.5f;
    // Skin (user 2026-11-29: "map the textures from the player model onto the new vr hands"). votv_hands.lua puts the
    // player body material on the hand (inst_kel4_body, texture tex_kel3_skin, from mesh_playerVisible =
    // kerfurOmega_KelSkin). PolyOne UVs do not match that atlas, so each vertex gets a UV on a straight line across
    // the atlas's glove/wrist edge (u 0.205: dark glove at v 0.400, skin at v 0.469, edge at ~0.436): palm and
    // proximal segments = glove, segments >= skin_seg = bare skin, so the hands look like Kel's fingerless gloves.
    // handsp_skin: 0 = PolyOne's own UVs, 1 = glove + skin, 2 = all skin. Read once at load (restart to change).
    int skin = 1, skin_seg = 2;
    // Typing hands (typing.hpp): resting curl over the keyboard per finger (thumb..pinky), the curl a finger dips to
    // while it presses a key, and for how long. typing_curl_*, typing_press, typing_press_ms, typing_speed.
    float type_curl[5] = {0.15f, 0.3f, 0.3f, 0.35f, 0.4f};
    float type_press = 0.7f, type_press_ms = 120, type_speed = 30;
    float uv_glove[2] = {0.205f, 0.400f}, uv_skin[2] = {0.205f, 0.469f};
};

class HandMeshes {
public:
    std::string status;
    HandSettings s;

    bool load(const std::string& text) {
        hands_[0] = Hand{}; hands_[1] = Hand{};
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string kind, side; ls >> kind >> side;
            if (kind.empty() || kind[0] == '#' || side.empty()) continue;
            Hand& h = hands_[side == "R" ? 1 : 0];
            h.mirror = side == "R" ? 1.f : -1.f;
            if (kind == "bone") {
                Bone b; int i; std::string name;
                ls >> i >> b.parent >> b.finger >> b.seg >> name >> b.head.x >> b.head.y >> b.head.z;
                for (auto& c : b.rest.c) ls >> c.x >> c.y >> c.z;
                if ((int)h.bones.size() != i) { status = "bad bone order"; return false; }
                h.bones.push_back(b);
            } else if (kind == "curl") {
                int i; V3 a; ls >> i >> a.x >> a.y >> a.z;
                if (i >= 0 && i < (int)h.bones.size()) h.bones[i].curl = a;
            } else if (kind == "vert") {
                Vert v; ls >> v.p.x >> v.p.y >> v.p.z >> v.n.x >> v.n.y >> v.n.z >> v.u >> v.v;
                for (int k = 0; k < 4; ++k) ls >> v.b[k] >> v.w[k];
                h.verts.push_back(v);
            } else if (kind == "tri") {
                int a, b, c; ls >> a >> b >> c; h.tris.insert(h.tris.end(), {a, b, c});
            }
        }
        for (auto& h : hands_) {
            if (h.bones.empty() || h.verts.empty()) { status = "hand mesh file incomplete"; return false; }
            for (auto& b : h.bones) {
                if (b.parent < 0) { b.r_local = b.rest; b.t_local = b.head; continue; }
                const Bone& p = h.bones[b.parent];
                b.r_local = p.rest.tmul(b.rest);
                b.t_local = p.rest.tmul(b.head - p.head);
            }
            for (auto& v : h.verts) for (int k = 0; k < 4; ++k) if (v.b[k] < 0 || v.b[k] >= (int)h.bones.size()) v.w[k] = 0;
            for (auto t : h.tris) if (t < 0 || t >= (int)h.verts.size()) { status = "bad triangle index"; return false; }
            h.out_p.resize(h.verts.size()); h.out_n.resize(h.verts.size());
            find_tip(h);
            h.uv.clear();
            for (auto& v : h.verts) {
                if (s.skin == 0) { h.uv.push_back(v.u); h.uv.push_back(v.v); continue; }
                float t = 0;  // share of the vertex skinned to bare-skin segments
                for (int k = 0; k < 4; ++k) if (v.w[k] > 0 && h.bones[v.b[k]].seg >= s.skin_seg) t += v.w[k];
                if (s.skin == 2) t = 1;
                t = std::min(1.f, std::max(0.f, t));
                h.uv.push_back(s.uv_glove[0] + (s.uv_skin[0] - s.uv_glove[0]) * t);
                h.uv.push_back(s.uv_glove[1] + (s.uv_skin[1] - s.uv_glove[1]) * t);
            }
        }
        loaded_ = true;
        status = "loaded " + std::to_string(hands_[1].verts.size()) + "+" + std::to_string(hands_[0].verts.size()) + " verts";
        return true;
    }

    // Once per game tick. pad: buttons (XInput bits), lt/rt 0..1. Returns a log line when something changed.
    // Typing: controllers lie still, votv_typing.lua puts the hands over the in-game keyboard; fingers rest in
    // the typing curl and the key's finger dips while a real key is pressed.
    bool typing = false;
    void press(int side, int finger, double t_ms) {
        if (side < 0 || side > 1 || finger < 0 || finger > 4) return;
        hands_[side].press_until[finger] = t_ms + s.type_press_ms;
    }
    bool pressing(int side, double t_ms) const {
        for (double u : hands_[side].press_until) if (u > t_ms) return true;
        return false;
    }
    // Index fingertip in mesh space (cm, unscaled) as currently posed.
    bool tip_local(int side, V3& out) const {
        const Hand& h = hands_[side];
        if (!loaded_ || h.comp == nullptr || !h.section || h.tip < 0) return false;
        out = h.out_p[h.tip];
        return true;
    }
    // The hand's ProceduralMeshComponent (collide_game.hpp inserts its offset part above the hand frame), or null.
    API::UObject* comp(int side) const { const Hand& h = hands_[side & 1]; return h.comp != nullptr && API::UObjectHook::exists(h.comp) ? h.comp : nullptr; }
    std::string comp_name(int side) const {
        const Hand& h = hands_[side];
        if (h.comp == nullptr || !API::UObjectHook::exists(h.comp)) return {};
        std::wstring w = h.comp->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }

    std::string tick(double t_ms, float dt, uint16_t buttons, float lt, float rt) {
        if (!loaded_ || !s.on) return {};
        std::string msg;
        for (int side = 0; side < 2; ++side) {
            Hand& h = hands_[side];
            if (h.comp != nullptr && !API::UObjectHook::exists(h.comp)) { h.comp = nullptr; h.section = false; msg += side ? "right hand gone; " : "left hand gone; "; }
        }
        for (int side = 0; side < 2; ++side) {
            Hand& h = hands_[side];
            if (h.twin != nullptr && (!API::UObjectHook::exists(h.twin) || twin_dropped(h.twin))) { h.twin = nullptr; h.twin_section = false; msg += side ? "right handlebar hand gone; " : "left handlebar hand gone; "; }
        }
        if (t_ms - scan_t_ > 500) { scan_t_ = t_ms; msg += scan(); }
        // controller -> finger targets
        const bool rgrip = buttons & 0x0200, lgrip = buttons & 0x0100;               // shoulders = grips (UEVR)
        bool rface = false, lface = false;
        face_buttons(buttons, lface, rface);
        if (lface != last_face_[0] || rface != last_face_[1]) {
            last_face_[0] = lface; last_face_[1] = rface;
            char b[96]; snprintf(b, sizeof b, "thumb press L=%d R=%d (%s, pad bits 0x%04x); ", lface, rface, face_src_, buttons);
            msg += b;
        }
        for (int side = 0; side < 2; ++side) {
            Hand& h = hands_[side];
            if (h.comp == nullptr || !h.section) continue;
            const float trig = side ? rt : lt;
            const float grip = (side ? rgrip : lgrip) ? 1.f : 0.f;
            const float face = (side ? rface : lface) ? 1.f : 0.f;
            float target[5];
            auto* bs = h.comp->get_property_data<float>(L"BoundsScale");
            // 20 free, 21 holding the flashlight, 22/23 = same with the hand at the flashlight holster (votv_hands.lua)
            const bool hold = !typing && ((bs != nullptr && (std::fabs(*bs - 21.f) < 0.5f || std::fabs(*bs - 23.f) < 0.5f)) || (h.ovr_on && h.ovr_bar) || h.twin != nullptr);
            target[0] = std::max({s.relax, grip * s.thumb_grip, face * s.thumb_press});
            target[1] = std::max(s.relax, trig * s.trig_max);
            for (int f = 2; f < 5; ++f) target[f] = std::max(s.relax, grip * s.grip_max);
            // pointing pose: grip held, trigger below point_trig (0.05 hysteresis); not while holding the flashlight
            const bool point = s.point && !hold && !typing && !h.ovr_on && grip > 0.5f && trig < (h.point ? s.point_trig + 0.05f : s.point_trig);
            if (point != h.point) { h.point = point; msg += std::string(side ? "right" : "left") + (point ? " hand pointing; " : " hand not pointing; "); }
            if (point) {
                target[0] = std::max(target[0], s.point_thumb);
                target[1] = 0;
                for (int f = 2; f < 5; ++f) target[f] = std::max(target[f], s.point_curl);
            }
            if (h.ovr_on && !typing) for (int f = 0; f < 5; ++f) target[f] = h.ovr[f];
            if (typing) for (int f = 0; f < 5; ++f) target[f] = h.press_until[f] > t_ms ? s.type_press : s.type_curl[f];
            const float k = std::min(1.f, dt * (typing ? s.type_speed : s.speed));
            for (int f = 0; f < 5; ++f) h.curl[f] += (target[f] - h.curl[f]) * k;
            h.hold += ((hold ? 1.f : 0.f) - h.hold) * k;
            bool moved = std::fabs(h.hold - h.sk_hold) > 1e-3f || t_ms - h.sk_t > 250;
            for (int f = 0; f < 5 && !moved; ++f) moved = std::fabs(h.curl[f] - h.sk_curl[f]) > 1e-3f;
            if (moved) {
                skin(h);
                update_section(h, h.comp);
                for (int f = 0; f < 5; ++f) h.sk_curl[f] = h.curl[f];
                h.sk_hold = h.hold; h.sk_t = t_ms;
            }
            if (h.twin != nullptr) {
                if (!h.twin_section) {
                    h.twin_section = create_section(h, h.twin);
                    msg += std::string(side ? "right" : "left") + " handlebar hand mesh " + (h.twin_section ? "created (grip pose); " : "FAILED; ");
                } else if (moved) update_section(h, h.twin);
            }
        }
        return msg;
    }

    // votv_hands.lua's per-hand flag (BoundsScale 20..23 once the 9000 marker is consumed), -1 if unknown.
    int flag(int side) {
        Hand& h = hands_[side];
        if (h.comp == nullptr || !API::UObjectHook::exists(h.comp)) return -1;
        auto* bs = h.comp->get_property_data<float>(L"BoundsScale");
        if (bs == nullptr || *bs < 19.5f || *bs > 23.5f) return -1;
        return (int)std::lround(*bs);
    }

    // Hand pickup (grab_game.hpp): curl per finger (thumb..pinky) while a prop is held; off = buttons drive it again.
    // bar: the flashlight power grip instead (a handle, grab.hpp kBarX/kBarZ).
    void set_override(int side, bool on, const float* curl, bool bar = false) {
        Hand& h = hands_[side & 1];
        h.ovr_on = on;
        h.ovr_bar = on && bar;
        if (on && curl != nullptr) for (int f = 0; f < 5; ++f) h.ovr[f] = curl[f];
    }

    // Palm centre in world space (cm) and the hand component's axes (forward/right/up, unit). Palm = halfway from
    // the wrist bone to the mean of the four finger knuckles, 2 cm towards the palm side (mesh -Z, the side the
    // fingers curl to). From the rest pose, so the point doesn't move as the fingers close.
    bool palm_world(int side, V3& out, V3& fx, V3& fy, V3& fz) {
        Hand& h = hands_[side & 1];
        if (!loaded_ || h.comp == nullptr || !h.section || h.bones.empty() || !API::UObjectHook::exists(h.comp)) return false;
        V3 k{}; int n = 0;
        for (auto& b : h.bones) if (b.finger >= 1 && b.seg == 1) { k = k + b.head; ++n; }
        if (n == 0) return false;
        const V3 p = (h.bones[0].head + k * (1.f / n)) * 0.5f + V3{0, 0, -2};
        V3 loc, sc;
        if (!vec_call(h.comp, L"K2_GetComponentLocation", loc) || !vec_call(h.comp, L"GetForwardVector", fx)
            || !vec_call(h.comp, L"GetRightVector", fy) || !vec_call(h.comp, L"GetUpVector", fz)
            || !vec_call(h.comp, L"K2_GetComponentScale", sc)) return false;
        out = loc + fx * (p.x * sc.x) + fy * (p.y * sc.y) + fz * (p.z * sc.z);
        return true;
    }

    // A hand-mesh-space point (cm, before the component scale) in world space.
    bool mesh_world(int side, V3 p, V3& out) {
        Hand& h = hands_[side & 1];
        if (!loaded_ || h.comp == nullptr || !API::UObjectHook::exists(h.comp)) return false;
        V3 loc, fx, fy, fz, sc;
        if (!vec_call(h.comp, L"K2_GetComponentLocation", loc) || !vec_call(h.comp, L"GetForwardVector", fx)
            || !vec_call(h.comp, L"GetRightVector", fy) || !vec_call(h.comp, L"GetUpVector", fz)
            || !vec_call(h.comp, L"K2_GetComponentScale", sc)) return false;
        out = loc + fx * (p.x * sc.x) + fy * (p.y * sc.y) + fz * (p.z * sc.z);
        return true;
    }
    // Wrist (the wrist bone, rest pose) in world space, with the back-of-hand direction (mesh +Z, away from the side
    // the fingers curl to) and the direction from the wrist to the knuckles (made square to it). Unit vectors.
    bool wrist_world(int side, V3& at, V3& back, V3& along) {
        Hand& h = hands_[side & 1];
        if (!loaded_ || h.comp == nullptr || !h.section || h.bones.empty()) return false;
        V3 k{}; int n = 0;
        for (auto& b : h.bones) if (b.finger >= 1 && b.seg == 1) { k = k + b.head; ++n; }
        if (n == 0) return false;
        const V3 w0 = h.bones[0].head;
        V3 a, b, c;
        if (!mesh_world(side, w0, a) || !mesh_world(side, w0 + V3{0, 0, 1}, b) || !mesh_world(side, k * (1.f / n), c)) return false;
        auto unit = [](V3 v) { const float l = std::sqrt(v.dot(v)); return l > 1e-4f ? v * (1.f / l) : V3{0, 0, 1}; };
        back = unit(b - a);
        along = unit((c - a) - back * (c - a).dot(back));
        at = a;
        return true;
    }
    // Axes of the controller frame the hand mesh hangs on (votv_hands.lua `frame`, the mesh's attach parent):
    // forward = where the controller points, up = its top, right = its right. World space.
    bool frame_axes(int side, V3& fx, V3& fy, V3& fz) {
        Hand& h = hands_[side & 1];
        if (!loaded_ || h.comp == nullptr || !API::UObjectHook::exists(h.comp)) return false;
        auto* pp = h.comp->get_property_data<API::UObject*>(L"AttachParent");
        API::UObject* f = pp != nullptr ? *pp : nullptr;
        if (f == nullptr || !API::UObjectHook::exists(f)) return false;
        return vec_call(f, L"GetForwardVector", fx) && vec_call(f, L"GetRightVector", fy) && vec_call(f, L"GetUpVector", fz);
    }
    int mirror(int side) const { return hands_[side & 1].mirror < 0 ? -1 : 1; }

    // Index fingertip in world space (cm) for votv_touch.lua. pointing = pose on and the index actually straight.
    // From the component's own location / axes / scale (plain FVector returns, no FTransform layout assumed).
    bool tip_world(int side, V3& out, bool& pointing, V3* local = nullptr) {
        Hand& h = hands_[side];
        if (!loaded_ || !s.on || h.comp == nullptr || !h.section || h.tip < 0) return false;
        pointing = h.point && h.curl[1] < 0.2f;
        V3 loc, fx, fy, fz, sc;
        if (!vec_call(h.comp, L"K2_GetComponentLocation", loc) || !vec_call(h.comp, L"GetForwardVector", fx)
            || !vec_call(h.comp, L"GetRightVector", fy) || !vec_call(h.comp, L"GetUpVector", fz)
            || !vec_call(h.comp, L"K2_GetComponentScale", sc)) return false;
        const V3 p = h.out_p[h.tip];
        if (local != nullptr) *local = p;
        out = loc + fx * (p.x * sc.x) + fy * (p.y * sc.y) + fz * (p.z * sc.z);
        return true;
    }

private:
    Hand hands_[2];

    static API::UFunction* find_fn(API::UObject* o, const wchar_t* name) {
        for (API::UStruct* c = o->get_class(); c != nullptr; c = c->get_super()) {
            auto* fn = c->find_function(name);
            if (fn != nullptr) return fn;
        }
        return nullptr;
    }
public:
    static bool vec_call(API::UObject* o, const wchar_t* name, V3& out) {
        auto* fn = find_fn(o, name);
        if (fn == nullptr) return false;
        auto* rp = fn->find_property(L"ReturnValue");
        if (rp == nullptr) return false;
        std::vector<uint8_t> buf(std::max(64, fn->get_properties_size()), 0);
        o->process_event(fn, buf.data());
        std::memcpy(&out, buf.data() + rp->get_offset(), sizeof(V3));
        return true;
    }
private:
    // Fingertip = the vertex mostly on the index finger's last bone that lies furthest from that bone's head.
    static void find_tip(Hand& h) {
        int bone = -1, seg = 0;
        for (int i = 0; i < (int)h.bones.size(); ++i)
            if (h.bones[i].finger == 1 && h.bones[i].seg > seg) { seg = h.bones[i].seg; bone = i; }
        h.tip = -1;
        if (bone < 0) return;
        float best = -1;
        for (int v = 0; v < (int)h.verts.size(); ++v) {
            const Vert& x = h.verts[v];
            float w = 0;
            for (int k = 0; k < 4; ++k) if (x.b[k] == bone) w += x.w[k];
            if (w < 0.5f) continue;
            const V3 d = x.p - h.bones[bone].head;
            const float l = d.dot(d);
            if (l > best) { best = l; h.tip = v; }
        }
    }
    bool last_face_[2] = {false, false};
    const char* face_src_ = "";
    bool actions_tried_ = false;
    UEVR_ActionHandle act_[4] = {};  // A/B right, A/B left (= X/Y), from UEVR's own per-hand actions
    UEVR_ActionHandle act_click_ = nullptr;

    // Per-hand thumb buttons. UEVR's per-hand actions say which hand pressed what; the XInput pad UEVR
    // fills does not (user 2026-11-29: X and A both bent the right thumb). Fallback: live bit masks.
    void face_buttons(uint16_t buttons, bool& l, bool& r) {
        if (!actions_tried_) {
            actions_tried_ = true;
            const char* names[4] = {"/actions/default/in/AButtonRight", "/actions/default/in/BButtonRight",
                                    "/actions/default/in/AButtonLeft", "/actions/default/in/BButtonLeft"};
            for (int i = 0; i < 4; ++i) act_[i] = API::VR::get_action_handle(names[i]);
            act_click_ = API::VR::get_action_handle("/actions/default/in/JoystickClick");
        }
        if (s.thumb_src == 0 && act_[0] && act_[1] && act_[2] && act_[3]) {
            face_src_ = "uevr actions";
            r = API::VR::is_action_active_any_joystick(act_[0]) || API::VR::is_action_active_any_joystick(act_[1]);
            l = API::VR::is_action_active_any_joystick(act_[2]) || API::VR::is_action_active_any_joystick(act_[3]);
            if (act_click_) {
                r = r || API::VR::is_action_active(act_click_, API::VR::get_right_joystick_source());
                l = l || API::VR::is_action_active(act_click_, API::VR::get_left_joystick_source());
            }
            return;
        }
        face_src_ = "pad masks";
        r = (buttons & s.thumb_bits_r) != 0;
        l = (buttons & s.thumb_bits_l) != 0;
    }
    bool loaded_ = false;
    double scan_t_ = -1e9;
    API::UFunction* fn_create_ = nullptr;
    API::UFunction* fn_update_ = nullptr;

    std::string scan() {
        static auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
        if (cls == nullptr) return "ProceduralMeshComponent class not found; ";
        std::string msg;
        for (auto* o : cls->get_objects_matching()) {
            auto* bs = o->get_property_data<float>(L"BoundsScale");
            if (bs != nullptr && *bs > 9099.5f && *bs < 9101.5f) {   // votv_atv.lua handlebar copy
                const int side = *bs > 9100.5f ? 1 : 0;
                *bs = 24.f;
                Hand& h = hands_[side];
                h.twin = o; h.twin_section = false;
                msg += std::string(side ? "right" : "left") + " handlebar hand found; ";
                continue;
            }
            if (hands_[0].comp != nullptr && hands_[1].comp != nullptr) continue;
            if (bs == nullptr || *bs < 8999.5f || *bs > 9001.5f) continue;
            const int side = *bs > 9000.5f ? 1 : 0;
            *bs = 20.f;  // marker consumed; large bounds keep the moved vertices from being culled per eye
            Hand& h = hands_[side];
            h.comp = o; h.section = create_section(h, o);
            msg += std::string(side ? "right" : "left") + " hand mesh " + (h.section ? "created; " : "FAILED; ");
        }
        return msg;
    }

    void skin(Hand& h) {
        const size_t nb = h.bones.size();
        std::vector<M3> R(nb); std::vector<V3> T(nb), S_t(nb); std::vector<M3> S_r(nb);
        for (size_t i = 0; i < nb; ++i) {
            const Bone& b = h.bones[i];
            M3 local = b.r_local;
            V3 pos = b.t_local;
            if (b.finger >= 0 && b.seg >= 1 && b.seg <= 3) {
                constexpr float D2R = 3.14159265f / 180.f;
                const float free = (b.finger == 0 ? s.thumb_deg : s.seg_deg)[b.seg - 1] * h.curl[b.finger];
                const float deg = free + (s.hold_deg[b.finger][b.seg - 1] - free) * h.hold;
                local = local.mul(axis_angle(b.curl, deg * D2R));
                if (b.finger == 0 && b.seg == 1 && h.hold > 0) {  // thumb base swings about the hand's own axes
                    local = axis_angle({0, 0, 1}, h.mirror * s.hold_thumb_swing[0] * h.hold * D2R).mul(local);
                    local = axis_angle({1, 0, 0}, h.mirror * s.hold_thumb_swing[1] * h.hold * D2R).mul(local);
                }
            }
            if (b.parent < 0) { R[i] = local; T[i] = pos; }
            else { R[i] = R[b.parent].mul(local); T[i] = T[b.parent] + R[b.parent].mul(pos); }
            // skin transform: p' = R_i * rest_i^T * (p - head_i) + T_i
            M3 rt = transpose(b.rest);
            S_r[i] = R[i].mul(rt);
            S_t[i] = T[i] - S_r[i].mul(b.head);
        }
        for (size_t v = 0; v < h.verts.size(); ++v) {
            const Vert& x = h.verts[v];
            V3 p{}, n{};
            for (int k = 0; k < 4; ++k) {
                if (x.w[k] <= 0) continue;
                const int b = x.b[k];
                p = p + (S_r[b].mul(x.p) + S_t[b]) * x.w[k];
                n = n + S_r[b].mul(x.n) * x.w[k];
            }
            const float l = std::sqrt(n.dot(n));
            h.out_p[v] = p; h.out_n[v] = l > 1e-6f ? n * (1.f / l) : x.n;
        }
    }

    // Writes one parameter at its own offset. Names as in the header dump (UE4.27: "normals" is lower case).
    static bool put(uint8_t* buf, API::UFunction* fn, std::initializer_list<const wchar_t*> names, const void* src, size_t size) {
        for (auto* n : names) {
            auto* prop = fn->find_property(n);
            if (prop != nullptr) { std::memcpy(buf + prop->get_offset(), src, size); return true; }
        }
        return false;
    }
    template <class T> static TArr<T> arr(const std::vector<T>& v) { return {const_cast<T*>(v.data()), (int32_t)v.size(), (int32_t)v.size()}; }
    template <class T> static TArr<T> arr(const T* p, size_t n) { return {const_cast<T*>(p), (int32_t)n, (int32_t)n}; }

    // votv_atv.lua sets BoundsScale 0 on a handlebar copy just before destroying it (it lingers until GC, ~9 s).
    static bool twin_dropped(API::UObject* o) {
        auto* bs = o->get_property_data<float>(L"BoundsScale");
        return bs == nullptr || std::fabs(*bs - 24.f) > 0.5f;
    }
    bool create_section(Hand& h, API::UObject* comp) {
        auto* cls = comp->get_class();
        fn_create_ = fn_create_ ? fn_create_ : cls->find_function(L"CreateMeshSection_LinearColor");
        fn_update_ = fn_update_ ? fn_update_ : cls->find_function(L"UpdateMeshSection_LinearColor");
        if (fn_create_ == nullptr || fn_update_ == nullptr) return false;
        skin(h);
        std::vector<uint8_t> buf(std::max(256, fn_create_->get_properties_size()), 0);
        const int32_t section = 0; const bool collision = false;
        auto pv = arr<V3>(h.out_p.data(), h.out_p.size());
        auto pn = arr<V3>(h.out_n.data(), h.out_n.size());
        // Run 16:32 (user): objects showed through the hand, as if only its far side were drawn (front faces
        // culled). 0 = file order, 1 = flipped, 2 = both (default: whichever side faces the eye is drawn).
        std::vector<int32_t> draw;
        for (size_t i = 0; i + 2 < h.tris.size(); i += 3) {
            const int32_t a = h.tris[i], b = h.tris[i + 1], c = h.tris[i + 2];
            if (s.winding != 1) draw.insert(draw.end(), {a, b, c});
            if (s.winding != 0) draw.insert(draw.end(), {a, c, b});
        }
        auto pt = arr(draw);
        auto pu = arr<float>(h.uv.data(), h.verts.size());  // FVector2D count
        bool ok = put(buf.data(), fn_create_, {L"SectionIndex"}, &section, 4)
            && put(buf.data(), fn_create_, {L"Vertices"}, &pv, sizeof(pv))
            && put(buf.data(), fn_create_, {L"Triangles"}, &pt, sizeof(pt));
        if (!ok) return false;
        put(buf.data(), fn_create_, {L"normals", L"Normals"}, &pn, sizeof(pn));
        put(buf.data(), fn_create_, {L"UV0"}, &pu, sizeof(pu));
        put(buf.data(), fn_create_, {L"bCreateCollision"}, &collision, 1);
        comp->process_event(fn_create_, buf.data());
        return true;
    }

    void update_section(Hand& h, API::UObject* comp) {
        std::vector<uint8_t> buf(std::max(256, fn_update_->get_properties_size()), 0);
        const int32_t section = 0;
        auto pv = arr<V3>(h.out_p.data(), h.out_p.size());
        auto pn = arr<V3>(h.out_n.data(), h.out_n.size());
        put(buf.data(), fn_update_, {L"SectionIndex"}, &section, 4);
        put(buf.data(), fn_update_, {L"Vertices"}, &pv, sizeof(pv));
        put(buf.data(), fn_update_, {L"normals", L"Normals"}, &pn, sizeof(pn));
        comp->process_event(fn_update_, buf.data());
    }
};

}  // namespace handmesh
