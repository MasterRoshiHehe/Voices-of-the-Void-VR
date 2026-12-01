// VOTV VR: tearing open packets (MRE, medkit pack) by pulling them apart with both hands. Pure logic (no UEVR):
// settings and the stretch/tear timing. Game side and the why: tear_game.hpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>

namespace tear {

struct Settings {
    bool on = true;
    float reach_cm = 10;     // the free hand's palm within this distance of the held packet: its grip takes hold of it
    float pull_cm = 12;      // hands must move this much further apart than when the second hand took hold
    float hold_ms = 900;     // ... and stay that far apart this long before it gives way (resistance)
    float stretch = 0.25f;   // how much the packet stretches along the pull before it tears (0.25 = up to 25% longer)
    bool haptic = true;      // user asked for physical feedback while it resists (2026-11-30)
    float haptic_amp = 0.4f;
    int sound = 2;           // stretch sound: 0 off, 1 = the user's own tear_stretch.wav, 2..5 = game sounds (tear_game.hpp kSounds)
    float sound_vol = 0.8f;  // its loudness at full stretch (quiet while barely pulled)
    bool log = true;
    // Bite and pull (user 2026-11-30): hold the packet at the mouth, then pull it away with that hand.
    bool mouth = true;
    float mouth_cm = 10;     // packet bounds within this distance of the mouth point (eat_fwd_cm/eat_down_cm) = in the teeth
    float mouth_ms = 500;    // ... for this long before the teeth take hold (passing it by the face does nothing)
    // Classes whose Use opens them by destroying the packet and spawning its contents (dumps: prop_food_mre_C
    // and its Poison/Infested subclasses, prop_medkit_pack_C). A class in the list covers its subclasses.
    std::string items = "prop_food_mre_C,prop_medkit_pack_C";
};

// What the tear machine does this tick.
struct Out {
    bool hold = false;     // the second hand holds the packet (mask its grip from the game, close the hand)
    float stretch = 0;     // 0..1: how far it is stretched (visual scale and vibration strength)
    bool tear = false;     // tear it now (once)
    const char* event = nullptr;
};

// Second hand grips near the held packet -> remember the hand distance. Pulling further than pull_cm stretches it
// fully; held fully stretched for hold_ms it tears. Easing off lets the resistance build back down at the same
// rate, so a short jerk does nothing (the Blade and Sorcery feel: it takes a second to give).
class Tearer {
public:
    // t ms; id: held packet (nullptr = none); grip: second hand's grip; in_reach: its palm within reach_cm; d: palm distance
    Out step(double t, const void* id, bool grip, bool in_reach, float d, const Settings& s) {
        Out o;
        const double dt = last_t_ < 0 ? 0 : std::clamp(t - last_t_, 0.0, 100.0);
        last_t_ = t;
        if (!s.on || id == nullptr || id != id_ || !grip) {
            if (holding_ && id_ != nullptr) o.event = !grip ? "let go before it tore" : "packet left the hand";
            holding_ = false; id_ = id; acc_ = 0; grip_was_ = grip;
            return o;
        }
        if (!holding_) {
            const bool fresh = grip && !grip_was_;   // a new grip press, not a grip already held from elsewhere
            grip_was_ = grip;
            if (!fresh || !in_reach) return o;   // not "near": windows.h #defines it
            holding_ = true; d0_ = d; acc_ = 0; o.event = "second hand took hold";
        }
        grip_was_ = grip;
        o.hold = true;
        const float pull = s.pull_cm > 0.1f ? (d - d0_) / s.pull_cm : 1.f;
        const float k = std::clamp(pull, 0.f, 1.f);
        if (k >= 1.f) acc_ += dt; else acc_ = std::max(0.0, acc_ - dt);
        const float give = s.hold_ms > 1 ? (float)std::min(1.0, acc_ / s.hold_ms) : 1.f;
        o.stretch = std::clamp(0.6f * k + 0.4f * give, 0.f, 1.f);
        if (give >= 1.f) { o.tear = true; holding_ = false; id_ = nullptr; acc_ = 0; o.event = "torn open"; }
        return o;
    }
    float start_cm() const { return d0_; }
    void reset() { holding_ = false; id_ = nullptr; acc_ = 0; last_t_ = -1; }

private:
    const void* id_ = nullptr;
    bool holding_ = false, grip_was_ = false;
    float d0_ = 0;
    double acc_ = 0, last_t_ = -1;
};

// Bite and pull: the packet held at the mouth for mouth_ms counts as gripped by the teeth (a "grip" for a Tearer,
// with the hand-to-mouth distance as the pull). Let go of by the teeth when the hand goes far past the tear point,
// a different packet, or the hand enters a shoulder backpack zone (the backpack wins).
class Teeth {
public:
    // t ms; at_mouth: packet bounds within mouth_cm; shoulder: use hand in a backpack zone; d: palm-to-mouth cm
    bool step(double t, const void* id, bool at_mouth, bool shoulder, float d, const Settings& s) {
        if (!s.on || !s.mouth || id == nullptr || shoulder) { id_ = id; held_ = false; since_ = -1; return false; }
        if (id != id_) { id_ = id; held_ = false; since_ = -1; }
        if (held_) {
            if (d > d0_ + s.pull_cm + 25.f) { held_ = false; since_ = -1; }
            return held_;
        }
        if (!at_mouth) { since_ = -1; return false; }
        if (since_ < 0) since_ = t;
        if (t - since_ >= s.mouth_ms) { held_ = true; d0_ = d; }
        return held_;
    }
    void reset() { id_ = nullptr; held_ = false; since_ = -1; }
private:
    const void* id_ = nullptr;
    bool held_ = false;
    double since_ = -1;
    float d0_ = 0;
};

}  // namespace tear
