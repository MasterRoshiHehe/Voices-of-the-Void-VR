#include "physmod.hpp"
#include <cstdio>
#include <cstdlib>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
int main() {
    using namespace physmod;
    const uint16_t L = 0x0100, R = 0x0200;
    { Mod m; float tr[2] = {0, 0};
      Out o = m.step(R, tr, 0); CHECK(o.pending == R && o.phys == 0 && o.interact == 0);
      o = m.step(R, tr, 100); CHECK(o.pending == R);
      o = m.step(R, tr, 160); CHECK(o.interact == R && o.interact_start == 1);
      tr[1] = 1; o = m.step(R, tr, 300); CHECK(o.interact == R && o.phys == 0);   // late trigger: stays interact
      CHECK(!m.trig_masked(1));
      o = m.step(0, tr, 400); CHECK(o.interact == 0 && m.state(1) == St::Up); }
    { Mod m; float tr[2] = {0, 0};
      Out o = m.step(R, tr, 0); tr[1] = 0.9f; o = m.step(R, tr, 80); CHECK(o.phys == R && m.trig_masked(1));
      tr[1] = 0.1f; o = m.step(R, tr, 200); CHECK(o.phys == R && !m.trig_masked(1));   // trigger let go: grab continues
      o = m.step(0, tr, 300); CHECK(o.phys == 0); }
    { Mod m; float tr[2] = {0.8f, 0};
      Out o = m.step(L, tr, 0); CHECK(o.phys == L && m.trig_masked(0));
      o = m.step(0, tr, 50); CHECK(m.trig_masked(0));   // grip let go first: trigger stays kept from the game
      tr[0] = 0; o = m.step(0, tr, 60); CHECK(!m.trig_masked(0)); }
    { Mod m; float tr[2] = {0, 0};
      m.step(R, tr, 0); Out o = m.step(R, tr, 200); CHECK(o.interact_start == 1); m.veto(1);
      o = m.step(R, tr, 210); CHECK(o.interact == 0 && o.phys == 0 && m.state(1) == St::Vetoed);
      o = m.step(0, tr, 220); CHECK(m.state(1) == St::Up); }
    { Mod m; m.s.window_ms = 0; float tr[2] = {0, 0};
      Out o = m.step(R, tr, 0); CHECK(o.interact == R); }
    std::printf(fails ? "physmod_test: %d FAILED\n" : "physmod_test: all passed\n", fails);
    return fails ? 1 : 0;
}
