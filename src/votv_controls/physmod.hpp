#pragma once
// Control scheme (user 2026-12-03): plain grip = the game's interact (E), grip + trigger = every physics interaction
// (hand pick-up, Alyx pull and catch, two hands, doors, sliding-door handles, climbing, drive box lids, heavy props and
// carts, tearing, flashlight holster, shoulder bag). One place decides it per hand at the grip press:
//   trigger held at the press, or pressed within window_ms after it  -> Phys: the hand modules get this grip, the game
//                                                                       never does; the trigger is kept from the game
//                                                                       until it is let go
//   no trigger within window_ms                                       -> Interact: the game gets the grip (right = E,
//                                                                       left = the button layer), hand modules don't
// The choice holds until the grip is let go. on = false (menu Control scheme: Old): every grip goes everywhere, as before.
#include <cstdint>
#include <cstdio>
#include <string>

namespace physmod {

struct Settings {
    bool on = true;           // ctl_scheme: 1 New (grip = interact, grip+trigger = physics), 0 Old
    float window_ms = 150;    // ctl_phys_window_ms: trigger after the grip still counts as grip+trigger
    float press = 0.55f, release = 0.35f;   // trigger thresholds (the mapper's)
};

enum class St : uint8_t { Up, Pending, Interact, Phys, Vetoed };
inline const char* name(St s) {
    switch (s) { case St::Up: return "up"; case St::Pending: return "waiting for the trigger"; case St::Interact: return "interact (game's E)";
                 case St::Phys: return "physics (grip+trigger)"; case St::Vetoed: return "kept from the game"; }
    return "?";
}

struct Out {
    uint16_t phys = 0;        // grips the hand modules get
    uint16_t interact = 0;    // grips the game gets
    uint16_t pending = 0;     // grips nobody gets yet
    int interact_start = -1;  // side whose grip just became Interact (veto check), -1 none
    std::string event;
};

class Mod {
public:
    Settings s;
    static constexpr uint16_t kBits[2] = {0x0100, 0x0200};   // PAD_LSHOULDER, PAD_RSHOULDER

    // grips: physical grip bits; trig: physical triggers 0..1 (0 left, 1 right).
    Out step(uint16_t grips, const float trig[2], double t) {
        Out o;
        for (int side = 0; side < 2; ++side) {
            const bool g = (grips & kBits[side]) != 0;
            const bool tr = trig[side] >= s.press;
            St& st = st_[side];
            const St was = st;
            if (!g) st = St::Up;
            else if (st == St::Up) { if (tr) st = St::Phys; else { st = St::Pending; t0_[side] = t; } }
            if (st == St::Pending) {
                if (tr) st = St::Phys;
                else if (t - t0_[side] >= s.window_ms) { st = St::Interact; o.interact_start = side; }
            }
            if (st == St::Phys && was != St::Phys) tmask_[side] = true;
            if (tmask_[side] && trig[side] <= s.release) tmask_[side] = false;
            if (st != was && !(was == St::Up && st == St::Pending) && !(was == St::Pending && st == St::Up)) {
                if (!o.event.empty()) o.event += "; ";
                o.event += std::string(side ? "right" : "left") + " grip: " + name(st);
                if (was == St::Pending) { char b[48]; snprintf(b, sizeof b, " after %.0f ms", t - t0_[side]); o.event += b; }
                else if (was == St::Up && st == St::Phys) o.event += " (trigger already held)";
            }
            if (st == St::Phys) o.phys |= kBits[side];
            if (st == St::Interact) o.interact |= kBits[side];
            if (st == St::Pending) o.pending |= kBits[side];
        }
        return o;
    }
    void veto(int side) { if (st_[side] == St::Interact) st_[side] = St::Vetoed; }
    bool trig_masked(int side) const { return tmask_[side]; }
    St state(int side) const { return st_[side]; }
    void reset() { st_[0] = st_[1] = St::Up; tmask_[0] = tmask_[1] = false; }

private:
    St st_[2] = {St::Up, St::Up};
    double t0_[2] = {0, 0};
    bool tmask_[2] = {false, false};
};

}  // namespace physmod
