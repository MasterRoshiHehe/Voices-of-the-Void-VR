// Tool gestures from hand pose samples (pure logic, no UEVR; unit-tested in groundwork_test.cpp). NOT USED YET.
//
// Decision 12 in docs/VR-CONTROLS-PLAN.md recommends C: the trigger (= LMB, the game's tool use) always works and
// gestures are optional extras per tool. Each detector only says "the motion happened"; the glue would then send
// the same LMB the trigger sends (or, for NearHead, the hold-E menu entry such as Eat), so the game still does the
// action. Feed every detector the hand position in world cm at the controller rate, time in ms.
//   Swing    : hand speed rises past swing_cm_s (melee: crowbar, knife, shovel attack). One event per swing.
//   Dig      : hand goes down at least dig_drop_cm fast, then comes up at least dig_lift_cm (shovel).
//   Scrub    : at least scrub_strokes back-and-forth reversals within scrub_window_ms (mop, sponge, broom).
//   NearHead : hand held within r of a point in front of the head for hold_ms (binoculars/camera to the eye,
//              food/pills to the mouth).
#pragma once

#include <cmath>
#include <deque>

#include "grab.hpp"

namespace gesture {

using grab::V;

struct Sample { double t_ms; V p; };

// Velocity over the last window_ms of samples (cm/s); short windows smooth the 72-120 Hz jitter.
class Vel {
public:
    double window_ms = 40;
    V push(double t, V p) {
        q.push_back({t, p});
        while (q.size() > 2 && t - q[1].t_ms >= window_ms) q.pop_front();
        if (q.size() < 2 || t <= q.front().t_ms) return {};
        return grab::mul(grab::sub(p, q.front().p), (float)(1000.0 / (t - q.front().t_ms)));
    }
    void reset() { q.clear(); }
private:
    std::deque<Sample> q;
};

struct SwingSettings {
    float swing_cm_s = 250;   // gesture_swing_speed
    float rearm_cm_s = 120;   // speed must drop below this before the next swing counts
    double gap_ms = 300;      // gesture_swing_gap: at most one swing per this
};

class Swing {
public:
    SwingSettings s;
    V dir;   // unit direction of the last swing
    bool update(double t, V p) {
        const V v = vel.push(t, p);
        const float sp = grab::len(v);
        if (!armed && sp < s.rearm_cm_s) armed = true;
        if (armed && sp >= s.swing_cm_s && t - last >= s.gap_ms) {
            armed = false;
            last = t;
            dir = grab::mul(v, 1.f / sp);
            return true;
        }
        return false;
    }
private:
    Vel vel;
    bool armed = true;
    double last = -1e18;
};

struct DigSettings {
    float down_cm_s = 60;     // gesture_dig_speed: vertical speed that counts as moving
    float drop_cm = 20;       // gesture_dig_drop
    float lift_cm = 10;       // gesture_dig_lift
    double max_ms = 1500;     // gesture_dig_time: the whole push-and-lift within this
};

class Dig {
public:
    DigSettings s;
    bool update(double t, V p) {
        const float vz = vel.push(t, p).z;
        if (phase == 0) {
            if (vz <= -s.down_cm_s) { phase = 1; top = p.z; low = p.z; t0 = t; }
            return false;
        }
        if (t - t0 > s.max_ms) { phase = 0; return false; }
        if (p.z < low) low = p.z;
        if (p.z - low >= s.lift_cm) {   // came back up: a dig if it went deep enough first, else start over
            phase = 0;
            return top - low >= s.drop_cm;
        }
        return false;
    }
    int phase = 0;   // 0 idle, 1 in a push down
private:
    Vel vel;
    float top = 0, low = 0;
    double t0 = 0;
};

struct ScrubSettings {
    float stroke_cm = 4;          // gesture_scrub_stroke: movement this long counts as a stroke
    int strokes = 3;              // gesture_scrub_count: reversals needed
    double window_ms = 1200;      // gesture_scrub_window
};

class Scrub {
public:
    ScrubSettings s;
    // True while scrubbing (enough reversals in the window).
    bool update(double t, V p) {
        if (!have) { anchor = p; have = true; }
        const V d = grab::sub(p, anchor);
        const float l = grab::len(d);
        if (l >= s.stroke_cm) {
            const V u = grab::mul(d, 1.f / l);
            if (have_dir && grab::dot(u, dir) < -0.5f) rev.push_back(t);
            dir = u;
            have_dir = true;
            anchor = p;
        }
        while (!rev.empty() && t - rev.front() > s.window_ms) rev.pop_front();
        return (int)rev.size() >= s.strokes;
    }
private:
    bool have = false, have_dir = false;
    V anchor, dir;
    std::deque<double> rev;
};

struct NearSettings {
    V off{8, 0, 0};       // point in front of the head, head frame cm (eyes: {8,0,0}; mouth: {8,0,-10})
    float r = 12;         // gesture_eye_r / gesture_mouth_r
    float exit_scale = 1.3f;
    double hold_ms = 250;
};

class NearHead {
public:
    NearSettings s;
    bool near = false;
    // head + head rotation (from grab::from_rot). Returns +1 once held long enough, -1 when it leaves, else 0.
    int update(double t, V head, const grab::M& head_rot, V hand) {
        const float d = grab::len(grab::sub(grab::add(head, grab::mv(head_rot, s.off)), hand));
        if (near) {
            if (d > s.r * s.exit_scale) { near = false; since = -1; return -1; }
            return 0;
        }
        if (d > s.r) { since = -1; return 0; }
        if (since < 0) since = t;
        if (t - since >= s.hold_ms) { near = true; return 1; }
        return 0;
    }
private:
    double since = -1;
};

}  // namespace gesture
