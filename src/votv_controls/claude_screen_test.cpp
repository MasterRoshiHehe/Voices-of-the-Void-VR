// Offline test: laser against a monitor box, the picture frame on its glass face, offsets (claude_screen.hpp).
#include <cstdio>
#include "claude_screen.hpp"
using namespace claudescr;
static int fails = 0;
static void check(const char* what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static bool near(float a, float b, float e = 0.05f) { return std::fabs(a - b) < e; }
int main() {
    // A monitor 50 wide (Y), 30 high (Z), 4 deep (X), glass facing -X, standing at x=100; laser from the origin along +X.
    Box b{{-2, -25, -15}, {2, 25, 15}, {100, 0, 120}, {0, 0, 0}, {1, 1, 1}};
    FaceHit h = ray_box(b, {0, 0, 120}, {1, 0, 0}, 300);
    check("laser hits the box", h.ok);
    check("enters the -X face at 98 cm", h.ok && h.axis == 0 && h.sign == -1 && near(h.t, 98));
    Frame f = face_frame(b, h, {1, 0, 0});
    check("picture front faces the laser (-X)", near(f.n.x, -1) && near(f.n.y, 0) && near(f.n.z, 0));
    check("picture centre on the glass", near(f.c.x, 98) && near(f.c.y, 0) && near(f.c.z, 120));
    check("picture 50 x 30 cm", near(f.w, 50) && near(f.h, 30));
    check("picture up is world up", near(f.u.z, 1));
    // u, v: laser at the top-left as seen from the laser side (UE: +Y is the viewer's right when looking along +X)
    float u = 0, v = 0, dist = 0; V3 w{};
    bool on = worldui::hit(f, {0, -20, 130}, {1, 0, 0}, 300, u, v, w, dist);
    check("laser on the picture, near its top-left", on && u < 0.2f && v < 0.25f);
    // scaled monitor (scale 2): face is twice the size
    Box b2 = b; b2.scale = {1, 2, 2};
    FaceHit h2 = ray_box(b2, {0, 0, 120}, {1, 0, 0}, 300);
    Frame f2 = face_frame(b2, h2, {1, 0, 0});
    check("scale doubles the face", h2.ok && near(f2.w, 100) && near(f2.h, 60));
    // turned monitor (yaw 90): glass faces -Y, laser along +Y
    Box b3{{-2, -25, -15}, {2, 25, 15}, {0, 100, 120}, {0, 90, 0}, {1, 1, 1}};
    FaceHit h3 = ray_box(b3, {0, 0, 120}, {0, 1, 0}, 300);
    Frame f3 = face_frame(b3, h3, {0, 1, 0});
    check("yawed monitor: face towards the laser", h3.ok && near(f3.n.y, -1) && near(f3.w, 50) && near(f3.h, 30));
    // missed and out of reach
    check("laser past the box misses", !ray_box(b, {0, 40, 120}, {1, 0, 0}, 300).ok);
    check("box beyond reach misses", !ray_box(b, {0, 0, 120}, {1, 0, 0}, 50).ok);
    // adjustments
    Adjust a; a.fwd = 1; a.up = 2; a.sw = 0.5f; a.sh = 0.8f;
    Frame g = adjusted(f, a);
    check("forward moves towards the viewer", near(g.c.x, 97) && near(g.c.z, 122));
    check("width / height scale", near(g.w, 25) && near(g.h, 24));
    Adjust t; t.fwd = 0; t.tilt = 10;
    Frame gt = adjusted(f, t);
    check("tilt turns the top towards the viewer", gt.u.x < -0.1f && gt.n.z < -0.1f);
    int pw = 0, ph = 0; picture_size(f, 1280, pw, ph);
    check("picture 1280 x 768 for a 50 x 30 face", pw == 1280 && ph == 768);
    check("screen names", screen_name("screen_coords", false) && screen_name("Monitor2", false) && !screen_name("desk", false) && screen_name("anything", true));
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
