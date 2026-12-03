// Inventory bag on the body (pure logic, no UEVR; unit-tested in bag_test.cpp).
//
// User 2026-12-02: the player's inventory opens from a black trash bag pulled off the shoulder (a backpack once one is
// bought and worn). The bag is not a game object: it only exists in the hand, it can't be dropped, thrown or broken,
// and it only leaves the hand when it is put back at its body slot. While it is out, the game's inventory screen sits
// over the bag's opening and the other hand's laser works it. Body slots (left/right shoulder, left/right hip) are
// assigned in the VR menu; the bag defaults to the left shoulder. The shoulder stash (shoulder.hpp: let go of a held
// object over either shoulder = into the inventory) stays as it is: an empty hand at the bag's slot takes the bag, a
// hand holding an object there stashes it.
//
// Body frame: as shoulder.hpp (body::Body yaw, origin at the head), so slot offsets are cm from the eyes: x forward,
// y out to the side (mirrored for the left slots), z up. Shoulder slots share the stash_* spot; hips have hip_*.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "body.hpp"

namespace bag {

using grab::V;

enum Item { kNothing = 0, kBag = 1 };   // later: hotbar slots
enum Slot { kLShoulder = 0, kRShoulder = 1, kLHip = 2, kRHip = 3, kSlots = 4 };
inline const char* slot_name(int s) {
    switch (s) { case kLShoulder: return "left shoulder"; case kRShoulder: return "right shoulder"; case kLHip: return "left hip"; case kRHip: return "right hip"; }
    return "none";
}

struct Settings {
    bool on = true;                                   // bag_on
    int item[kSlots] = {kBag, kNothing, kNothing, kNothing};   // slot_lshoulder, slot_rshoulder, slot_lhip, slot_rhip
    float sh_x = -10, sh_y = 18, sh_z = -15, sh_r = 18;        // shoulder spot = the stash zones (stash_x/y/z/r_cm)
    float hip_x = 5, hip_y = 22, hip_z = -65, hip_r = 15;      // hip_x/y/z/r_cm
};

struct In {
    float dt = 0;                 // seconds
    V head;                       // world cm (eye midpoint)
    float head_pitch = 0, head_yaw = 0, pawn_yaw = 0;
    bool have_hand[2] = {};
    V palm[2];                    // world cm
    bool grip[2] = {};            // physical grips
    bool free[2] = {};            // hand holds nothing (no carried object, no flashlight)
    bool blocked = false;         // menu, typing, computer view: no take / stow
};

struct Out {
    int take = -1;                // hand that just took the bag out
    int stow = -1;                // hand that just put it back
    int buzz = -1;                // hand that just reached a bag slot (empty hand, or the bag hand)
    bool mask[2] = {};            // keep this grip from everything else (bag hand, or the press that took / stowed)
    std::string log;
};

class Machine {
public:
    Settings s;
    body::Body body;
    body::ZoneSettings zs;

    int out_side() const { return out_; }
    int slot() const { return slot_; }

    // Slot the point is in (only slots holding the bag), -1 none. cur: last result, for hysteresis.
    int bag_slot_at(V p, int cur) const {
        std::vector<body::Zone> z;
        std::vector<int> idx;
        for (int i = 0; i < kSlots; ++i) {
            if (s.item[i] != kBag) continue;
            const bool sh = i == kLShoulder || i == kRShoulder, left = i == kLShoulder || i == kLHip;
            const float y = sh ? s.sh_y : s.hip_y;
            z.push_back({slot_name(i), {sh ? s.sh_x : s.hip_x, left ? -y : y, sh ? s.sh_z : s.hip_z}, sh ? s.sh_r : s.hip_r});
            idx.push_back(i);
        }
        int ci = -1;
        for (int k = 0; k < (int)idx.size(); ++k) if (idx[k] == cur) ci = k;
        const int k = body::pick_zone(frame_, z, p, ci, zs);
        return k < 0 ? -1 : idx[k];
    }

