// Offline test of eating logic (eat.hpp): mouth point and bite timing.
#include <cstdio>
#include "eat.hpp"
using namespace eat;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }
int main() {
    Settings s;
    // level head looking along +X: mouth 6 cm forward, 9 cm down
    V m = mouth({0, 0, 0}, 0, 0, s);
    CHECK(near(m.x, 6) && near(m.y, 0) && near(m.z, -9));
    // looking along +Y
    m = mouth({0, 0, 0}, 90, 0, s);
    CHECK(near(m.x, 0) && near(m.y, 6) && near(m.z, -9));
    // looking straight down: forward = -Z, head-down = +X (towards the chest... under the chin)
    m = mouth({0, 0, 0}, 0, -90, s);
    CHECK(near(m.z, -6) && near(m.x, -9));

    Biter b; int x = 1, y = 2;
    CHECK(!b.step(0, true, &x, s));
    CHECK(!b.step(299, true, &x, s));
    CHECK(b.step(300, true, &x, s));        // first bite after hold_ms
    CHECK(!b.step(900, true, &x, s));
    CHECK(b.step(1300, true, &x, s));       // next after bite_ms
    CHECK(!b.step(1400, false, &x, s));     // taken away
    CHECK(!b.step(1500, true, &x, s));      // starts over
    CHECK(b.step(1800, true, &x, s));
    CHECK(!b.step(1900, true, &y, s));      // other food starts over
    CHECK(b.step(2200, true, &y, s));
    printf(fails ? "eat_test: %d FAIL\n" : "eat_test: PASS\n", fails);
    return fails ? 1 : 0;
}
