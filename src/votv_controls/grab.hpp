// VOTV VR: hand pickup and Half-Life: Alyx-style pull (pure logic, no UEVR calls, unit-tested in grab_test.cpp).
//
// User 2026-11-29: "physically pick up objects with my hand and have the hand do a grabbing pose depending on the
// object", and "highlight items and then pull them towards me and catch them". The game itself still does every
// pick-up, carry and drop (mainPlayer_C, dumps/blueprints/main/mainPlayer.txt):
//   - E released with a physics prop as the look target: playerGrabbed_pre -> useAction -> pickupObject ->
//     grabHandle (PhysicsHandle) grabs it; E pressed while grabbing: dropGrabObject (justDropped skips the release).
//   - Each tick while carrying: grabHandle target = arm(grabLen).end (camera manager + forward x grabLen, which
//     votv_hand_aim.lua puts on the right controller), rotation = grabTargetRotation (copied from grabrot).
// This machine only decides when to tap E and what to aim the game's look ray at; votv_controls.cpp (GrabGlue)
// reads the game state, sends the taps, and while a prop is held in the hand writes grabLen (how far along the
// hand ray it sits) and grabrot/grabTargetRotation (it turns with the wrist).
//
//   near: grip pressed with the palm within grab_reach_cm of a loose physics prop -> look ray aimed at that prop
//         (votv_aim event to votv_hand_aim.lua), E tapped, the game picks it up -> held in the hand until the grip
//         is released (E tapped again = the game's drop; the prop keeps its velocity, so letting go mid-swing throws).
//   far:  (user 2026-11-30: "only ... when I point towards an item with my palm") the palm aims: a loose prop
//         within pull_cone_deg of the palm's normal and pull_range_cm, out of reach, becomes the pull candidate;
//         the game's look ray is locked on it so the game's own HUD bracket marks it (the game's trace also
//         confirms nothing blocks it). Grip pressed with a candidate -> it stays locked as the look target
//         (highlighted by the game's own marker); a wrist flick (fast turn) or a pull towards you -> E tapped, the
//         game grabs it, grabLen shrinks over pull_s so it flies into the hand; still gripping = caught and held,
//         grip released in flight = it keeps flying at you (grip again near it to catch).
//   anything else (doors, buttons, heavy props, the left-grip layer + grip): grip is the game's E as before.
#pragma once

#include <algorithm>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace grab {

