// body.hpp, radial.hpp, gestures.hpp checks (no UEVR). Poses are synthetic recordings at 90 Hz.
#include <cmath>
#include <cstdio>
#include <vector>

#include "body.hpp"
#include "gestures.hpp"
#include "radial.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b, float e = 0.5f) { return std::fabs(a - b) <= e; }

using grab::V;
static const double kDt = 1000.0 / 90;

int main() {
    // ---- body: head-only follow (same as the flashlight holster) ----
    {
        body::Body b;
        V head{0, 0, 170};
        body::Frame f = b.update(0.011f, head, 0, 0, 0, false, {}, {});
        CHECK(near(f.yaw, 0) && near(f.hip.z, 115));
        // look 30 deg right, head pitched down (looking at the holster): inside the cone, no settling -> body stays
        f = b.update(1.f, head, -50, 30, 0, false, {}, {});
        CHECK(near(f.yaw, 0));
        // look 80 deg right: body follows to 80 - 45 = 35
        f = b.update(0.011f, head, -50, 80, 0, false, {}, {});
        CHECK(near(f.yaw, 35));
        // head level for 1 s at 0.5/s: half way from 35 to 80
        f = b.update(1.f, head, 0, 80, 0, false, {}, {});
        CHECK(near(f.yaw, 57.5f));
        // stick turn: pawn turns 90 with the head, body keeps its offset to the pawn
        f = b.update(0.f, head, 0, 170, 90, false, {}, {});
        CHECK(near(f.yaw, 147.5f));
        // wrap at +-180
        body::Body w;
        f = w.update(0.f, head, -50, 170, 0, false, {}, {});
        f = w.update(0.f, head, -50, -170, 0, false, {}, {});
        CHECK(near(f.yaw, 170));   // 20 deg turn through 180, inside the cone
    }
    // ---- body: hands pull the yaw (option B), hands behind ignored ----
    {
        body::Body b;
        b.s.hands_weight = 0.5f;
        V head{0, 0, 170};
        V l{40, 30, 120}, r{40, 50, 120};   // hands 40 cm ahead, 40 cm right: 45 deg right of the head
        body::Frame f = b.update(0.f, head, -50, 0, 0, true, l, r);
        CHECK(near(f.yaw, 22.5f));
        body::Body c;
        c.s.hands_weight = 0.5f;
        V bl{-30, 5, 150}, br{-30, -5, 150};   // reaching back over the shoulder
        f = c.update(0.f, head, -50, 0, 0, true, bl, br);
        CHECK(near(f.yaw, 0));
        body::Body d;
        d.s.hands_weight = 1.f;
        V cl{5, 0, 120}, cr{5, 2, 120};   // hands under the chin: too close to tell a direction
        f = d.update(0.f, head, -50, 0, 0, true, cl, cr);
        CHECK(near(f.yaw, 0));
    }
    // ---- body: calibration ----
    {
        body::Body b;
        CHECK(near(b.hip_drop(), 55));
        b.calibrate(30, 0);             // implausible: ignored
        CHECK(!b.calibrated);
        b.calibrate(165 + 1000, 1000);  // standing head 165 cm above the floor
        CHECK(b.calibrated && near(b.hip_drop(), 165 * 0.34f, 0.1f));
        body::Frame f = b.update(0.f, {0, 0, 1100}, 0, 0, 0, false, {}, {});
        CHECK(near(f.hip.z, 1100 - 56.1f, 0.1f));
    }
    // ---- frame and zones ----
    {
        body::Frame f;
        f.hip = {100, 0, 100};
        f.yaw = 90;   // facing +Y
        V w = f.world({10, 5, -2});
        CHECK(near(w.x, 95) && near(w.y, 10) && near(w.z, 98));
        V l = f.local(w);
        CHECK(near(l.x, 10) && near(l.y, 5) && near(l.z, -2));
        std::vector<body::Zone> z = {{"left hip", {0, -20, 0}, 15}, {"right hip", {0, 20, 0}, 15}, {"back", {-15, 15, 45}, 20}};
        body::Frame g;
        g.hip = {0, 0, 100};
        CHECK(body::pick_zone(g, z, {0, 0, 100}, -1) == -1);
        CHECK(body::pick_zone(g, z, {2, -22, 101}, -1) == 0);
        CHECK(body::pick_zone(g, z, {0, 18, 100}, -1) == 1);
        // edge hysteresis: 16 cm off the left hip centre -> out when not picked, still in when it was
        CHECK(body::pick_zone(g, z, {0, -36, 100}, -1) == -1);
        CHECK(body::pick_zone(g, z, {0, -36, 100}, 0) == 0);
        // overlapping zones: nearest wins
        std::vector<body::Zone> o = {{"a", {0, 0, 0}, 30}, {"b", {10, 0, 0}, 30}};
        CHECK(body::pick_zone(g, o, {8, 0, 100}, -1) == 1);
        CHECK(body::pick_zone(g, o, {8, 0, 100}, 0) == 1);   // hysteresis widens, it doesn't prefer
    }
    // ---- radial ----
    {
        radial::Radial r;
        CHECK(r.update(0, 0.2f, 4) == -1);   // deadzone
        CHECK(r.update(0, 1, 4) == 0);       // up
        CHECK(r.update(1, 0, 4) == 1);       // right
        CHECK(r.update(0, -1, 4) == 2);      // down
        CHECK(r.update(-1, 0, 4) == 3);      // left
        // hysteresis: from 3 (left, 270) to 320 deg: 50 deg off 3's centre, past 45 + 8 -> no; 317 stays 3
        r.update(-1, 0, 4);
        float a = 317 * 0.0174533f;
        CHECK(r.update(std::sin(a), std::cos(a), 4) == 3);
        a = 330 * 0.0174533f;
        CHECK(r.update(std::sin(a), std::cos(a), 4) == 0);
        // fresh pick at 317 deg is option 0 (boundary at 315)
        radial::Radial f;
        a = 317 * 0.0174533f;
        CHECK(f.update(std::sin(a), std::cos(a), 4) == 0);
        // option count shrinks under the selection
        radial::Radial s;
        CHECK(s.update(-1, 0, 8) == 6);
        CHECK(s.update(-1, 0, 3) == 2);
        CHECK(s.update(1, 1, 0) == -1);
        float x, y;
        radial::from_hand(5, 0, 10, x, y);
        CHECK(near(x, 0.5f, 1e-4f) && near(y, 0, 1e-4f));
        radial::from_hand(30, 40, 10, x, y);
        CHECK(near(x, 0.6f, 1e-4f) && near(y, 0.8f, 1e-4f));
    }
    // ---- swing ----
    {
        gesture::Swing s;
        double t = 0;
        int hits = 0;
        V p{50, 0, 120};
        for (int i = 0; i < 30; ++i, t += kDt) { p.y += 0.5f; hits += s.update(t, p); }   // 45 cm/s: slow wave
        CHECK(hits == 0);
        for (int i = 0; i < 20; ++i, t += kDt) { p.y += 4.f; hits += s.update(t, p); }    // 360 cm/s swing
        CHECK(hits == 1 && s.dir.y > 0.99f);
        for (int i = 0; i < 30; ++i, t += kDt) { hits += s.update(t, p); }                // stop
        for (int i = 0; i < 20; ++i, t += kDt) { p.y -= 4.f; hits += s.update(t, p); }    // backswing = second hit
        CHECK(hits == 2 && s.dir.y < -0.99f);
        // fast back-and-forth without slowing down below rearm: one hit
        gesture::Swing c;
        int h2 = 0;
        V q{50, 0, 120};
        for (int i = 0; i < 60; ++i, t += kDt) { q.y += 4.f; h2 += c.update(t, q); }
        CHECK(h2 == 1);
    }
    // ---- dig ----
    {
        gesture::Dig d;
        double t = 0;
        int digs = 0;
        V p{40, 10, 100};
        for (int i = 0; i < 20; ++i, t += kDt) { p.z -= 1.5f; digs += d.update(t, p); }   // 30 cm down at 135 cm/s
        for (int i = 0; i < 10; ++i, t += kDt) { digs += d.update(t, p); }               // hold at the bottom
        for (int i = 0; i < 15; ++i, t += kDt) { p.z += 1.f; digs += d.update(t, p); }    // 15 cm up
        CHECK(digs == 1);
        // too shallow: 10 cm down, back up: nothing
        for (int i = 0; i < 10; ++i, t += kDt) { p.z -= 1.f; digs += d.update(t, p); }
        for (int i = 0; i < 15; ++i, t += kDt) { p.z += 1.f; digs += d.update(t, p); }
        CHECK(digs == 1);
        // slow lowering (hand drifting down at 20 cm/s): never starts
        for (int i = 0; i < 150; ++i, t += kDt) { p.z -= 0.22f; digs += d.update(t, p); }
        for (int i = 0; i < 15; ++i, t += kDt) { p.z += 1.f; digs += d.update(t, p); }
        CHECK(digs == 1);
        // too slow overall: down then 2 s pause then up -> timed out
        for (int i = 0; i < 20; ++i, t += kDt) { p.z -= 1.5f; digs += d.update(t, p); }
        for (int i = 0; i < 180; ++i, t += kDt) { digs += d.update(t, p); }
        for (int i = 0; i < 15; ++i, t += kDt) { p.z += 1.f; digs += d.update(t, p); }
        CHECK(digs == 1);
    }
    // ---- scrub ----
    {
        gesture::Scrub s;
        double t = 0;
        bool on = false;
        V p{40, 0, 90};
        for (int i = 0; i < 20; ++i, t += kDt) { p.y += 0.5f; on |= s.update(t, p); }   // one long stroke
        CHECK(!on);
        int first_on = -1;
        for (int k = 0; k < 6; ++k)   // 6 strokes of 10 cm, each ~110 ms
            for (int i = 0; i < 10; ++i, t += kDt) {
                p.y += (k % 2 ? 1.f : -1.f);
                if (s.update(t, p) && first_on < 0) first_on = k;
            }
        CHECK(first_on == 2);   // 3rd reversal
        for (int i = 0; i < 120; ++i, t += kDt) on = s.update(t, p);   // stop for 1.3 s
        CHECK(!on);
        // jitter (1 cm back and forth) is not scrubbing
        gesture::Scrub j;
        on = false;
        for (int i = 0; i < 200; ++i, t += kDt) on |= j.update(t, {40, (i % 2) * 1.f, 90});
        CHECK(!on);
    }
    // ---- near head (lift to the eye / mouth) ----
    {
        gesture::NearHead e;
        grab::M rot = grab::from_rot({0, 90, 0});   // facing +Y: eye point at (0, 8, 170)
        V head{0, 0, 170};
        double t = 0;
        CHECK(e.update(t, head, rot, {0, 40, 150}) == 0);
        int ev = 0;
        for (int i = 0; i < 18; ++i, t += kDt) ev += e.update(t, head, rot, {0, 15, 168});   // 7 cm from the eye point, 200 ms
        CHECK(ev == 0 && !e.near);
        for (int i = 0; i < 10; ++i, t += kDt) ev += e.update(t, head, rot, {0, 15, 168});
        CHECK(ev == 1 && e.near);
        CHECK(e.update(t, head, rot, {0, 22, 170}) == 0);   // 14 cm: inside the exit radius (15.6)
        CHECK(e.update(t, head, rot, {0, 30, 170}) == -1 && !e.near);
        // a pass through the zone shorter than hold_ms does nothing
        gesture::NearHead m;
        m.s.off = {8, 0, -10};
        ev = 0;
        for (int i = 0; i < 10; ++i, t += kDt) ev += m.update(t, head, rot, {0, 8, 160});
        for (int i = 0; i < 10; ++i, t += kDt) ev += m.update(t, head, rot, {0, 60, 160});
        for (int i = 0; i < 10; ++i, t += kDt) ev += m.update(t, head, rot, {0, 8, 160});
        CHECK(ev == 0);
    }
    std::printf("groundwork_test: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
