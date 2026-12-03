// door.hpp checks (no UEVR). Build: CMake target door_test.
#include <cstdio>
#include "door.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    door::Settings s;
    const door::V n{1, 0, 0};
    // hand moving into the leaf at 100 cm/s, leaf still: impulse along n = m * k * 100
    auto i = door::push_impulse(s, 20, {100, 0, 0}, {}, n);
    CHECK(std::fabs(i.x - 20 * s.push_k * 100) < 1e-3f && i.y == 0 && i.z == 0);
    // moving away from the leaf: nothing (a push can't pull)
    i = door::push_impulse(s, 20, {-100, 0, 0}, {}, n);
    CHECK(i.x == 0);
    // resting hand (slower than min_speed): nothing
    i = door::push_impulse(s, 20, {s.min_speed * 0.5f, 0, 0}, {}, n);
    CHECK(i.x == 0);
    // leaf already swinging away faster than the hand: nothing
    i = door::push_impulse(s, 20, {50, 0, 0}, {80, 0, 0}, n);
    CHECK(i.x == 0);
    // sideways hand speed doesn't push
    i = door::push_impulse(s, 20, {0, 300, 0}, {}, n);
    CHECK(i.x == 0 && i.y == 0);
    // speed cap
    i = door::push_impulse(s, 1, {10000, 0, 0}, {}, n);
    CHECK(std::fabs(i.x - s.push_k * s.max_speed) < 1e-3f);
    // drag: point 10 cm behind the hand pulls toward the hand
    auto d = door::drag_impulse(s, 20, {10, 0, 0}, {0, 0, 0}, {});
    CHECK(d.x > 0 && d.y == 0);
    // drag at the hand already moving at the wanted speed: nothing
    d = door::drag_impulse(s, 20, {10, 0, 0}, {0, 0, 0}, {10 * s.drag_gain, 0, 0});
    CHECK(std::fabs(d.x) < 1e-3f);
    // velocity: 1 cm in 10 ms = 100 cm/s after settling; hitch resets
    door::Vel v;
    v.step({0, 0, 0}, 0);
    door::V r{};
    for (int k = 1; k <= 20; ++k) r = v.step({(float)k, 0, 0}, k * 10.0);
    CHECK(std::fabs(r.x - 100) < 1);
    r = v.step({0, 0, 0}, 1000);
    CHECK(r.x == 0);
    // hinge: axis z through origin, point at (50,0,0); pushing along +y at 100 cm/s = 2 rad/s
    {
        door::Settings h; h.push_k = 1;
        float w = 0;
        CHECK(door::push_omega(h, {0, 100, 0}, {50, 0, 0}, {}, {0, 0, 1}, {0, 1, 0}, 0, w) && std::fabs(w - 2) < 1e-3f);
        // the other side of the leaf: turns the other way
        CHECK(door::push_omega(h, {0, -100, 0}, {50, 0, 0}, {}, {0, 0, 1}, {0, -1, 0}, 0, w) && std::fabs(w + 2) < 1e-3f);
        // already turning faster that way: leave it
        CHECK(!door::push_omega(h, {0, 100, 0}, {50, 0, 0}, {}, {0, 0, 1}, {0, 1, 0}, 3, w));
        // pushing along the leaf (towards the hinge): nothing
        CHECK(!door::push_omega(h, {-100, 0, 0}, {50, 0, 0}, {}, {0, 0, 1}, {-1, 0, 0}, 0, w));
        // at the hinge line: nothing
        CHECK(!door::push_omega(h, {0, 100, 0}, {1, 0, 0}, {}, {0, 0, 1}, {0, 1, 0}, 0, w));
        // drag: hand 0.1 rad ahead of the held point -> 0.1 * gain, sign follows the axis
        const float a = 0.1f;
        float dw = door::drag_omega(h, {50 * std::cos(a), 50 * std::sin(a), 20}, {50, 0, 0}, {}, {0, 0, 1});
        CHECK(std::fabs(dw - a * h.drag_gain) < 1e-3f);
        dw = door::drag_omega(h, {50 * std::cos(a), -50 * std::sin(a), 0}, {50, 0, 0}, {}, {0, 0, 1});
        CHECK(std::fabs(dw + a * h.drag_gain) < 1e-3f);
        // cap: big gap -> point speed max_speed
        dw = door::drag_omega(h, {0, 50, 0}, {50, 0, 0}, {}, {0, 0, 1});
        CHECK(std::fabs(dw * 50 - h.max_speed) < 1e-2f);
    }
    std::printf(fails ? "door_test: %d FAILED\n" : "door_test: all passed\n", fails);
    return fails ? 1 : 0;
}
