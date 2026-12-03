// climb.hpp: grip rules, energy, hand-over-hand body move and rebase, throw speed, climb-over gate and ease.
#include "climb.hpp"
#include <cstdio>
#include <cstdlib>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static bool close_to(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    using climb::Rule;
    climb::Settings s;
    // grip rules
    CHECK(climb::grip_rule(s, 0.9f, false, false, false, false) == Rule::Top);    // ledge top
    CHECK(climb::grip_rule(s, 0.1f, false, false, false, false) == Rule::None);   // flat wall, no edge, not thin
    CHECK(climb::grip_rule(s, 0.1f, false, false, true, false) == Rule::Edge);    // wall side under a top
    CHECK(climb::grip_rule(s, 0.1f, false, false, false, true) == Rule::Thin);    // pipe / rail / rung
    CHECK(climb::grip_rule(s, -0.9f, false, false, false, false) == Rule::None);  // ceiling
    CHECK(climb::grip_rule(s, 0.9f, true, false, false, false) == Rule::Door);    // doors: never
    CHECK(climb::grip_rule(s, 0.9f, false, true, false, false) == Rule::Moving);  // physics objects: never
    s.edge = 0; CHECK(climb::grip_rule(s, 0.1f, false, false, true, false) == Rule::None); s.edge = 25;
    s.thin = 0; CHECK(climb::grip_rule(s, 0.1f, false, false, false, true) == Rule::None); s.thin = 12;
    CHECK(climb::thin_back(-0.95f, true));
    CHECK(!climb::thin_back(-0.95f, false));   // another part behind
    CHECK(!climb::thin_back(0.2f, true));      // not facing away

    // energy
    CHECK(climb::can_grip(15.5f) && !climb::can_grip(15.f));
    CHECK(close_to(climb::cost_per_s(s, 1), 0.10f) && close_to(climb::cost_per_s(s, 2), 0.05f) && close_to(climb::cost_per_s(s, 0), 0));

    // hand over hand: newest hand leads, the other is rebased so it never drifts
    climb::Hold h[2];
    climb::V palm[2] = {{0, 0, 100}, {50, 0, 100}};
    climb::V d;
    CHECK(!climb::body_delta(h, palm, d) && climb::lead(h) == -1);
    h[1].on = true; h[1].anchor = {50, 0, 120}; h[1].seq = 1;   // right hand pulled down 20 cm: body goes up 20
    CHECK(climb::body_delta(h, palm, d) && close_to(d.z, 20) && close_to(d.x, 0));
    h[0].on = true; h[0].anchor = {0, 0, 140}; h[0].seq = 2;    // left grips later: it leads
    CHECK(climb::lead(h) == 0);
    CHECK(climb::body_delta(h, palm, d) && close_to(d.z, 40));
    CHECK(close_to(h[1].anchor.z, 140));                        // right rebased: palm 100 + body move 40
    palm[1] = {50, 0, 140};
    CHECK(climb::len(h[1].anchor - palm[1]) < 0.01f);           // so no "lose grip" gap
    h[0].on = false;                                            // newest lets go: the other leads alone
    CHECK(climb::lead(h) == 1);

    // throw
    climb::V f = climb::fling(s, {0, 0, 1000});
    CHECK(close_to(f.z, 350));
    s.fling = 0;
    f = climb::fling(s, {0, 0, 1000});
    CHECK(close_to(f.z, 0));
    s.fling = 1;

    // climb-over gate: ledge, top not above the head, feet under the top, energy
    CHECK(climb::over_try(s, true, 200, 220, 120, 50));
    CHECK(!climb::over_try(s, true, 230, 220, 120, 50));   // top above the head
    CHECK(!climb::over_try(s, true, 100, 220, 120, 50));   // already over it: just land
    CHECK(!climb::over_try(s, false, 200, 220, 120, 50));  // thin part / nothing
    CHECK(!climb::over_try(s, true, 200, 220, 120, 10));   // too tired
    s.mantle = false;
    CHECK(!climb::over_try(s, true, 200, 220, 120, 50));
    s.mantle = true;

    // ease like getUpTimeline: Z ahead of XY, ends exact
    climb::V a{0, 0, 0}, b{50, 0, 100};
    climb::V m = climb::over_pos(a, b, 0.5f);
    CHECK(close_to(m.z, 50) && m.x < 2);
    climb::V e = climb::over_pos(a, b, 1.f);
    CHECK(close_to(e.x, 50) && close_to(e.z, 100));
    CHECK(close_to(climb::over_pos(a, b, 0.f).z, 0));

    climb::Speed sp;
    for (int i = 0; i < 30; ++i) sp.step({0, 0, 1}, 0.01f);
    CHECK(close_to(sp.v.z, 100));

    std::printf("climb_test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
