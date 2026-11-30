// Radial pick for the hold-E action menu (pure logic, no UEVR; unit-tested in groundwork_test.cpp). NOT USED YET.
//
// Game (dumps/blueprints/main/mainPlayer.txt): holding E builds the option list (buildActionList, from the look
// target's getActionOptions into playerInterface.actions/names); the wheel moves mainPlayer.actionIndex by 1 and
// wraps with max_actionIndex; selectedAction() reads actions[actionIndex] and the target's actionOptionIndex() runs
// it. Decision 3 in docs/VR-CONTROLS-PLAN.md recommends a radial at the hand: hold the button, tilt the stick (or
// move the hand) toward an option, release to pick. This only turns a 2D direction into an option index; the glue
// would pass it to mainPlayer.setActionIndex(int) (n = max_actionIndex).
//
// Layout: n options clockwise, option 0 centred straight up (stick forward), like a clock face.
#pragma once

#include <cmath>

namespace radial {

struct Settings {
    float dead = 0.35f;    // radial_dead: stick/hand deflection below this = nothing picked (release cancels)
    float hyst_deg = 8;    // radial_hyst: the picked option stays until the direction is this far into a neighbour
};

// Clockwise angle from straight up, 0..360.
inline float clock_deg(float x, float y) {
    float a = std::atan2(x, y) * 57.29577951f;
    return a < 0 ? a + 360.f : a;
}

class Radial {
public:
    Settings s;
    int sel = -1;   // current option, -1 = none

    // x right, y up/forward, each -1..1 (stick axes, or from_hand()). n options. Returns sel.
    int update(float x, float y, int n) {
        if (n <= 0 || std::sqrt(x * x + y * y) < s.dead) return sel = -1;
        if (sel >= n) sel = -1;
        const float w = 360.f / n;
        const float a = clock_deg(x, y);
        if (sel >= 0) {
            float d = std::fabs(std::fmod(a - sel * w + 540.f, 360.f) - 180.f);   // distance to sel's centre
            if (d <= w / 2 + s.hyst_deg) return sel;
        }
        return sel = (int)std::floor(std::fmod(a + w / 2, 360.f) / w) % n;
    }
    void reset() { sel = -1; }
};

// Hand offset since the button went down, in the view plane (cm right, cm up), to stick-like axes.
// radius_cm: hand travel that counts as full deflection (radial_hand_cm).
inline void from_hand(float right_cm, float up_cm, float radius_cm, float& x, float& y) {
    x = right_cm / radius_cm;
    y = up_cm / radius_cm;
    const float l = std::sqrt(x * x + y * y);
    if (l > 1) { x /= l; y /= l; }
}

}  // namespace radial
