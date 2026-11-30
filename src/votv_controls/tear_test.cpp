// Offline test of tearing logic (tear.hpp): second-hand hold, resistance timing, letting go.
#include <cstdio>
#include "tear.hpp"
using namespace tear;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    Settings s;   // pull 12 cm, hold 900 ms
    int pk = 1, other = 2;
    {   // grip far from the packet: no hold
        Tearer m; Out o = m.step(0, &pk, true, false, 20, s);
        CHECK(!o.hold);
        o = m.step(10, &pk, true, true, 20, s);   // came near with the grip already held: not a fresh press
        CHECK(!o.hold);
    }
    {   // fresh grip near, then pull and hold
        Tearer m; m.step(0, &pk, false, true, 20, s);
        Out o = m.step(10, &pk, true, true, 20, s);
        CHECK(o.hold && o.event && !o.tear);
        o = m.step(20, &pk, true, false, 26, s);   // half way: stretched, no tear (palm may leave reach while pulling)
        CHECK(o.hold && o.stretch > 0.2f && o.stretch < 0.5f && !o.tear);
        double t = 20; bool torn = false;
        for (int i = 0; i < 20 && !torn; ++i) { t += 50; o = m.step(t, &pk, true, false, 33, s); torn = o.tear; }
        CHECK(torn && t >= 900 && t <= 1000);
        o = m.step(t + 10, &pk, true, true, 33, s);   // grip still held after the tear: no new hold
        CHECK(!o.hold && !o.tear);
    }
    {   // a short jerk does not tear; easing off builds it back down
        Tearer m; m.step(0, &pk, false, true, 20, s); m.step(10, &pk, true, true, 20, s);
        Out o; double t = 10;
        for (int i = 0; i < 8; ++i) { t += 50; o = m.step(t, &pk, true, false, 40, s); }   // 400 ms
        CHECK(!o.tear);
        for (int i = 0; i < 10; ++i) { t += 50; o = m.step(t, &pk, true, false, 20, s); }  // back together
        CHECK(!o.tear && o.stretch < 0.01f);
        for (int i = 0; i < 12; ++i) { t += 50; o = m.step(t, &pk, true, false, 40, s); CHECK(!o.tear); }  // 600 ms, starts from 0
    }
    {   // letting go or a different packet ends the hold
        Tearer m; m.step(0, &pk, false, true, 20, s); m.step(10, &pk, true, true, 20, s);
        Out o = m.step(20, &pk, false, true, 30, s);
        CHECK(!o.hold && o.event);
        m.step(30, &pk, true, true, 20, s);
        o = m.step(40, &other, true, true, 20, s);
        CHECK(!o.hold);
    }
    {   // off: nothing
        Settings off = s; off.on = false; Tearer m; m.step(0, &pk, false, true, 20, off);
        CHECK(!m.step(10, &pk, true, true, 20, off).hold);
    }
    printf(fails ? "tear_test: %d FAILED\n" : "tear_test: all passed\n", fails);
    return fails ? 1 : 0;
}
