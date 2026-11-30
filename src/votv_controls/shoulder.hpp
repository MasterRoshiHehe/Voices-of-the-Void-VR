// Shoulder backpack (pure logic, no UEVR; unit-tested in grab_test.cpp).
//
// User 2026-11-30: "if I put an object over either my shoulder, I will put them in my backpack". While a prop is held
// in the hand (grab.hpp St::Hold), the hand's palm is checked against two zones over the shoulders; letting go of
// the grip inside one stores the prop in the game's inventory instead of dropping it (grab_game.hpp stash()).
//
// Zones sit in the body frame of body.hpp (decision 10: hip/body yaw follows the head with a dead zone, the same
// rule as the flashlight holster), with the frame's origin at the head instead of the hip, because shoulders are a
// fixed drop below the eyes whatever the player's height: off = {x forward, y right, z up} cm from the head, mirrored
// in y for the left shoulder.
#pragma once

#include <vector>

#include "body.hpp"

namespace shoulder {

using grab::V;

struct Settings {
    bool on = true;        // stash_on
    float r_cm = 18;       // stash_r_cm: zone radius
    float x_cm = -10;      // stash_x: forward (+) / behind (-) the head
    float y_cm = 18;       // stash_y: out to the side (mirrored for the left shoulder)
    float z_cm = -15;      // stash_z: below (-) the eyes
};

class Zones {
public:
    Settings s;
    body::Body body;       // body yaw only (hands_weight 0 = head-only follow)
    body::ZoneSettings zs;

    // dt seconds; head world cm; head pitch/yaw and pawn yaw world degrees; hand = the use hand's palm (world cm).
    // Returns 0 = left shoulder, 1 = right shoulder, -1 = neither. Hysteresis keeps the zone until r x exit_scale.
    int update(float dt, V head, float head_pitch, float head_yaw, float pawn_yaw, V hand) {
        const body::Frame bf = body.update(dt, head, head_pitch, head_yaw, pawn_yaw, false, {}, {});
        frame_.yaw = bf.yaw;
        frame_.hip = head;   // origin at the head (see above)
        zones_[0] = {"left shoulder", {s.x_cm, -s.y_cm, s.z_cm}, s.r_cm};
        zones_[1] = {"right shoulder", {s.x_cm, s.y_cm, s.z_cm}, s.r_cm};
        cur_ = s.on ? body::pick_zone(frame_, zones_, hand, cur_, zs) : -1;
        return cur_;
    }
    void reset() { cur_ = -1; body.reset(); }
    int current() const { return cur_; }
    const char* name(int i) const { return i == 0 ? "left shoulder" : i == 1 ? "right shoulder" : "none"; }
    // distance from the hand to a zone's centre (for the log)
    float dist(int i, V hand) const {
        if (i < 0 || i > 1) return -1;
        return grab::len(grab::sub(frame_.world(zones_[i].off), hand));
    }

private:
    body::Frame frame_;
    std::vector<body::Zone> zones_{{"left shoulder", {}, 18}, {"right shoulder", {}, 18}};
    int cur_ = -1;
};

}  // namespace shoulder
