// Offline test for world_ui.hpp (panel facing, laser hit, laser buttons). Exit code 0 = pass.
#include "world_ui.hpp"

#include <cstdio>

using namespace worldui;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++fails;
}
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

int main() {
    // Panel 100 cm ahead of an eye looking along +X, same height: it faces back along -X.
    const V3 eye{0, 0, 170};
    Frame f = facing({100, 0, 170}, eye, 60, 30, true);
    check(near(f.n.x, -1) && near(f.n.y, 0) && near(f.n.z, 0), "front faces the eye");
    // Viewer looks along +X: their right is +Y in UE. Widget right must be the viewer's right.
    check(near(f.r.y, 1) && near(f.r.x, 0), "widget right = viewer's right");
    check(near(f.u.z, 1), "widget up = world up");

    float u, v, d; V3 w;
    check(hit(f, eye, {1, 0, 0}, 500, u, v, w, d) && near(u, 0.5f) && near(v, 0.5f) && near(d, 100), "laser at the centre");
    // Aim at the viewer's right / upper edge: u = 1 at +30 cm right, v = 0 at +15 cm up.
    {
        V3 p{0, 30, 185};
        check(hit(f, p, {1, 0, 0}, 500, u, v, w, d) && near(u, 1) && near(v, 0), "top-right corner = u 1, v 0");
    }
    {
        V3 p{0, -30, 155};
        check(hit(f, p, {1, 0, 0}, 500, u, v, w, d) && near(u, 0) && near(v, 1), "bottom-left corner = u 0, v 1");
    }
    check(!hit(f, eye, {-1, 0, 0}, 500, u, v, w, d), "pointing away: no hit");
    check(!hit(f, {200, 0, 170}, {-1, 0, 0}, 500, u, v, w, d), "from behind: no hit");
    check(!hit(f, {0, 50, 170}, {1, 0, 0}, 500, u, v, w, d), "beside the panel: no hit");
    check(!hit(f, eye, {1, 0, 0}, 50, u, v, w, d), "too far: no hit");

    // Panel below the eye with tilt: leans back to face up at the eye.
    Frame t = facing({50, 0, 120}, eye, 60, 30, true);
    check(t.n.z > 0.5f && t.pitch > 0, "panel below the eye tilts up to it");
    Frame nt = facing({50, 0, 120}, eye, 60, 30, false);
    check(near(nt.n.z, 0) && near(nt.pitch, 0), "tilt off: upright");
    // Tilted panel: laser from the eye through its centre still hits the middle.
    {
        V3 dir = t.c - eye; const float l = dir.len(); dir = dir * (1.f / l);
        check(hit(t, eye, dir, 500, u, v, w, d) && near(u, 0.5f, 1e-3f) && near(v, 0.5f, 1e-3f), "tilted: centre hit");
    }
    // Panel to the side (eye at origin, panel along +Y): still faces the eye, right is the viewer's right (-X here).
    {
        Frame s = facing({0, 100, 170}, eye, 60, 30, false);
        check(near(s.n.y, -1) && near(s.r.x, -1), "side panel faces the eye, right = viewer's right");
    }

    // Buttons.
    Clicks c;
    ClickIn in; in.on_panel = true; in.t = 0;
    in.trig = true;
    check(c.update(in).lmb == 0, "trigger held when the panel opens doesn't press");
    in.trig = false; c.update(in);
    in.trig = true; in.t = 10;
    check(c.update(in).lmb == 1, "trigger press on the panel = left press");
    in.on_panel = false; in.t = 20;
    check(c.update(in).lmb == 0 && c.lmb_down(), "drag off the panel keeps it held");
    in.trig = false; in.t = 30;
    check(c.update(in).lmb == -1 && !c.lmb_down(), "release off the panel = left release");
    in.trig = true; in.t = 40;
    check(c.update(in).lmb == 0, "press off the panel does nothing");
    in.trig = false; in.on_panel = true; c.update(in);
    in.alt = true; in.t = 50;
    check(c.update(in).rmb == 1, "face button = right press");
    check(c.release_all().rmb == -1, "closing releases what is held");
    in.alt = false; c.update(in);
    in.stick_y = 0.9f; in.t = 100;
    check(c.update(in).wheel == 1, "stick up = wheel up");
    in.t = 150;
    check(c.update(in).wheel == 0, "no repeat before wheel_repeat_ms");
    in.t = 310;
    check(c.update(in).wheel == 1, "repeat after wheel_repeat_ms");
    in.stick_y = -0.9f; in.t = 320;
    check(c.update(in).wheel == 0, "direction change waits for the repeat time");
    in.stick_y = 0; in.t = 330; c.update(in);
    in.stick_y = -0.9f; in.t = 340;
    check(c.update(in).wheel == -1, "stick down after centre = wheel down at once");

    V3 a = follow({0, 0, 0}, {10, 0, 0}, 0.05f, 0.1f);
    check(near(a.x, 5), "follow: half way with dt = smooth / 2");
    check(near(follow({0, 0, 0}, {10, 0, 0}, 0.05f, 0).x, 10), "follow: smooth 0 = exact");

    // frame_xz: any front / text-up gives back UE's rotator. Rebuild the axes from (pitch, yaw, roll) as
    // FRotationMatrix does and compare.
    {
        const float P[] = {0, 30, -70, 85}, Y[] = {0, 45, -120, 170}, R[] = {0, 90, -35, 160};
        bool all = true;
        for (float pd : P) for (float yd : Y) for (float rd : R) {
            const float p = pd * kPi / 180, y = yd * kPi / 180, r = rd * kPi / 180;
            const float cp = std::cos(p), sp = std::sin(p), cy = std::cos(y), sy = std::sin(y), cr = std::cos(r), sr = std::sin(r);
            const V3 X{cp * cy, cp * sy, sp}, Z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
            const V3 Yax{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
            Frame g = frame_xz({1, 2, 3}, X, Z, 10, 5);
            const float gp = g.pitch * kPi / 180, gy = g.yaw * kPi / 180, gr = g.roll * kPi / 180;
            const float a = std::cos(gp), b = std::sin(gp), c = std::cos(gy), d = std::sin(gy), e = std::cos(gr), h = std::sin(gr);
            const V3 X2{a * c, a * d, b}, Z2{-(e * b * c + h * d), c * h - e * b * d, e * a};
            const bool ok = near(X2.x, X.x, 1e-3f) && near(X2.y, X.y, 1e-3f) && near(X2.z, X.z, 1e-3f)
                         && near(Z2.x, Z.x, 1e-3f) && near(Z2.y, Z.y, 1e-3f) && near(Z2.z, Z.z, 1e-3f)
                         && near(g.r.x, -Yax.x, 1e-3f) && near(g.r.y, -Yax.y, 1e-3f) && near(g.r.z, -Yax.z, 1e-3f);
            if (!ok) { all = false; std::printf("  frame_xz mismatch at p %.0f y %.0f r %.0f -> %.1f %.1f %.1f\n", pd, yd, rd, g.pitch, g.yaw, g.roll); }
        }
        check(all, "frame_xz: front + text-up -> UE pitch/yaw/roll (64 cases)");
        Frame g = frame_xz({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 10, 5);   // face up, text-up along +X (a watch on a level wrist)
        check(near(g.n.z, 1) && near(g.u.x, 1) && near(g.r.y, 1), "frame_xz: face up, text-up +X, right = +Y");
        Frame h = frame_xz({0, 0, 0}, {-1, 0, 0}, {0, 0, 1}, 10, 5);
        Frame k = facing({0, 0, 0}, {-100, 0, 0}, 10, 5, true);
        check(near(h.r.x, k.r.x) && near(h.r.y, k.r.y) && near(h.roll, 0) && near(std::fabs(h.yaw), 180), "frame_xz upright = facing()");
    }
    {   // compass: the game's two formulas agree on north = +Y (compassAngle no-target vs target branch)
        bool agree = true;
        for (float yd = -180; yd < 180; yd += 15) {
            const float y = yd * kPi / 180;
            const float a_north = std::atan2(-std::cos(y), -std::sin(y)) * 180 / kPi;            // DegAtan2(-fwd.X, -fwd.Y)
            const float a_target = 90.f - yd + 180.f;                                              // yaw(+Y) - camYaw + 180
            float diff = std::fmod(a_north - a_target + 720.f, 360.f);
            if (diff > 1e-2f && diff < 360 - 1e-2f) agree = false;
        }
        check(agree, "compass: no-target angle = angle towards +Y (north = +Y)");
        int k = -1;
        V3 d = compass_dir({0, 0, 0}, true, {0, 0, 0}, false, {}, k);
        check(k == 0 && near(d.y, 1), "compass: nothing set -> north");
        d = compass_dir({0, 0, 100}, true, {300, 0, 0}, true, {0, -50, 0}, k);
        check(k == 1 && near(d.x, 1) && near(d.z, 0), "compass: compassLocation wins, flat");
        d = compass_dir({0, 0, 0}, true, {0, 0, 0}, true, {0, -50, 9}, k);
        check(k == 2 && near(d.y, -1), "compass: target actor when no location");
    }
    {   // double-click: second press soon and close = dbl; late, far, or a third press = not
        Clicks c; ClickIn in; in.on_panel = true; in.u = 0.5f; in.v = 0.5f;
        c.update(in);                                   // trigger up first (a button held at open doesn't press)
        in.t = 1000; in.trig = true; ClickOut o = c.update(in);
        check(o.lmb == 1 && !o.dbl, "dbl: first press is a plain press");
        in.t = 1100; in.trig = false; c.update(in);
        in.t = 1250; in.trig = true; in.u = 0.51f; o = c.update(in);
        check(o.lmb == 1 && o.dbl, "dbl: second press 250 ms later, 1% away = double-click");
        in.t = 1350; in.trig = false; c.update(in);
        in.t = 1450; in.trig = true; o = c.update(in);
        check(o.lmb == 1 && !o.dbl, "dbl: third press starts over");
        in.t = 1500; in.trig = false; c.update(in);
        in.t = 2000; in.trig = true; o = c.update(in);
        check(!o.dbl, "dbl: 550 ms later = no double-click");
        in.t = 2050; in.trig = false; c.update(in);
        in.t = 2150; in.trig = true; in.u = 0.6f; o = c.update(in);
        check(!o.dbl, "dbl: 9% away = no double-click");
        c.s.dbl_ms = 0; in.t = 2200; in.trig = false; c.update(in); in.t = 2250; in.trig = true; in.u = 0.6f; o = c.update(in);
        check(!o.dbl, "dbl: off at 0 ms");
    }
    {   // look-at square in 3D: 20 cm cube 100 cm ahead, then a tall box, then from the side
        Frame f;
        check(look_rect({100, 0, 0}, {10, 10, 10}, 17.3f, {0, 0, 0}, 0, 1, f), "look rect: cube ahead");
        check(near(f.c.y, 0, 0.01f) && near(f.c.z, 0, 0.01f) && f.c.x < 90 && near(f.w, f.h, 0.01f), "look rect: centred, square, in front of the cube");
        check(near(f.w * 100 / f.c.x, 20 * 100 / 90.f, 0.5f), "look rect: covers the cube's near face angle");
        look_rect({100, 0, 0}, {10, 10, 40}, 42.4f, {0, 0, 0}, 0, 1, f);
        check(f.h > 3 * f.w, "look rect: tall box -> tall rect");
        look_rect({100, 0, 0}, {1, 1, 1}, 1.7f, {0, 0, 0}, 0, 6, f);
        check(near(f.w, 6) && near(f.h, 6), "look rect: tiny thing -> min size");
        check(look_rect({0, 0, 0}, {10, 10, 10}, 17.3f, {5, 5, 0}, 0, 1, f) && (f.c - V3{5, 5, 0}).len() >= 3.5f, "look rect: eye inside the bounds stays >= half the distance away");
        V3 p[32]; int32_t tri[96];
        bracket_mesh(20, 10, 0.5f, 4, p, tri);
        bool in = true; for (auto& q : p) in = in && std::fabs(q.y) <= 10.001f && std::fabs(q.z) <= 5.001f && q.x == 0;
        bool idx = true; for (int32_t i : tri) idx = idx && i >= 0 && i < 32;
        check(in && idx, "brackets: inside the rect, indices valid");
    }
    std::printf(fails ? "world_ui_test: %d FAILED\n" : "world_ui_test: all passed\n", fails);
    return fails ? 1 : 0;
}
