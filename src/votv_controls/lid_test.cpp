// lid.hpp checks (no UEVR). Build: CMake target lid_test.
#include <cstdio>
#include "lid.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    using namespace lid;
    // drive box overlap: centre (0,0,21), extent 21 x 13 x 5, top at z 26; reach 6, band 4
    const V c{0, 0, 21}, f{1, 0, 0}, r{0, 1, 0}, u{0, 0, 1}, e{21, 13, 5};
    CHECK(in_zone({0, 0, 26}, c, f, r, u, e, 6, 4));       // on the lid
    CHECK(in_zone({0, 0, 31}, c, f, r, u, e, 6, 4));       // 5 cm above it
    CHECK(!in_zone({0, 0, 33}, c, f, r, u, e, 6, 4));      // too high
    CHECK(in_zone({25, 0, 24}, c, f, r, u, e, 6, 4));      // at the lid's edge, beside the box
    CHECK(!in_zone({25, 0, 15}, c, f, r, u, e, 6, 4));     // box side lower down: whole box
    CHECK(!in_zone({0, 20, 24}, c, f, r, u, e, 6, 4));     // too far to the side
    // turned 90 deg: long side along world y
    CHECK(in_zone({0, 25, 24}, c, {0, 1, 0}, {-1, 0, 0}, u, e, 6, 4));
    CHECK(!in_zone({25, 0, 24}, c, {0, 1, 0}, {-1, 0, 0}, u, e, 6, 4));
    float d = 0;
    in_zone({3, 4, 26}, c, f, r, u, e, 6, 4, &d);
    CHECK(d > 4.99f && d < 5.01f);
    if (fails == 0) std::printf("lid_test: all passed\n");
    return fails ? 1 : 0;
}
