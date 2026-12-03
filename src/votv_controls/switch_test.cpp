// switches.hpp checks (no UEVR). Build: CMake target switch_test.
#include <cmath>
#include <cstdio>
#include "switches.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    using namespace sw;
    // light switch plate: local bounds 1 x 8 x 12 cm, turned 90 deg (forward = world Y), scale 1
    Box b = box_from({-0.5f, -4, -6}, {0.5f, 4, 6}, {100, 50, 150}, {0, 1, 0}, {-1, 0, 0}, {0, 0, 1}, {1, 1, 1});
    CHECK(near(b.e[0], 0.5f) && near(b.e[1], 4) && near(b.e[2], 6));
    CHECK(near(dist(b, {100, 50, 150}), 0));               // inside
    CHECK(near(dist(b, {100, 53.5f, 150}), 3));            // 3 cm in front of the plate
    CHECK(near(dist(b, {100, 50, 160}), 4));               // 4 cm above its top edge
    CHECK(near(dist(b, {96, 50, 150}), 0));                // within its width (local y = world -x)
    // offset bounds centre + scale (trigger_button cube: 100 cm cube scaled 0.025 x 0.11 x 0.1, pivot at its base)
    Box c = box_from({-50, -50, 0}, {50, 50, 100}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.025f, 0.11f, 0.1f});
    CHECK(near(c.c.z, 5) && near(c.e[0], 1.25f) && near(c.e[1], 5.5f) && near(c.e[2], 5));
    CHECK(near(dist(c, {3.25f, 0, 5}), 2));

    // shape distance: a sphere of radius 2 at 10 cm in front (a carried can)
    auto sphere = [](V centre, float r) {
        return [=](V p, V& out) { V d = p - centre; float l = len(d); out = l < 1e-6f ? centre : centre + d * (r / l); return true; };
    };
    // plate front face at y = 50.5 (local x = world y), sphere surface at y = 58: 7.5 cm
    CHECK(near(dist_shape(b, sphere({100, 60, 150}, 2), {100, 60, 150}), 7.5f));
    CHECK(near(dist_shape(b, sphere({90, 60, 150}, 2), {90, 60, 150}), std::sqrt(6.f*6+9.5f*9.5f) - 2));   // off to the side: corner
    CHECK(dist_shape(b, sphere({100, 52, 150}, 2), {100, 52, 150}) < 0.01f);       // touching
    CHECK(dist_shape(b, [](V, V&) { return false; }, {0, 0, 0}) > 1e8f);           // shape without collision: not touching

    // press logic
    Settings s;   // touch 3, rearm 3, cool 600
    State st;
    CHECK(!step(st, 1e9f, 0, s) && st.armed);   // first sight, clear: armed
    CHECK(!step(st, 10, 100, s));
    CHECK(step(st, 2, 200, s));                // touch: one press
    CHECK(!step(st, 1, 300, s));               // still touching
    CHECK(!step(st, 4, 400, s));               // pulled back a little (release): no press
    CHECK(!step(st, 2, 1500, s));              // back in without clearing: no press (no double press on jitter)
    CHECK(!step(st, 7, 1600, s));              // cleared (> 6 cm): armed
    CHECK(step(st, 2.5f, 1700, s));            // next real press
    CHECK(!step(st, 10, 1750, s));
    CHECK(!step(st, 1, 1800, s));              // within 600 ms of the last press: ignored
    CHECK(!step(st, 1, 2500, s));              // still the same touch: nothing
    CHECK(!step(st, 10, 2600, s));
    CHECK(step(st, 1, 2700, s));
    State st2;
    CHECK(!step(st2, 1, 0, s) && !st2.armed);  // first seen while something touches it: not armed
    CHECK(!step(st2, 0.5f, 100, s));
    CHECK(!step(st2, 20, 200, s) && st2.armed);
    CHECK(step(st2, 0, 300, s));

    if (fails == 0) std::printf("switch_test: all passed\n");
    return fails ? 1 : 0;
}
