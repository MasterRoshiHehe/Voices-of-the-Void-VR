// Offline test for view_overlay.hpp: head-locked quad faces the eyes with the head's roll, fills the asked view angle.
#include <cstdio>
#include <cstdlib>

#include "view_overlay.hpp"

using namespace viewov;
static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL: %s\n", what); ++fails; } }
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }
static bool near(V3 a, V3 b, float e = 1e-3f) { return near(a.x, b.x, e) && near(a.y, b.y, e) && near(a.z, b.z, e); }

int main() {
    // rot_from(axes(r)) gives the same axes back for many rotations (gimbal-safe away from +-90 pitch)
    for (float p = -80; p <= 80; p += 20)
        for (float y = -170; y <= 180; y += 35)
            for (float r = -170; r <= 180; r += 50) {
                const Axes a = axes({p, y, r});
                const Axes b = axes(rot_from(a));
                check(near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z), "rot_from round trip");
            }
    // Quad in front of the eyes, front face (+X) towards them, widget right (-Y) = head right, widget up (+Z) = head up
    for (Rot v : {Rot{0, 0, 0}, Rot{30, 75, 0}, Rot{-45, -120, 20}, Rot{10, 179, -35}}) {
        const V3 eye{100, -50, 170};
        const Placement pl = place(eye, v, 20, 100, 90);
        const Axes h = axes(v), q = axes(pl.r);
        check(near(pl.c, {eye.x + h.x.x * 20, eye.y + h.x.y * 20, eye.z + h.x.z * 20}), "centre 20 cm ahead");
        check(near(q.x, {-h.x.x, -h.x.y, -h.x.z}), "front faces the eyes");
        check(near({-q.y.x, -q.y.y, -q.y.z}, h.y), "widget right = head right");
        check(near(q.z, h.z), "widget up = head up (roll kept)");
    }
    // Size: 90 degrees at 20 cm = 40 cm
    const Placement s = place({}, {}, 20, 90, 90);
    check(near(s.w, 40, 0.01f) && near(s.h, 40, 0.01f), "90 deg at 20 cm is 40 cm");

    // Visibility
    DamageState d; DamageSettings st;
    check(!damage_visible(d, st), "full health, nothing: hidden");
    d.left = 0.5f; check(damage_visible(d, st), "hit flash shows");
    st.hit = false; check(!damage_visible(d, st), "hit flash off: hidden");
    d.left = 0; d.health = 40; check(damage_visible(d, st), "low health edges show");
    st.tunnel_k = 0; check(!damage_visible(d, st), "edges at 0%: hidden");
    d.health = 100; d.heal = 0.5f; d.heal_opacity = 0.4f; check(damage_visible(d, st), "heal flash shows");
    st.on = false; check(!damage_visible(d, st), "master off: hidden");
    st.on = true; d.heal = 0; d.dead = true; check(damage_visible(d, st), "dead: game's death look stays");

    if (fails) { std::printf("view_overlay_test: %d failed\n", fails); return 1; }
    std::printf("view_overlay_test: all passed\n");
    return 0;
}
