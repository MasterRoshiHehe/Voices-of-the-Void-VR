// Offline tests for pointer_math.hpp. Exit code 0 = all pass.
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "pointer_math.hpp"

using namespace votv;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
}
static bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

static Quat yaw_quat(float deg) {  // rotation about +Y
    float r = deg * 3.14159265f / 180.f;
    return {0, std::sin(r / 2), 0, std::cos(r / 2)};
}
static Quat pitch_quat(float deg) {  // rotation about +X (positive = look up)
    float r = deg * 3.14159265f / 180.f;
    return {std::sin(r / 2), 0, 0, std::cos(r / 2)};
}
static Quat mul(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

int main() {
    ScreenModel m;  // 2 m away, 2 m wide, 16:9
    Vec3 head{0, 1.6f, 0};

    // Identity head: screen centred straight ahead (-Z).
    auto s = place_screen(head, Quat{}, m);
    check(s.has_value(), "screen placed for identity head");
    check(near(s->center.z, -2.f) && near(s->center.y, 1.6f), "screen centre 2 m ahead at head height");
    check(near(s->right.x, 1.f), "screen right = +X when looking down -Z");

    // Ray straight from the head forward hits the centre.
    auto h = hit_screen(*s, head, {0, 0, -1});
    check(h && near(h->u, 0.5f) && near(h->v, 0.5f) && h->on_screen, "forward ray hits centre (0.5, 0.5)");

    // Ray to the top-left corner.
    Vec3 tl = s->center + s->right * (-s->width / 2) + s->up * (s->height / 2);
    h = hit_screen(*s, head, normalize(tl - head));
    check(h && near(h->u, 0.f) && near(h->v, 0.f), "ray to top-left corner -> (0, 0)");

    // Right of centre -> u > 0.5; below -> v > 0.5.
    h = hit_screen(*s, head, normalize(Vec3{0.5f, -0.2f, -2.f}));
    check(h && h->u > 0.5f && h->v > 0.5f, "right/below -> u>0.5, v>0.5");

    // Pointing backwards: no hit.
    check(!hit_screen(*s, head, {0, 0, 1}).has_value(), "ray pointing away: no hit");

    // UEVR-fixed quad (UI_Distance 2, UI_Size 2, 2560x1440): independent of the head pose.
    {
        ScreenModel u;  // defaults = UEVR's 2 / 2 / 16:9, no offsets
        auto f = place_screen_fixed(u);
        check(near(f.center.z, -2.f) && near(f.center.x, 0.f) && near(f.height, 1.125f), "fixed quad: centre (0,0,-2), 2 x 1.125 m");
        auto fh = hit_screen(f, {0, 0, 0}, {0, 0, -1});
        check(fh && near(fh->u, 0.5f) && near(fh->v, 0.5f), "fixed quad: forward ray from origin hits centre");
        // Run 2026-11-29 17:19: head at activation (0,-0.04,-0.11), forward (-0.12,0.03,-0.99). The old pinned
        // model centred its quad on that yaw; UEVR's quad stays at -Z. Same ray, ~0.06 u apart (~150 px).
        Vec3 o{0.2f, -0.3f, -0.3f}, d = normalize(Vec3{-0.1f, 0.15f, -1.f});
        auto a = hit_screen(f, o, d);
        float yaw = std::atan2(0.12f, 0.99f) * 180.f / 3.14159265f;  // head turned left
        auto pinned = place_screen({0, -0.04f, -0.11f}, yaw_quat(yaw), u);
        auto b = hit_screen(*pinned, o, d);
        check(a && b && std::fabs(a->u - b->u) > 0.04f, "fixed vs head-pinned quad differ for a 7 deg head yaw");
        u.offset_up = 0.1f;
        auto fu = place_screen_fixed(u);
        auto fuh = hit_screen(fu, {0, 0.1f, 0}, {0, 0, -1});
        check(fuh && near(fuh->v, 0.5f), "fixed quad: UI_Y_Offset raises the centre");
        // Standing origin (-0.01,-0.06,-0.13) as logged 17:38: the quad moves with it.
        auto fo = place_screen_fixed(ScreenModel{}, {-0.01f, -0.06f, -0.13f});
        check(near(fo.center.z, -2.13f) && near(fo.center.y, -0.06f), "fixed quad: centred on the standing origin");
        auto foh = hit_screen(fo, {-0.01f, -0.06f, -0.13f}, {0, 0, -1});
        check(foh && near(foh->u, 0.5f) && near(foh->v, 0.5f), "fixed quad: forward ray from the standing origin hits centre");
        // Offset = inverse of the recentred facing: head turned 90 deg left (yaw +90) -> offset yaw -90, quad at -X.
        auto fr = place_screen_fixed(ScreenModel{}, {}, yaw_quat(-90));
        check(near(fr.center.x, -2.f) && near(fr.normal.x, 1.f), "fixed quad: rotation offset turns it (inverse facing)");
        // Run 2026-12-03 01:07:34 pause menu: offset (0,-0.305,0,0.952), head forward (-0.57,0.09,-0.82). Looking straight
        // at the quad from the head must hit near the centre (old model: u -1.15 .. -4.3, no cursor).
        {
            ScreenModel pm; pm.distance = 3.2f; pm.width = 1.9f; pm.aspect = 2560.f / 1351.f; pm.offset_right = 0.06f;
            auto pq = place_screen_fixed(pm, {0, 0, 0}, Quat{0, -0.305f, 0, 0.952f});
            auto ph = hit_screen(pq, {0, 0, 0}, normalize(Vec3{-0.57f, 0.f, -0.82f}));
            check(ph && std::fabs(ph->u - 0.5f) < 0.05f && std::fabs(ph->v - 0.5f) < 0.05f, "pause menu run 01:07: head-forward ray hits the quad centre");
        }
        // Gameplay UI mapping: 2560x1440 UI target, 1920x1080 client (top-left 1:1).
        auto g = uv_to_ui_client(0.375f, 0.375f, 2560, 1440, 1920, 1080, true);
        check(g.inside && g.x == 960 && g.y == 540, "ui mismatch: uv 0.375 -> client centre 960,540");
        g = uv_to_ui_client(0.5f, 0.5f, 2560, 1440, 1920, 1080, true);
        check(g.inside && g.x == 1280 && g.y == 720, "ui mismatch: quad centre -> client 1280,720");
        g = uv_to_ui_client(0.9f, 0.5f, 2560, 1440, 1920, 1080, true);
        check(!g.inside && g.x == 1919, "ui mismatch: right of the drawn part -> outside, clamped");
        g = uv_to_ui_client(0.5f, 0.5f, 2560, 1440, 2560, 1440, true);
        check(g.inside && g.x == 1280 && g.y == 720, "ui matched sizes: centre -> centre");
        g = uv_to_ui_client(1.f, 1.f, 2560, 1440, 2560, 1440, true);
        check(!g.inside, "ui matched sizes: far corner is just outside (x == cw)");
        g = uv_to_ui_client(0.5f, 0.5f, 2560, 1440, 1920, 1080, false);
        check(g.inside && g.x == 960 && g.y == 540, "ui stretched: centre -> client centre");
        float tu = 0.6f, tv = 0.4f;
        trim_uv(tu, tv, 0, 0, 1);
        check(near(tu, 0.6f) && near(tv, 0.4f), "trim 0/0/1 is identity");
        trim_uv(tu, tv, 0.01f, -0.02f, 0.5f);
        check(near(tu, 0.56f) && near(tv, 0.43f), "trim scales about the centre then offsets");
    }

    // Head yawed 90 deg left (+Y rotation turns -Z toward -X): screen follows yaw.
    s = place_screen(head, yaw_quat(90), m);
    check(s && near(s->center.x, -2.f) && near(s->center.z, 0.f), "yaw 90: screen moves to -X");
    h = hit_screen(*s, head, forward_of(yaw_quat(90)));
    check(h && near(h->u, 0.5f) && near(h->v, 0.5f), "yaw 90: forward ray still hits centre");

    // Head pitched up 30 deg: screen does NOT follow pitch, stays at head height.
    s = place_screen(head, mul(yaw_quat(0), pitch_quat(30)), m);
    check(s && near(s->center.y, 1.6f) && near(s->center.z, -2.f), "pitch 30: screen stays level at head height");

    // Controller offset to the right, pointing straight ahead: hits right of centre.
    s = place_screen(head, Quat{}, m);
    h = hit_screen(*s, Vec3{0.3f, 1.4f, -0.3f}, {0, 0, -1});
    check(h && near(h->u, 0.5f + 0.3f / 2.f) && h->v > 0.5f, "controller 30 cm right, 20 cm low, pointing ahead");

    // Calibration: synthesize corner pointing for a known screen (1.6 m wide, 0.9 m high, 0.1 m right, 0.2 m low
    // at 2 m), from a head yawed 40 deg and a controller 30 cm right/40 cm low, then fit it back.
    {
        ScreenModel truth; truth.distance = 2.f; truth.width = 1.6f; truth.aspect = 1.6f / 0.9f; truth.offset_right = 0.1f; truth.offset_up = -0.2f;
        Quat hq = yaw_quat(40);
        auto ts = place_screen(head, hq, truth);
        Vec3 ctrl = head + ts->right * 0.3f + Vec3{0, -0.4f, 0};
        Vec3 corners[4] = {
            ts->center - ts->right * (ts->width / 2) + ts->up * (ts->height / 2),
            ts->center + ts->right * (ts->width / 2) + ts->up * (ts->height / 2),
            ts->center + ts->right * (ts->width / 2) - ts->up * (ts->height / 2),
            ts->center - ts->right * (ts->width / 2) - ts->up * (ts->height / 2)};
        Local2 l[4];
        bool all = true;
        for (int k = 0; k < 4; ++k) { l[k] = ray_on_plane_local(head, hq, ctrl, normalize(corners[k] - ctrl), 2.f); all = all && l[k].ok; }
        check(all, "calibration: four corner rays hit the plane");
        ScreenModel fit = fit_screen(l, 2.f);
        check(near(fit.width, 1.6f) && near(fit.aspect, 1.6f / 0.9f, 1e-2f) && near(fit.offset_right, 0.1f) && near(fit.offset_up, -0.2f),
              "calibration: fitted screen matches the true one");
        auto fs = place_screen(head, hq, fit);
        auto fh = hit_screen(*fs, ctrl, normalize(ts->center - ctrl));
        check(fh && near(fh->u, 0.5f) && near(fh->v, 0.5f), "calibration: pointing at the true centre hits (0.5, 0.5)");
    }

    // Hysteresis.
    Hysteresis tr;
    int a = tr.update(0.5f), b = tr.update(0.7f), c = tr.update(0.5f), d = tr.update(0.3f);
    check(a == 0 && b == 1 && c == 0 && d == -1, "trigger hysteresis press/hold/release");

    // Pinned screen (menu-laser thread, 2026-11-27): a screen placed from the activation pose stays put when the
    // head turns later; a head-yaw model would move the hit.
    {
        auto pinned = place_screen(head, Quat{}, m);
        auto turned = place_screen(head, yaw_quat(40), m);
        Vec3 o{0.2f, 1.3f, -0.3f};
        Vec3 dir = normalize(Vec3{-0.05f, 0.1f, -1.f});
        auto h1 = hit_screen(*pinned, o, dir);
        check(h1 && h1->on_screen, "pinned screen: controller ray hits");
        auto h2 = hit_screen(*turned, o, dir);
        check(!h2 || !near(h2->u, h1->u, 0.05f), "head-yaw model would move the hit (why pinning matters)");
        auto hc = hit_screen(*pinned, head, {0, 0, -1});
        auto pc = uv_to_pixel(hc->u, hc->v, 2560, 1440);
        check(std::labs(pc.x - 1280) <= 1 && std::labs(pc.y - 720) <= 1, "ray to centre -> pixel 1280,720");
        auto p0 = uv_to_pixel(0, 0, 2560, 1440), p1 = uv_to_pixel(1, 1, 2560, 1440), p2 = uv_to_pixel(1.5f, -1, 2560, 1440);
        check(p0.x == 0 && p0.y == 0 && p1.x == 2559 && p1.y == 1439, "uv corners -> pixel corners");
        check(p2.x == 2559 && p2.y == 0, "uv outside 0..1 clamped");
    }
    // SendInput absolute coordinates over a 2560-wide monitor (DPI-aware pixels).
    check(abs_coord(0, 0, 2560) == 0 && abs_coord(2559, 0, 2560) == 65535, "abs coord edges");
    check(std::labs(abs_coord(1280, 0, 2560) - 32781) <= 1, "abs coord centre");
    check(abs_coord(-5, 0, 2560) == 0, "abs coord clamped");
    {
        Smoother sm;
        sm.alpha = 0.5f;
        sm.update(0.2f, 0.2f);
        check(near(sm.u, 0.2f), "smoother: first sample raw");
        sm.update(0.4f, 0.2f);
        check(near(sm.u, 0.3f), "smoother: half way with alpha 0.5");
        for (int k = 0; k < 40; ++k) sm.update(0.4f, 0.2f);
        check(near(sm.u, 0.4f), "smoother converges");
        sm.reset();
        sm.update(0.9f, 0.9f);
        check(near(sm.u, 0.9f), "smoother: reset takes next sample raw");
        Smoother raw;
        raw.alpha = 1.f;
        raw.update(0, 0);
        raw.update(1, 1);
        check(near(raw.u, 1.f), "smoother alpha 1 = raw");
    }
    check(!exceeds_deadzone(100, 100, 100, 100, 1) && exceeds_deadzone(101, 100, 100, 100, 1), "deadzone 1 px");
    check(!exceeds_deadzone(102, 100, 100, 100, 3) && exceeds_deadzone(100, 97, 100, 100, 3), "deadzone 3 px");
    {
        MouseGuard g;
        check(!g.real_mouse_moved(false, 500, 500, -100000, -100000, 0, 500), "guard: nothing sent yet = no pause");
        check(!g.real_mouse_moved(true, 101, 99, 100, 100, 10, 500) && !g.paused(10), "guard: rounding (<=2 px) is not the real mouse");
        check(g.real_mouse_moved(true, 140, 100, 100, 100, 20, 500) && g.paused(400), "guard: real mouse pauses");
        check(!g.paused(521), "guard: pause ends after 500 ms");
    }

    // preLoad warning screen (menu-laser thread, 2026-11-27): ui_disclaimer_C button geometry logged in run
    // logs\2026-11-27_02-52-38 (flat mode, viewport 2560x1440): button_quit top-left 880,1022 size 267x85,
    // button_play (Proceed) top-left 1413,1022 size 267x85. A controller ray aimed at Proceed's centre on the
    // 2D screen (default model) must map to a pixel inside Proceed and outside Quit. Paper check only: it
    // assumes UEVR's 2D screen shows the 2560x1440 viewport 1:1, which the 02:45 quit (a click at Proceed's
    // flat position quit the game in 2D mode) contradicts; so preLoad 2D stays off whatever this says.
    {
        const int W = 2560, H = 1440;
        auto inside = [](Pixel p, long x, long y, long w, long h) { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; };
        Vec3 head{0, 1.6f, 0};
        auto s = place_screen(head, Quat{}, ScreenModel{});
        Vec3 o{0.25f, 1.2f, -0.35f};  // right controller, low and ahead
        for (auto [bx, label] : {std::pair{1413.f, "Proceed"}, std::pair{880.f, "Quit"}}) {
            float u = (bx + 133.5f) / W, v = (1022.f + 42.5f) / H;
            Vec3 target = s->center + s->right * ((u - 0.5f) * s->width) + s->up * ((0.5f - v) * s->height);
            auto h = hit_screen(*s, o, normalize(target - o));
            Pixel p = h ? uv_to_pixel(h->u, h->v, W, H) : Pixel{-1, -1};
            bool proceed = inside(p, 1413, 1022, 267, 85), quit = inside(p, 880, 1022, 267, 85);
            bool want_proceed = label[0] == 'P';
            check(h && h->on_screen && proceed == want_proceed && quit == !want_proceed,
                  want_proceed ? "preLoad: aiming at Proceed maps to Proceed, not Quit" : "preLoad: aiming at Quit maps to Quit");
        }
    }

    std::printf("%s (%d failed)\n", fails ? "FAILED" : "ALL PASS", fails);
    return fails ? 1 : 0;
}
