// slide.hpp checks (no UEVR). Build: CMake target slide_test.
#include <cstdio>
#include "slide.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    slide::Settings def;
    CHECK(def.reach_cm == 5 && def.half_w_cm == 5 && def.low_cm == 115 && def.high_cm == 130);   // user's tuned values
    slide::Settings s; s.half_w_cm = 20; s.low_cm = 70; s.high_cm = 150;   // wider box for the geometry checks
    const float ex = 95.1f, ey = 5, ez = 125;   // door_C coll box, actor scale 1 (resize 0.951 on x)
    const float mid = (s.low_cm + s.high_cm) * 0.5f - ez;   // middle of the handle band, box frame
    CHECK(slide::handle_dist(s, 0, 0, mid, ex, ey, ez) == 0);                 // on the seam
    CHECK(slide::handle_dist(s, 0, 12, mid, ex, ey, ez) - 7 < 1e-3f);         // 7 cm in front of the face
    CHECK(slide::handle_dist(s, 0, -12, mid, ex, ey, ez) - 7 < 1e-3f);        // other side of the door too
    CHECK(slide::handle_dist(s, 15, 3, mid, ex, ey, ez) == 0);                // on a leaf, near the seam
    CHECK(std::fabs(slide::handle_dist(s, 60, 0, mid, ex, ey, ez) - 40) < 1e-3f);   // out by the frame: 40 cm off
    CHECK(slide::handle_dist(s, 0, 0, ez - 5, ex, ey, ez) > 50);              // top of the door: not a handle
    CHECK(slide::handle_dist(s, 0, 0, -ez + 10, ex, ey, ez) > 50);            // floor: not a handle
    // wider than the door: capped to the door
    slide::Settings w = s; w.half_w_cm = 500;
    CHECK(slide::handle_dist(w, 96, 0, mid, ex, ey, ez) > 0.5f && slide::handle_dist(w, 90, 0, mid, ex, ey, ez) == 0);
    CHECK(slide::door_dist(0, 30, 0, ex, ey, ez) == 25);
    if (fails == 0) std::printf("slide_test: all passed\n");
    return fails ? 1 : 0;
}
