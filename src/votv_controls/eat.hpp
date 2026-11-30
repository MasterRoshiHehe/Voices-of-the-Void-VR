// VOTV VR: eating by bringing food to the mouth. Pure logic (no UEVR): settings, mouth point, bite timing.
// Game side and the why: eat_game.hpp.
#pragma once
#include <cmath>
#include <string>

namespace eat {

struct V { float x = 0, y = 0, z = 0; };

struct Settings {
    bool on = true;
    float mouth_cm = 10;    // food bounds within this distance of the mouth point = at the mouth
    float fwd_cm = 6;       // mouth point: this far in front of the eyes ...
    float down_cm = 9;      // ... and this far below them
    float hold_ms = 300;    // food must stay at the mouth this long before the first bite
    float bite_ms = 1000;   // time between bites while it stays there
    bool haptic = false;    // comfort default: haptics off
    float haptic_amp = 0.3f;
    bool log = true;
    // Edible classes (the game's own food: Use = eat, via actionOptionIndex). prop_food_C covers its subclasses.
    std::string foods = "prop_food_C,prop_cannedFood_C,prop_snack_C,prop_pizza_C,prop_popcorn_C,prop_jar_honey_C,prop_arirGamerYogur_C";
};

// Mouth point from the eye midpoint, head yaw and pitch (degrees, UE: X forward, Z up).
inline V mouth(V head, float yaw_deg, float pitch_deg, const Settings& s) {
    const float y = yaw_deg * 3.14159265f / 180.f, p = pitch_deg * 3.14159265f / 180.f;
    const V f{std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)};
    // head "down" (perpendicular to forward, in the vertical plane through it)
    const V d{std::sin(p) * std::cos(y), std::sin(p) * std::sin(y), -std::cos(p)};
    return {head.x + f.x * s.fwd_cm + d.x * s.down_cm, head.y + f.y * s.fwd_cm + d.y * s.down_cm, head.z + f.z * s.fwd_cm + d.z * s.down_cm};
}

// Bite timing: food at the mouth for hold_ms -> first bite, then one bite every bite_ms while it stays.
// Taking it away (or a different food) starts over.
class Biter {
public:
    // t in ms. at_mouth: edible food in the hand within mouth_cm. id: the food (any stable pointer value).
    bool step(double t, bool at_mouth, const void* id, const Settings& s) {
        if (!at_mouth || id != id_) { id_ = at_mouth ? id : nullptr; since_ = at_mouth ? t : -1; last_ = -1; return false; }
        if (since_ < 0) since_ = t;
        if (last_ < 0) {
            if (t - since_ >= s.hold_ms) { last_ = t; return true; }
            return false;
        }
        if (t - last_ >= s.bite_ms) { last_ = t; return true; }
        return false;
    }
    void reset() { id_ = nullptr; since_ = last_ = -1; }
private:
    const void* id_ = nullptr;
    double since_ = -1, last_ = -1;
};

}  // namespace eat
