// Body reference and holster zones (pure logic, no UEVR; unit-tested in groundwork_test.cpp). NOT USED YET:
// nothing includes this from votv_controls.cpp, so the current build is unchanged.
//
// Decision 10 in docs/VR-CONTROLS-PLAN.md (branch claude/project-thread-0l7nwl, not merged): there is no hip
// tracker, so the hip is guessed from the head. Recommended there: B (body yaw also follows where the hands are)
// + C (height calibration). Option A is exactly what the flashlight holster does today in votv_hands.lua
// place_holster(): body yaw kept relative to the pawn yaw, follows the head only outside flash_holster_follow
// degrees and settles towards it at flash_holster_settle per second while the head is level. Body::update with
// hands_weight = 0 and no calibration reproduces that, so the flashlight could move onto it without a change.
//
// Units and axes as UE: cm, X forward, Y right, Z up, yaw in degrees.
#pragma once

#include <cmath>
#include <vector>

#include "grab.hpp"

namespace body {

using grab::V;

inline float norm180(float a) {
    a = std::fmod(a + 180.f, 360.f);
    if (a < 0) a += 360.f;
    return a - 180.f;
}
inline float yaw_of(V d) { return std::atan2(d.y, d.x) / grab::kDeg; }
// local (x forward, y right, z up in a frame turned by yaw) -> world offset
inline V turn(float yaw, V l) {
    const float c = std::cos(yaw * grab::kDeg), s = std::sin(yaw * grab::kDeg);
    return {c * l.x - s * l.y, s * l.x + c * l.y, l.z};
}

struct Settings {
    float follow_deg = 45;    // body_follow (same meaning as flash_holster_follow)
    float settle_per_s = 0.5f;  // body_settle (flash_holster_settle)
    float level_pitch = 30;   // settling only while |head pitch| is below this
    float hands_weight = 0;   // body_hands: 0 = head only (option A); 0..1 blends the hands' direction in (option B)
    float hands_min_cm = 15;  // hands' midpoint nearer than this (horizontally) to the head is ignored
    float hands_max_deg = 70; // hands more than this off the head's direction are ignored (reaching back to a holster)
    float hip_down_cm = 55;   // body_hip_down: hip below the head before a calibration (flash_holster_z is -55)
    float hip_ratio = 0.66f;  // body_hip_ratio: calibrated hip height = standing head height above the floor x this
};

struct Frame {
    V hip;            // world, cm
    float yaw = 0;    // body facing, world degrees
    V world(V local) const { return grab::add(hip, turn(yaw, local)); }
    V local(V world) const { return turn(-yaw, grab::sub(world, hip)); }
};

class Body {
public:
    Settings s;
    bool calibrated = false;
    float stand_head_z = 0;   // standing head height above the floor (cm) from calibrate()

    // Stand straight and press: floor_z is the floor under the player (pawn feet), head_z the head now.
    void calibrate(float head_z, float floor_z) {
        if (head_z - floor_z < 50) return;  // implausible (seated on the floor, tracking lost): keep the old value
        stand_head_z = head_z - floor_z;
        calibrated = true;
    }
    float hip_drop() const { return calibrated ? stand_head_z * (1 - s.hip_ratio) : s.hip_down_cm; }
    void reset() { have_rel = false; }

    // dt in seconds. head_pitch/head_yaw world degrees; pawn_yaw world degrees (stick turning moves the body with it).
    // hands: pass both or neither (have_hands false).
    Frame update(float dt, V head, float head_pitch, float head_yaw, float pawn_yaw, bool have_hands, V lh, V rh) {
        float rel = norm180(head_yaw - pawn_yaw);
        if (have_hands && s.hands_weight > 0) {
            V mid = grab::mul(grab::add(lh, rh), 0.5f);
            V d = grab::sub(mid, head);
            d.z = 0;
            if (grab::len(d) >= s.hands_min_cm) {
                const float off = norm180(yaw_of(d) - head_yaw);
                if (std::fabs(off) <= s.hands_max_deg) rel = norm180(rel + off * s.hands_weight);
            }
        }
        if (!have_rel) { body_rel = rel; have_rel = true; }
        const float d = norm180(rel - body_rel);
        if (d > s.follow_deg) body_rel += d - s.follow_deg;
        else if (d < -s.follow_deg) body_rel += d + s.follow_deg;
        if (std::fabs(head_pitch) < s.level_pitch) body_rel += norm180(rel - body_rel) * std::fmin(1.f, dt * s.settle_per_s);
        body_rel = norm180(body_rel);
        Frame f;
        f.yaw = norm180(pawn_yaw + body_rel);
        f.hip = {head.x, head.y, head.z - hip_drop()};
        return f;
    }

private:
    bool have_rel = false;
    float body_rel = 0;   // body yaw relative to the pawn
};

// A holster spot on the body: off = cm in the body frame from the hip, r = grab radius.
struct Zone {
    const char* name;
    V off;
    float r = 20;
};

struct ZoneSettings {
    float exit_scale = 1.2f;  // holster_exit: the zone the hand is in stays picked until r * this (no flicker at the edge)
};

// Index of the zone the hand is in (nearest centre wins), or -1. current: last result, for hysteresis.
inline int pick_zone(const Frame& f, const std::vector<Zone>& zones, V hand, int current, ZoneSettings zs = {}) {
    int best = -1;
    float best_d = 1e30f;
    for (int i = 0; i < (int)zones.size(); ++i) {
        const float d = grab::len(grab::sub(f.world(zones[i].off), hand));
        const float lim = zones[i].r * (i == current ? zs.exit_scale : 1.f);
        if (d <= lim && d < best_d) { best = i; best_d = d; }
    }
    return best;
}

}  // namespace body