    Out update(const In& in) {
        Out o;
        frame_ = body.update(in.dt, in.head, in.head_pitch, in.head_yaw, in.pawn_yaw, false, {}, {});
        frame_.hip = in.head;   // origin at the head (shoulder.hpp)
        for (int side = 0; side < 2; ++side) {
            const bool pressed = in.grip[side] && !grip_was_[side];
            grip_was_[side] = in.grip[side];
            if (!in.grip[side]) press_mask_[side] = false;
            const int z = (s.on && in.have_hand[side]) ? bag_slot_at(in.palm[side], zone_[side]) : -1;
            // buzz: an empty hand (bag stowed) or the bag hand reaches a bag slot
            const bool eligible = out_ < 0 ? in.free[side] : out_ == side;
            if (z >= 0 && zone_[side] < 0 && eligible && !in.blocked) o.buzz = side;
            zone_[side] = z;
            if (!pressed || in.blocked) continue;
            if (out_ < 0 && z >= 0 && in.free[side] && s.on) {
                out_ = side; slot_ = z; press_mask_[side] = true; o.take = side;
                o.log = std::string("bag: ") + (side ? "right" : "left") + " hand took the bag from the " + slot_name(z);
            } else if (out_ == side && z >= 0) {
                out_ = -1; press_mask_[side] = true; o.stow = side;
                o.log = std::string("bag: ") + (side ? "right" : "left") + " hand put the bag back at the " + slot_name(z);
            }
        }
        // turned off, or the slot no longer holds the bag: it goes back by itself
        if (out_ >= 0 && (!s.on || s.item[slot_] != kBag) && bag_count() == 0) {
            o.stow = out_; o.log = "bag: no slot holds the bag any more (menu), put back"; out_ = -1;
        }
        for (int side = 0; side < 2; ++side) o.mask[side] = press_mask_[side] || out_ == side;
        return o;
    }
    void reset() { out_ = -1; zone_[0] = zone_[1] = -1; body.reset(); }
    int bag_count() const { int n = 0; for (int i = 0; i < kSlots; ++i) n += s.item[i] == kBag; return s.on ? n : 0; }

private:
    body::Frame frame_;
    int out_ = -1, slot_ = kLShoulder;
    int zone_[2] = {-1, -1};
    bool grip_was_[2] = {}, press_mask_[2] = {};
};

// ---- inventory screen over the bag (UEVR's UI quad) ----
// UEVR draws its UI quad (UI_FollowView=false) at standing origin + rot * (UI_X_Offset, UI_Y_Offset, -UI_Distance),
// facing back along rot's -Z (the model votv_pointer's place_screen_fixed uses, so the laser and the screen agree).
// VR space: metres, +Y up, -Z forward (OpenXR). Given the point the screen should be centred on, these are the values.
struct Q { float x = 0, y = 0, z = 0, w = 1; };
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 qrot(Q q, V3 v) {
    const V3 u{q.x, q.y, q.z};
    auto cr = [](V3 a, V3 b) { return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
    V3 t = cr(u, v); t = {t.x * 2, t.y * 2, t.z * 2};
    const V3 c = cr(u, t);
    return {v.x + t.x * q.w + c.x, v.y + t.y * q.w + c.y, v.z + t.z * q.w + c.z};
}
struct UiQuad { float x = 0, y = 0, distance = 1; };
// anchor: VR-space point (m). right/up/away: cm in the play-space frame (away = further from you along UEVR's forward).
inline UiQuad quad_at(V3 anchor, V3 origin, Q rot, float right_cm, float up_cm, float away_cm, float min_dist = 0.25f) {
    const Q inv{-rot.x, -rot.y, -rot.z, rot.w};
    const V3 l = qrot(inv, {anchor.x - origin.x, anchor.y - origin.y, anchor.z - origin.z});
    UiQuad q;
    q.x = l.x + right_cm / 100.f;
    q.y = l.y + up_cm / 100.f;
    q.distance = std::fmax(min_dist, -l.z + away_cm / 100.f);
    return q;
}
// A point on the controller (UE-style cm offsets: forward, right, up from the grip pose) in VR space (m).
inline V3 on_controller(V3 pos, Q rot, float fwd_cm, float right_cm, float up_cm) {
    const V3 d = qrot(rot, {right_cm / 100.f, up_cm / 100.f, -fwd_cm / 100.f});
    return {pos.x + d.x, pos.y + d.y, pos.z + d.z};
}

}  // namespace bag