struct V { float x = 0, y = 0, z = 0; };
inline V add(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V mul(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float len(V a) { return std::sqrt(dot(a, a)); }

// Rotation matrix as three world-space axis columns (local X, Y, Z), like UE's FRotationMatrix rows.
struct M { V x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; };
inline V mv(const M& m, V v) { return add(add(mul(m.x, v.x), mul(m.y, v.y)), mul(m.z, v.z)); }   // local -> world
inline V mtv(const M& m, V v) { return {dot(m.x, v), dot(m.y, v), dot(m.z, v)}; }                 // world -> local
inline M mm(const M& a, const M& b) { return {mv(a, b.x), mv(a, b.y), mv(a, b.z)}; }              // a * b
inline M mtm(const M& a, const M& b) { return {mtv(a, b.x), mtv(a, b.y), mtv(a, b.z)}; }          // a^T * b

struct Rot { float pitch = 0, yaw = 0, roll = 0; };   // FRotator order and meaning, degrees

constexpr float kDeg = 3.14159265358979f / 180.f;

// UE4 FRotationMatrix(FRotator): the world directions of the rotated local axes.
inline M from_rot(Rot r) {
    const float sp = std::sin(r.pitch * kDeg), cp = std::cos(r.pitch * kDeg);
    const float sy = std::sin(r.yaw * kDeg), cy = std::cos(r.yaw * kDeg);
    const float sr = std::sin(r.roll * kDeg), cr = std::cos(r.roll * kDeg);
    M m;
    m.x = {cp * cy, cp * sy, sp};
    m.y = {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    m.z = {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return m;
}

// UE4 FMatrix::Rotator().
inline Rot to_rot(const M& m) {
    Rot r;
    r.pitch = std::atan2(m.x.z, std::sqrt(m.x.x * m.x.x + m.x.y * m.x.y)) / kDeg;
    r.yaw = std::atan2(m.x.y, m.x.x) / kDeg;
    const M s = from_rot({r.pitch, r.yaw, 0});
    r.roll = std::atan2(dot(m.z, s.y), dot(m.y, s.y)) / kDeg;
    return r;
}

// Rotation angle between two orientations, degrees (0..180).
inline float angle_between(const M& a, const M& b) {
    const M d = mtm(a, b);
    const float c = std::clamp((d.x.x + d.y.y + d.z.z - 1.f) * 0.5f, -1.f, 1.f);
    return std::acos(c) / kDeg;
}

// Distance from a point to an axis-aligned box (origin, half extents); 0 inside.
inline float box_dist(V p, V origin, V ext) {
    const V d = sub(p, origin);
    const V o{std::max(0.f, std::fabs(d.x) - ext.x), std::max(0.f, std::fabs(d.y) - ext.y), std::max(0.f, std::fabs(d.z) - ext.z)};
    return len(o);
}

// Heavy props (user 2026-12-02: "E pulls a large object around, Shift+E on a corner lifts it from that corner").
// Points in the component's scaled local frame (mesh bounds mn..mx times scale). Distance to the nearest box corner.
inline float corner_dist(V p, V mn, V mx) {
    const V c{p.x < (mn.x + mx.x) * 0.5f ? mn.x : mx.x, p.y < (mn.y + mx.y) * 0.5f ? mn.y : mx.y, p.z < (mn.z + mx.z) * 0.5f ? mn.z : mx.z};
    return len(sub(p, c));
}
// Cart handle (scrap box): a bar across local Y at the nearer local-X end of the bounds, `in` cm in from that end and
// `down` cm below the top; the grab zone runs from the bar up to `up` cm above it (user 2026-12-03: "be from the handle
// and like 10 cm over it"). at = the zone point nearest p (the hand sticks there); returns p's distance to it.
inline float cart_handle(V p, V mn, V mx, float in, float down, V& at, float up = 0) {
    const float bar = mx.z - down;
    at = {p.x < (mn.x + mx.x) * 0.5f ? mn.x + in : mx.x - in, std::clamp(p.y, mn.y, mx.y), std::clamp(p.z, bar, bar + std::max(up, 0.f))};
    return len(sub(p, at));
}

// Middle of the three half extents: the size the hand wraps around (bottle 3x3x12 -> 3, board 1x20x30 -> 20).
// ---- grip spots (user 2026-11-29: the luggage is held by its bottom, "I should be holding the handle") ----
// The game's physics handle holds a prop by its centre of mass. A grip spot is the point of the prop that sits in
// the hand instead; GrabGlue moves the hold target so that spot, not the centre, stays at the hand.
//   handle props (grab_handles list, e.g. the suitcase): the bar on top of the mesh bounds (Z max - grab_handle_depth,
//     centred), running along the longer horizontal axis, held in the flashlight power grip, the prop standing upright
//     below the palm when the palm faces down (a trolley case on its wheels).
//   everything else: the prop's surface point closest to the palm when it was taken (or caught), so it stays held
//     where the hand took it.
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V norm(V a) { const float l = len(a); return l > 1e-6f ? mul(a, 1.f / l) : V{1, 0, 0}; }

// Hand-mesh space (cm, before the component scale): +X fingers, -Z palm side, +Y right; mirror = -1 on the left
// hand. The flashlight power grip (handsp_hold_*, src/handmesh/grip_fit, votv_hands.lua GRIP) closes around a bar
// through this point, tilted 20 deg (index end towards the fingers).
constexpr float kBarX = 6.f, kBarZ = -3.67f, kBarTiltDeg = 20.f;
inline V bar_axis(int mirror) { return norm({-std::sin(kBarTiltDeg * kDeg), (float)mirror * std::cos(kBarTiltDeg * kDeg), 0}); }

struct HandleGrip { V spot; M rel; };   // spot: component space (cm, scaled); rel: prop rotation in the hand frame
// bmin/bmax: the static mesh's local bounds (unscaled), scale: the component scale, cur: the prop's current
// rotation in the hand frame (of the two ways round the bar, the one nearer to it is taken).
inline HandleGrip handle_grip(V bmin, V bmax, V scale, float depth, int mirror, const M& cur) {
    const V lo{bmin.x * scale.x, bmin.y * scale.y, bmin.z * scale.z}, hi{bmax.x * scale.x, bmax.y * scale.y, bmax.z * scale.z};
    HandleGrip g;
    g.spot = {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, std::max(hi.z - depth, (lo.z + hi.z) * 0.5f)};
    const V e1 = std::fabs(hi.x - lo.x) >= std::fabs(hi.y - lo.y) ? V{1, 0, 0} : V{0, 1, 0};   // bar along the longer side
    const V e3{0, 0, -1};                                                                    // body hangs below the bar
    const V e2 = cross(e3, e1);
    const V a = bar_axis(mirror);
    // body below the palm: palm down = the prop upright (user 2026-11-29: "hand palm down ... the luggage in its
    // neutral position, with the wheels touching the ground"; the suitcase's bar is its pulled-out trolley handle)
    const V d{0, 0, -1};
    float best = 1e9f;
    for (float sgn : {1.f, -1.f}) {
        const V h1 = mul(a, sgn), h3 = d, h2 = cross(h3, h1);
        // rel maps prop-local axes to hand-local: rel * e_i = h_i  (rel = H * E^T)
        const M H{h1, h2, h3};
        const M Et{{e1.x, e2.x, e3.x}, {e1.y, e2.y, e3.y}, {e1.z, e2.z, e3.z}};
        const M r = mm(H, Et);
        const float ang = angle_between(r, cur);
        if (ang < best) { best = ang; g.rel = r; }
    }
    return g;
}

// Broom (grab_broom_*, 2026-12-01): held like a real broom. Mesh /Game/meshes/mop/broom (exported with tools\handmesh,
// 2026-12-01): handle along local +Z up to z 156, a 64 cm wide push-broom head (along X) at z -11..4, so the head is
// the bounds' min Z. The hand closes around the handle grip_cm above the head end; the head points along the
// controller's forward tipped tilt_deg down (about the controller's right axis), its wide side across. hand: the hand
// frame rel is kept in (as capture_rel); ctl: the controller frame (forward, right, up). turn: extra rotation in the
// broom's own frame (yaw = spin about the handle), grab_broom_pitch/yaw/roll (+180 yaw with grab_broom_flip).
// 2026-12-01 headset test (user): the first build faced the wrong way. Its head was in front and down (as grab_test
// checks), so a half turn that keeps the head there is one about the handle: local +X now = controller LEFT (was
// right), so local +Y (the face the mesh's bristles slant from) points forward-up instead of back at the player.
inline HandleGrip broom_grip(V bmin, V bmax, V scale, float grip_cm, float tilt_deg, Rot turn, const M& hand, const M& ctl) {
    const V lo{bmin.x * scale.x, bmin.y * scale.y, bmin.z * scale.z}, hi{bmax.x * scale.x, bmax.y * scale.y, bmax.z * scale.z};
    HandleGrip g;
    g.spot = {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, std::min(lo.z + grip_cm, hi.z)};
    const float a = tilt_deg * kDeg;
    const V up = norm(sub(mul(ctl.z, std::sin(a)), mul(ctl.x, std::cos(a))));   // local +Z: from the head towards the top
    const V side = norm(sub(mul(ctl.y, -1), mul(up, -dot(ctl.y, up))));          // local +X: across the head (controller left)
    g.rel = mtm(hand, mm(M{side, cross(up, side), up}, from_rot(turn)));
    return g;
}

// Hold target for the centre of mass: hand spot G (world), hand rotation, prop rotation in the hand, the centre of
// mass and the grip spot in component space.
inline V hold_target(V G, const M& hand, const M& rel, V com_local, V spot_local) {
    return add(G, mv(mm(hand, rel), sub(com_local, spot_local)));
}

inline bool in_list(const std::string& list, const std::string& name) {
    if (name.empty()) return false;
    size_t i = 0;
    while (i < list.size()) {
        while (i < list.size() && (list[i] == ',' || list[i] == ' ' || list[i] == ';')) ++i;
        size_t j = i;
        while (j < list.size() && list[j] != ',' && list[j] != ' ' && list[j] != ';' && list[j] != '\r' && list[j] != '\n') ++j;
        if (j > i && list.compare(i, j - i, name) == 0) return true;
        if (j < list.size() && (list[j] == '\r' || list[j] == '\n')) break;
        i = j;
    }
    return false;
}

inline float mid_extent_raw(V ext) {
    float a[3] = {std::fabs(ext.x), std::fabs(ext.y), std::fabs(ext.z)};
    std::sort(a, a + 3);
    return a[1];
}

// Palm aim (pull candidate): palm point P, unit palm normal n, prop bounds (origin, half extents). Returns the
// score (0..1, share of the cone used, less = better) or -1 when it doesn't count: within reach (that is a hand
// pick-up), beyond range, behind the palm, or outside the cone (widened by the prop's apparent size).
inline float palm_score(V P, V n, V origin, V ext, float reach, float range, float cone_deg) {
    const float d = box_dist(P, origin, ext);
    if (d <= reach || d > range) return -1;
    const V to = sub(origin, P);
    const float l = len(to);
    if (l < 1e-3f) return -1;
    const float c = std::clamp(dot(to, n) / l, -1.f, 1.f);
    if (c <= 0) return -1;
    const float ang = std::acos(c) / kDeg;
    const float sz = std::atan2(mid_extent_raw(ext), l) / kDeg;
    if (ang > cone_deg + sz) return -1;
    return ang / (cone_deg + sz);   // 0 = dead on the palm line, 1 = the cone's edge
}

inline float mid_extent(V ext) {
    float a[3] = {std::fabs(ext.x), std::fabs(ext.y), std::fabs(ext.z)};
    std::sort(a, a + 3);
    return a[1];
}

struct Settings {
    bool on = true;               // grab_on
    float reach_cm = 10;          // grab_reach_cm: palm to the prop's bounds for a hand pick-up
    float hold_cm = 8;            // grab_hold_cm: held prop's centre along the hand ray, plus size_k x its size
    float size_k = 0.5f;          // grab_size_k
    float tap_ms = 60;            // grab_tap_ms: how long the E taps are held
    float aim_after_ms = 80;      // grab_aim_ms: look ray stays on the prop this long after the tap
    float wait_ms = 400;          // grab_wait_ms: time for the game to start carrying after the tap
    float curl_small = 0.95f, curl_large = 0.3f;   // grab_curl_small/large: finger curl for small / large props
    float size_small = 1.5f, size_large = 12;      // grab_size_small/large: their sizes (cm, middle half extent)
    bool pull = true;             // pull_on
    float flick_dps = 300;        // pull_flick_dps: wrist turn speed that pulls
    float flick_cms = 120;        // pull_flick_cms: hand speed towards the head that pulls
    float arm_ms = 120;           // pull_arm_ms: ignore motion this long after the grip press
    float pull_s = 0.45f;         // pull_time_s: flight time to the hand
    bool grip_spot = true;        // grab_grip: hold props by their grip spot (handle / where the hand took them)
    std::string handles = "prop_container_suitcase_C";   // grab_handles: classes held by the bar on top
    // held object adjust, all objects, live (user 2026-11-29: "let me adjust the position and orientation of the
    // object as well as my hand when holding it ... a global setting"): offset in the hand frame (cm: forward along
    // the fingers, right, up = back of the hand), turn (deg) in the hand frame, hand pose while holding.
    // 2026-12-01: offset and turn are in the controller's frame (forward = where it points, up = its top), not the hand mesh's.
    // 2026-12-02 (user: "configure the placement ... individually in each hand"): one set per hand, [0] left, [1] right
    // (grab_ctl_l_* / grab_ctl_r_*); grab_ctl_mirror = the right hand uses the left's values mirrored (y, yaw, roll negated).
    float obj_off[2][3] = {};       // grab_ctl_l_x/y/z, grab_ctl_r_x/y/z
    bool exact = true;              // grab_exact: stiff carry spring while held (object stays on the hand), 0 = game's floaty carry
    float obj_rot[2][3] = {};       // grab_ctl_l_pitch/yaw/roll, grab_ctl_r_pitch/yaw/roll
    int hand_pose = 0;              // grab_hand_pose: 0 auto (size curl, fist on handles), 1 fist, 2 curl below
    float hand_curl = 0.8f;         // grab_hand_curl
    float handle_depth = 2;       // grab_handle_depth: bar centre below the top of the bounds (cm)
    // grab_piles (2026-12-02): loose physics things that are not prop_C (prop_garbageClump_C, the rolling chip balls) are
    // picked up like props, and a grip on a chip pile (actorChipPile_C) or trash pile (trashBitsPile_C) taps the game's E
    // on it (its playerGrabbed: a chip pile spawns a garbage ball straight into the carry, a trash pile drops a trash item)
    bool piles = true;
    bool note_pickup = true;      // notes_pickup: grip on a pinned single-page note picks it up (the game's grab wake) instead of E = read
    bool broom = true;            // grab_broom: brooms held by the handle, head down in front (broom_grip)
    std::string brooms = "prop_broom_C,prop_broom_Child_C";   // grab_brooms (text): broom classes (also broom_game.hpp)
    float broom_grip_cm = 110;    // grab_broom_grip_cm: hand this far up the handle from the head end
    float broom_tilt_deg = 60;    // grab_broom_tilt: head this far below the controller's pointing direction
    float broom_off[3] = {0, 0, 0};   // grab_broom_x/y/z: extra offset in the controller frame (cm), live
    float broom_rot[3] = {0, 0, 0};   // grab_broom_pitch/yaw/roll: extra turn in the broom's frame (yaw = about the handle), live
    bool broom_flip = false;          // grab_broom_flip: +180 yaw (turn it round on the handle)
    // grab_broom_fingers (v3; replaces grab_broom_pose, which was off by default so the finger rows did nothing):
    // 1 = the hand(s) holding a broom use broom_curl, 0 = the flashlight power grip
    bool broom_fingers = true;
    float broom_curl[2][5] = {{0.7f, 0.85f, 0.85f, 0.85f, 0.85f}, {0.7f, 0.85f, 0.85f, 0.85f, 0.85f}};   // grab_broom_curl_l_* / _r_* (thumb..pinky), 0..1
    float mesh_rot[3] = {0, 0, 90};   // handsp_pitch/yaw/roll: the hand mesh's own turn on its frame (votv_hands.lua place_poly), to undo the
                                      // broom hand turn (grab_broom_hand_*) so the broom turns with the hand
    bool far_carry = false;       // grab_far_carry: 1 = allow the game's own floating carry (flat-game E pick-up from afar)
    float adopt_cm = 25;          // grab_adopt_cm: a carry the game starts this close to the gripping hand goes into the hand
    float catch_ms = 500;         // pull_catch_ms: after the flight, this long to close the grip and catch it before it drops
    bool pull_palm = true;        // pull_palm: 1 = aim pulls with the palm, 0 = the controller's pointing ray (old)
    float pull_cone_deg = 12;     // pull_cone_deg: how far off the palm's line an object may be
    float pull_range_cm = 200;    // pull_range_cm: farthest pull (the game's own look reach is 200 cm, armLength)
    float pull_face_deg = 60;     // pull_face_deg: palm must face away from the eyes within this angle to aim
    // user 2026-12-01: "can still open doors from a distance ... trigger must not use things from afar". A grip with
    // nothing at the palm fell back to the game's E on the hand ray's target (up to armLength 200 cm away).
    bool far_use = false;         // grab_far_use: 1 = that fallback E works at any distance (old)
    float use_reach_cm = 30;      // grab_use_reach_cm: the game's look hit must be this close to the palm for the E
    bool stash = true;            // stash_on: grip released with the hand over a shoulder = into the backpack (shoulder.hpp)
    bool pull_hl = true;          // pull_highlight: the game's own highlight glow (eff_groundHighlight) on the pull candidate
    float hl_scale = 1;           // pull_highlight_size: its scale
    // either hand / both hands (user 2026-11-30: "let me be able to do that with either hand ... hold an item with
    // both hands at the same time ... swap which hand I am currently holding an item with"). The game carries one
    // loose object (one grabHandle, mainPlayer_C), so both hands share it: the second hand gripping the held object
    // joins it, letting go with the first hand leaves it in the second (the swap).
    bool either_hand = true;      // grab_either_hand: the off hand (left, or right when left-handed) picks up and pulls too
    bool two_hand = true;         // grab_two_hand: the other hand gripping the held object holds it with both hands
    float two_reach_cm = 12;      // grab_two_reach_cm: palm to the held object's bounds for the second hand to join
    // second object (user 2026-12-01: "if I am carrying something in my left hand, I can still use the alyx function
    // to pick up items (as long with the regular pick up) in the other hand"): the game has one carry (grabHandle), so
    // the free hand's object rides the mod's own PhysicsHandle, set up the way the game's light carry is
    bool second = true;           // grab_second: the free hand picks up / pulls a second object while one is carried
    bool catch_on = true;         // grab_catch: a grip pressed while something flies at the hand catches it as it arrives
    float catch_seek_ms = 400;    // grab_catch_ms: how long a pressed grip keeps waiting for it
    float catch_look_cm = 100;    // grab_catch_look_cm: how far from the palm a flying object counts at the press
    float catch_speed_cms = 100;  // grab_catch_speed: slower objects are not "flying"
    float catch_ahead_ms = 30;    // grab_catch_ahead_ms: an object this close in time to the palm (its own speed) counts as there
    bool haptic = true;           // grab_haptic
    float haptic_amp = 0.35f;     // grab_haptic_amp
    // heavy props (propData.heavy, the game's drag): grip = the game's E with the look ray on the palm's contact point.
    // Near a corner the game's Shift+E (heavyGrab: lifted from that point, which follows the palm), else plain E
    // (heavyPull: dragged along the floor, the pull point follows the palm). Carts: handle = plain E, elsewhere Shift+E.
    bool heavy = true;            // grab_heavy
    float corner_cm = 15;         // grab_heavy_corner_cm: palm this close to a bounds corner = lift from the corner
    std::string carts = "prop_openContainer_scrapbox_C";   // grab_carts (text): classes with push handles at both ends
    float cart_reach_cm = 12;     // grab_cart_reach_cm: palm to the handle bar
    float cart_in_cm = 4;         // grab_cart_handle_in: bar in from the front/back end of the mesh bounds
    float cart_down_cm = 4;       // grab_cart_handle_down: bar below the top of the mesh bounds
    float cart_up_cm = 10;        // grab_cart_handle_up: grab zone height above the bar (hands stick at their height in it)
    bool cart_steer = true;       // grab_cart_steer: a dragged heavy prop turns with the hands (and with smooth turn)
    float top_cm = 15;            // grab_heavy_top_cm: palm this close below a heavy prop's top = lift it, else push/pull
    float one_hand_pct = 80;      // grab_heavy_one_pct: drag speed with one hand, % of the game's heavy-drag speed
    float lift_stiff = 10000;     // grab_heavy_lift: drive strength when lifting a heavy prop (the game's carry: 10000)
    bool cart_pin = true;         // grab_cart_pin: hands on a handle stay on it (like the ATV handlebar)
    float cart_hand[3] = {0, 0, 0};   // grab_cart_hand_x/y/z: stuck hand's palm offset from the bar (cm, the hand's frame)
};

enum class St { Idle, Pass, Tap, Wait, Hold, Armed, Pull, Catch, Drop, Masked, Stash, Seek };
inline const char* name(St s) {
    switch (s) {
        case St::Idle: return "idle"; case St::Pass: return "pass"; case St::Tap: return "tap"; case St::Wait: return "wait";
        case St::Hold: return "hold"; case St::Armed: return "armed"; case St::Pull: return "pull"; case St::Drop: return "drop";
        case St::Masked: return "masked"; case St::Catch: return "catch"; case St::Stash: return "stash";
        case St::Seek: return "seek";
    }
    return "?";
}

// One sample per tick, from GrabGlue.
struct In {
    double t = 0;            // ms
    bool grip = false;       // the use hand's grip, physically (before any masking)
    bool other_mask = false; // the grip was already kept from the game (holster, keypad finger)
    bool layer = false;      // the other hand's grip (grip layer): plain E
    bool blocked = false;    // no new hand pick-ups now (menu open, typing, menu pointer, computer view, no hand)
    bool abort = false;      // stop and give everything back to the game (no pawn, focus lost, plugin disabled)
    bool at_palm = false;       // at the press: a loose prop within reach of the palm
    bool at_ray = false;        // at the press: the look target is a loose prop out of reach
    bool target_ok = true;   // the near/far prop still exists
    bool grabbing = false;   // mainPlayer_C.grabbing_component valid
    float turn_dps = 0;      // hand rotation speed
    float close_cms = 0;     // hand speed towards the head (+ = towards)
    bool at_shoulder = false; // the use hand is in a shoulder zone (shoulder.hpp)
    // user 2026-11-30: "I want that kind of lifting objects completely eliminated, it's only close up picking up of
    // objects or the alyx pull". The game is carrying something this machine did not pick up (flat-game E from afar,
    // the grip layer's plain E, a heavy drag):
    bool foreign_near = false;   // ... and it is within adopt_cm of the use hand's palm
    bool heavy = false;          // mainPlayer_C.grabsHeavy: the game's heavy drag (constraints, not the floating hold)
    // user 2026-12-02: "catch items that I throw myself, so I could potentially juggle". A grip only looked at the
    // palm on the press frame, so a flying object had to be within reach_cm on exactly that frame.
    bool incoming = false;       // at the press: a loose prop moving faster than catch_speed_cms is within catch_look_cm
    float use_d = -1;            // at the press: palm to the game's look hit (mainPlayer_C.HitResult.ImpactPoint), -1 = no hit
    std::string handle_only;     // at the press: the game's E target is this closed sliding door; only its red handle opens it
    std::string no_read;         // at the press: the game's E target is this single-page note, whose E would open the reading menu
};

enum class Pose { None, Open, Grab };

struct Out {
    bool mask = false;        // keep the use grip from the key mapper this tick
    bool e_down = false, e_up = false;
    bool aim = false;         // aim the game's look ray at the target this tick
    bool hold = false;        // write grabLen/rotation this tick (in the hand)
    bool hold_begin = false;  // first hold tick: capture the prop's rotation relative to the hand
    bool drop_now = false;    // call mainPlayer_C.dropGrabObject: a carry the hand doesn't hold (no floating carry)
    float pull = -1;          // 0..1 during the pull flight (eased), else -1
    Pose pose = Pose::None;
    float haptic = 0;         // amplitude, 0 = none
    bool stash = false;       // grip released over a shoulder: GrabGlue puts the held prop in the backpack now and
                              // reports back with stash_done()
    std::string event;        // log line, empty = none
};

class Machine {
public:
    Settings s;
    St state() const { return st_; }
    // GrabGlue moved the machine to the other hand on that hand's grip press: its grip was up until now.
    void new_hand() { grip_was_ = false; }
    bool far_target() const { return far_; }   // the current target came from the look ray (pull) rather than the palm
    bool e_is_down() const { return e_down_; }

    Out step(const In& in) {
        Out o;
        const bool press = in.grip && !grip_was_;
        grip_was_ = in.grip;

        // an E tap in progress always completes, whatever else happens
        auto tap_tick = [&]() {
            if (!e_down_ && !e_sent_) { o.e_down = true; e_down_ = true; e_sent_ = true; tap_t_ = in.t; return; }
            if (e_down_ && in.t - tap_t_ >= s.tap_ms) { o.e_up = true; e_down_ = false; }
        };
        auto go = [&](St n, const std::string& why) {
            o.event = std::string("grab: ") + name(st_) + " -> " + name(n) + (why.empty() ? "" : " (" + why + ")");
            after_drop_ = st_ == St::Drop;
            st_ = n; t0_ = in.t; e_sent_ = false;
        };

        if (in.abort && st_ != St::Idle && st_ != St::Pass && st_ != St::Masked) {
            if (e_down_) { o.e_up = true; e_down_ = false; }
            go(in.grip ? St::Masked : St::Idle, "stopped");
            o.mask = in.grip;
            return o;
        }

        // a carry the hand did not start: into the hand when the gripping hand is at it, else the game drops it
        // (grace after our own drop tap so the game's drop can land first)
        const bool ours = st_ == St::Tap || st_ == St::Wait || st_ == St::Hold || st_ == St::Pull || st_ == St::Catch || st_ == St::Drop;
        if (in.grabbing && !ours && !s.far_carry && !(st_ == St::Idle && after_drop_ && in.t - t0_ < 250) && st_ != St::Pass) {
            if (in.heavy) {
                if (!in.foreign_near) { o.drop_now = true; o.event = "grab: the game drags a heavy object you are not touching: dropped"; }
            } else if (in.grip && in.foreign_near && s.on && st_ != St::Idle) {
                far_ = false; go(St::Hold, "the game picked it up at your hand: held in the hand"); o.hold_begin = true; o.hold = true;
                o.mask = true; o.pose = Pose::Grab;
                return o;
            } else if (in.t - drop_t_ > 300) {
                drop_t_ = in.t; o.drop_now = true;
                o.event = std::string("grab: the game carries something your hand is not holding (") + (in.foreign_near ? "grip not held" : "out of reach") + "): dropped, no floating carry";
            }
        }

        switch (st_) {
        case St::Idle:
            if (!press) break;
            if (!s.on || in.blocked || in.abort || in.layer || in.other_mask || in.grabbing) { go(St::Pass, in.layer ? "grip layer: plain E" : (in.grabbing ? "already carrying: the game's E" : "")); break; }
            if (in.at_palm) { far_ = false; go(St::Tap, "prop at the palm"); break; }
            if (in.at_ray && s.pull) { far_ = true; go(St::Armed, "prop at the hand ray"); if (s.haptic) o.haptic = s.haptic_amp * 0.5f; break; }
            if (in.at_ray && !s.far_carry) { go(St::Masked, "prop out of reach, pull off"); break; }
            if (in.incoming && s.catch_on) { go(St::Seek, "something flies towards the hand: catching"); break; }
            if (!in.handle_only.empty()) { go(St::Masked, "the game's E target is the closed sliding door " + in.handle_only + ": only its red handle opens it"); break; }
            if (s.note_pickup && !in.no_read.empty()) { go(St::Masked, "the game's E target is the single-page note " + in.no_read + ": no reading menu (grip it at the hand or aim the palm to pull it)"); break; }
            if (!s.far_use && in.use_d > s.use_reach_cm) {
                char b[160];
                snprintf(b, sizeof b, "the game's E target is %.0f cm from the palm, touch reach %.0f cm: not used from afar", in.use_d, s.use_reach_cm);
                go(St::Masked, b); break;
            }
            go(St::Pass, "");
            break;
        case St::Pass:
            if (!in.grip) go(St::Idle, "");
            break;
        case St::Seek:   // grip held, waiting for the flying object to reach the palm (GrabGlue probes every tick)
            if (!in.grip) { go(St::Idle, "released before it arrived"); break; }
            if (in.at_palm) { far_ = false; go(St::Tap, "caught in flight"); break; }
            if (in.t - t0_ > s.catch_seek_ms) go(St::Masked, "nothing arrived");
            break;
        case St::Tap:
            tap_tick();
            o.aim = true;
            if (!e_down_ && in.t - tap_t_ >= s.tap_ms + s.aim_after_ms) go(St::Wait, "");
            break;
        case St::Wait:
            if (in.grabbing) {
                if (far_) { go(St::Pull, "the game grabbed it"); o.pull = 0; if (s.haptic) o.haptic = s.haptic_amp; break; }
                go(St::Hold, "the game grabbed it"); o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp;
                break;
            }
            if (in.t - t0_ > s.wait_ms) go(in.grip ? St::Masked : St::Idle, "the game did not carry it");
            break;
        case St::Hold:
            if (!in.grabbing) { go(in.grip ? St::Masked : St::Idle, "the game let go"); break; }
            if (!in.grip && s.stash && in.at_shoulder) { go(St::Stash, "grip released over a shoulder"); o.stash = true; break; }
            if (!in.grip) { go(St::Drop, "grip released"); tap_tick(); break; }
            o.hold = true;
            break;
        case St::Stash:
            // GrabGlue answers with stash_done() in the same tick; this only runs if it never did
            if (!in.grabbing) { go(in.grip ? St::Masked : St::Idle, "the game let go"); break; }
            if (in.t - t0_ > s.wait_ms) { go(St::Drop, "no answer from the backpack"); tap_tick(); }
            break;
        case St::Armed:
            o.aim = true;
            if (!in.grip) { go(St::Idle, "released before a pull"); break; }
            if (!in.target_ok) { go(St::Masked, "target gone"); break; }
            if (in.t - t0_ >= s.arm_ms && (in.turn_dps >= s.flick_dps || in.close_cms >= s.flick_cms)) {
                char b[96]; snprintf(b, sizeof b, "pull: turn %.0f deg/s, towards you %.0f cm/s", in.turn_dps, in.close_cms);
                go(St::Tap, b);
                tap_tick();
            }
            break;
        case St::Pull: {
            // Run 2026-11-30_19-35-25: 4 of 5 pulls ended "released in flight" 30-240 ms after the flick (the hand opens
            // as it flicks, as in Alyx), which dropped the prop where it was. The flight now always completes; the grip
            // only matters when it arrives (held = caught, else catch_ms to close it).
            if (!in.grabbing) { go(in.grip ? St::Masked : St::Idle, "the game let go"); break; }
            const float a = std::clamp((float)((in.t - t0_) / (s.pull_s * 1000.0)), 0.f, 1.f);
            if (a >= 1) {
                if (in.grip) { go(St::Hold, "caught"); o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp; break; }
                go(St::Catch, "arrived, grip to catch"); o.pull = 1; break;
            }
            o.pull = 1 - (1 - a) * (1 - a);   // ease out
            break;
        }
        case St::Catch:
            if (!in.grabbing) { go(in.grip ? St::Masked : St::Idle, "the game let go"); break; }
            if (in.grip) { go(St::Hold, "caught"); o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp; break; }
            if (in.t - t0_ > s.catch_ms) { go(St::Drop, "not caught: dropped at your hand"); tap_tick(); break; }
            o.pull = 1;
            break;
        case St::Drop:
            tap_tick();
            if (!e_down_ && e_sent_) go(in.grip ? St::Masked : St::Idle, "");
            break;
        case St::Masked:
            if (!in.grip) go(St::Idle, "");
            break;
        }
        // The key mapper must never see this grip go down while it is ours (an unmasked held grip reads as a new
        // press there), so it stays hidden for the whole hold except when the game's plain E was chosen.
        o.mask = in.grip && st_ != St::Pass && st_ != St::Idle;
        if (st_ == St::Hold) o.pose = Pose::Grab;
        else if (st_ == St::Pull || st_ == St::Catch) o.pose = Pose::Open;
        return o;
    }

    // The backpack's answer to Out::stash: stored (the game destroys the prop) -> idle; refused -> the game's drop.
    std::string stash_done(bool ok, double t) {
        if (st_ != St::Stash) return "";
        const std::string e = std::string("grab: stash -> ") + (ok ? "idle (in the backpack)" : "drop (the backpack refused it)");
        st_ = ok ? St::Idle : St::Drop; t0_ = t; e_sent_ = false;
        return e;
    }

    // Finger curl for a held prop of this size (middle half extent, cm): small = closed fist, large = open.
    float curl_for(float size_cm) const {
        if (s.size_large <= s.size_small) return s.curl_small;
        const float a = std::clamp((size_cm - s.size_small) / (s.size_large - s.size_small), 0.f, 1.f);
        return s.curl_small + (s.curl_large - s.curl_small) * a;
    }
    // grabLen while held: along the hand ray to the prop's centre.
    float hold_len(float size_cm) const { return std::max(1.f, s.hold_cm + s.size_k * size_cm); }

private:
    St st_ = St::Idle;
    double t0_ = 0, tap_t_ = 0, drop_t_ = -1e9;
    bool grip_was_ = false, e_down_ = false, e_sent_ = false, far_ = false, after_drop_ = false;
};

// ---- two hands on one object ----
// Frame spanned by the two palms: X from the first palm to the second, Y the hands' mean finger direction made
// square to X (both hands' fingers point roughly the same way on a carried box, while their palms face each
// other, so the palm normals would cancel), Z = X x Y. Falls back to world up when the fingers run along X.
inline M two_frame(V a, V b, V fa, V fb) {
    const V X = norm(sub(b, a));
    V f = add(fa, fb);
    V Y = sub(f, mul(X, dot(f, X)));
    if (len(Y) < 0.2f) { const V up{0, 0, 1}; Y = cross(up, X); if (len(Y) < 1e-3f) Y = {0, 1, 0}; }
    Y = norm(Y);
    return {X, Y, cross(X, Y)};
}
// Captured when the second hand joins: the object's rotation and centre of mass in the two-hand frame.
struct TwoHold { M rel; V off; };
inline TwoHold two_capture(const M& frame, V mid, const M& obj, V com_world) {
    return {mtm(frame, obj), mtv(frame, sub(com_world, mid))};
}
// Each tick: the object's rotation and where its centre of mass goes.
inline void two_apply(const TwoHold& h, const M& frame, V mid, M& obj, V& com_world) {
    obj = mm(frame, h.rel);
    com_world = add(mid, mv(frame, h.off));
}

// ---- second object: the free hand while the other hand carries through the game ----
// Same rules as the main machine (palm pick-up, palm-aim pull with a flick, flight, catch window), but no E taps:
// GrabGlue grabs with the mod's own physics handle when Out2::grab is set and reports a failure with fail().
enum class S2 { Idle, Pass, Armed, Pull, Catch, Hold, Seek };
inline const char* name(S2 s) {
    switch (s) {
        case S2::Idle: return "idle"; case S2::Pass: return "pass"; case S2::Armed: return "armed";
        case S2::Pull: return "pull"; case S2::Catch: return "catch"; case S2::Hold: return "hold"; case S2::Seek: return "seek";
    }
    return "?";
}
struct In2 {
    double t = 0;
    bool grip = false;       // the free hand's grip
    bool allowed = false;    // a second object may be taken now (the other hand carries, setting on, not blocked)
    bool at_palm = false;    // at the press: a loose prop (not the carried one) within reach of this palm
    bool at_cand = false;    // at the press: this palm aims at a far loose prop
    bool incoming = false;   // at the press: something flies towards this hand (catch, as St::Seek)
    bool target_ok = true;   // the armed target still exists
    bool held_ok = true;     // the mod's handle still holds the object (it exists)
    float turn_dps = 0, close_cms = 0;
};
struct Out2 {
    bool grab = false;       // grab the target with the mod's handle now (near: hold at once; far: start the flight)
    bool hold_begin = false; // capture the object's pose relative to the hand now
    bool hold = false;       // drive the handle to the hand this tick
    bool release = false;    // let go (the object keeps its velocity: throws work)
    bool mask = false;       // keep this grip from the key mapper
    float pull = -1;         // flight 0..1 (eased), else -1
    Pose pose = Pose::None;
    float haptic = 0;
    std::string event;
};
class Second {
public:
    S2 state() const { return st_; }
    bool far_target() const { return far_; }
    void fail(double t, const std::string& why, std::string& ev) {
        ev = std::string("grab2: ") + name(st_) + " -> pass (" + why + ")";
        st_ = S2::Pass; t0_ = t;
    }
    void reset() { st_ = S2::Idle; grip_was_ = false; }
    Out2 step(const In2& in, const Settings& s) {
        Out2 o;
        const bool press = in.grip && !grip_was_;
        grip_was_ = in.grip;
        auto go = [&](S2 n, const std::string& why) {
            o.event = std::string("grab2: ") + name(st_) + " -> " + name(n) + (why.empty() ? "" : " (" + why + ")");
            st_ = n; t0_ = in.t;
        };
        switch (st_) {
        case S2::Idle:
            if (!press) break;
            if (!in.allowed) { go(S2::Pass, ""); break; }
            if (in.at_palm) { far_ = false; go(S2::Hold, "second object at the palm"); o.grab = true; o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp; break; }
            if (in.at_cand && s.pull) { far_ = true; go(S2::Armed, "second object aimed at"); if (s.haptic) o.haptic = s.haptic_amp * 0.5f; break; }
            if (in.incoming && s.catch_on) { go(S2::Seek, "something flies towards the hand: catching"); break; }
            go(S2::Pass, "");
            break;
        case S2::Seek:
            if (!in.grip) { go(S2::Idle, "released before it arrived"); break; }
            if (in.at_palm) { far_ = false; go(S2::Hold, "caught in flight"); o.grab = true; o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp; break; }
            if (in.t - t0_ > s.catch_seek_ms) go(S2::Pass, "nothing arrived");
            break;
        case S2::Pass:
            if (!in.grip) go(S2::Idle, "");
            break;
        case S2::Armed:
            if (!in.grip) { go(S2::Idle, "released before a pull"); break; }
            if (!in.target_ok) { go(S2::Pass, "target gone"); break; }
            if (in.t - t0_ >= s.arm_ms && (in.turn_dps >= s.flick_dps || in.close_cms >= s.flick_cms)) {
                char b[96]; snprintf(b, sizeof b, "pull: turn %.0f deg/s, towards you %.0f cm/s", in.turn_dps, in.close_cms);
                go(S2::Pull, b); o.grab = true; o.pull = 0; if (s.haptic) o.haptic = s.haptic_amp;
            }
            break;
        case S2::Pull: {
            if (!in.held_ok) { go(in.grip ? S2::Pass : S2::Idle, "object gone"); o.release = true; break; }
            const float a = std::clamp((float)((in.t - t0_) / (s.pull_s * 1000.0)), 0.f, 1.f);
            if (a >= 1) {
                if (in.grip) { go(S2::Hold, "caught"); o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp; break; }
                go(S2::Catch, "arrived, grip to catch"); o.pull = 1; break;
            }
            o.pull = 1 - (1 - a) * (1 - a);
            break;
        }
        case S2::Catch:
            if (!in.held_ok) { go(in.grip ? S2::Pass : S2::Idle, "object gone"); o.release = true; break; }
            if (in.grip) { go(S2::Hold, "caught"); o.hold_begin = true; o.hold = true; if (s.haptic) o.haptic = s.haptic_amp; break; }
            if (in.t - t0_ > s.catch_ms) { go(S2::Idle, "not caught: dropped at your hand"); o.release = true; break; }
            o.pull = 1;
            break;
        case S2::Hold:
            if (!in.held_ok) { go(in.grip ? S2::Pass : S2::Idle, "object gone"); o.release = true; break; }
            if (!in.grip) { go(S2::Idle, "grip released"); o.release = true; break; }
            o.hold = true;
            break;
        }
        o.mask = in.grip && st_ != S2::Idle && st_ != S2::Pass;
        if (st_ == S2::Hold) o.pose = Pose::Grab;
        else if (st_ == S2::Pull || st_ == S2::Catch) o.pose = Pose::Open;
        return o;
    }
private:
    S2 st_ = S2::Idle;
    double t0_ = 0;
    bool grip_was_ = false, far_ = false;
};

}  // namespace grab
