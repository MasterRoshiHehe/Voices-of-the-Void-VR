// Offline test for grab.hpp (hand pickup + Alyx pull state machine and math).
#include "grab.hpp"
#include "broom.hpp"
#include "shoulder.hpp"
#include <cstdio>
#include <cstdlib>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

using namespace grab;

static bool near_eq(float a, float b, float e = 0.05f) { return std::fabs(a - b) <= e; }

struct Run {
    Machine m;
    double t = 0;
    int downs = 0, ups = 0;
    bool e_held = false;
    Out last;
    Out tick(In in, double dt = 11) {
        t += dt; in.t = t;
        last = m.step(in);
        if (last.e_down) { ++downs; CHECK(!e_held); e_held = true; }
        if (last.e_up) { ++ups; CHECK(e_held); e_held = false; }
        return last;
    }
};

int main() {
    // rotator <-> matrix round trip, UE conventions
    {
        const Rot rs[] = {{0, 0, 0}, {30, 45, 10}, {-60, 170, -80}, {10, -120, 175}, {89, 20, 0}};
        for (auto r : rs) {
            const Rot b = to_rot(from_rot(r));
            CHECK(angle_between(from_rot(r), from_rot(b)) < 0.05f);
        }
        const M yaw90 = from_rot({0, 90, 0});
        CHECK(near_eq(yaw90.x.y, 1) && near_eq(yaw90.x.x, 0));            // forward turns to +Y
        const M pitch90 = from_rot({90, 0, 0});
        CHECK(near_eq(pitch90.x.z, 1));                                    // positive pitch looks up
        const M roll90 = from_rot({0, 0, 90});
        CHECK(near_eq(roll90.y.z, -1));                                    // UE roll: Y axis goes down (matches FRotationMatrix)
        // relative rotation: obj = hand * rel, after the hand turns the prop turns with it
        const M hand = from_rot({10, 20, 30}), obj = from_rot({-5, 100, 0});
        const M rel = mtm(hand, obj);
        CHECK(angle_between(mm(hand, rel), obj) < 0.05f);
        const M hand2 = from_rot({40, 20, 30});
        CHECK(near_eq(angle_between(mm(hand2, rel), obj), angle_between(hand2, hand), 0.1f));
    }
    // geometry helpers
    {
        CHECK(near_eq(box_dist({0, 0, 0}, {0, 0, 0}, {5, 5, 5}), 0));
        CHECK(near_eq(box_dist({10, 0, 0}, {0, 0, 0}, {5, 5, 5}), 5));
        CHECK(near_eq(box_dist({8, 9, 0}, {0, 0, 0}, {5, 5, 5}), 5));
        CHECK(near_eq(mid_extent({3, 12, 3}), 3));
        CHECK(near_eq(mid_extent({20, 1, 30}), 20));
        Machine m;
        CHECK(near_eq(m.curl_for(1), m.s.curl_small));
        CHECK(near_eq(m.curl_for(50), m.s.curl_large));
        CHECK(m.curl_for(5) < m.s.curl_small && m.curl_for(5) > m.s.curl_large);
        CHECK(m.hold_len(0) >= 1);
    }
    // near pick-up: press at a prop -> mask, aim, tap E, game grabs -> hold; release -> E tap (drop) -> idle
    {
        Run r;
        In in; in.grip = true; in.at_palm = true;
        Out o = r.tick(in);
        CHECK(o.mask); CHECK(r.m.state() == St::Tap); CHECK(!o.e_down);
        in.at_palm = false;
        o = r.tick(in); CHECK(o.e_down && o.aim && o.mask);
        for (int i = 0; i < 20; ++i) r.tick(in);
        CHECK(r.downs == 1 && r.ups == 1);
        CHECK(r.m.state() == St::Wait);
        in.grabbing = true;
        o = r.tick(in); CHECK(r.m.state() == St::Hold && o.hold_begin && o.hold && o.pose == Pose::Grab && o.mask);
        o = r.tick(in); CHECK(o.hold && !o.hold_begin);
        in.grip = false;
        o = r.tick(in); CHECK(r.m.state() == St::Drop && o.e_down);
        for (int i = 0; i < 10; ++i) r.tick(in);
        CHECK(r.downs == 2 && r.ups == 2 && !r.e_held);
        CHECK(r.m.state() == St::Idle);
    }
    // near press but the game doesn't carry it (collected / used): masked until release, no extra E
    {
        Run r; In in; in.grip = true; in.at_palm = true;
        for (int i = 0; i < 60; ++i) { r.tick(in); in.at_palm = false; }
        CHECK(r.m.state() == St::Masked); CHECK(r.downs == 1 && r.ups == 1);
        CHECK(r.last.mask);
        in.grip = false; r.tick(in); CHECK(r.m.state() == St::Idle); CHECK(!r.last.mask);
    }
    // anything else is the game's E: never masked, the mapper sees the grip
    {
        Run r; In in; in.grip = true;
        Out o = r.tick(in); CHECK(!o.mask && r.m.state() == St::Pass);
        for (int i = 0; i < 5; ++i) { o = r.tick(in); CHECK(!o.mask); }
        in.grip = false; r.tick(in); CHECK(r.m.state() == St::Idle);
        CHECK(r.downs == 0);
    }
    // grip layer, keypad finger, already carrying, off: plain E
    {
        In base; base.grip = true; base.at_palm = true;
        In a = base; a.layer = true;
        In b = base; b.other_mask = true;
        In c = base; c.grabbing = true;
        In d = base; d.blocked = true;
        for (In in : {a, b, c, d}) { Run r; Out o = r.tick(in); CHECK(!o.mask && r.m.state() == St::Pass); }
        Run r; r.m.s.on = false; Out o = r.tick(base); CHECK(!o.mask && r.m.state() == St::Pass);
    }
    // far prop: armed (no E), released without a flick -> nothing sent
    {
        Run r; In in; in.grip = true; in.at_ray = true;
        Out o = r.tick(in); CHECK(r.m.state() == St::Armed && o.mask && o.haptic > 0);
        in.at_ray = false;
        for (int i = 0; i < 30; ++i) { o = r.tick(in); CHECK(o.aim && o.mask); }
        in.grip = false; r.tick(in); CHECK(r.m.state() == St::Idle && r.downs == 0);
    }
    // flick right after the press is ignored (arm_ms), a later one pulls; flight eases to 1; caught -> hold
    {
        Run r; In in; in.grip = true; in.at_ray = true;
        r.tick(in); in.at_ray = false;
        in.turn_dps = 1000; r.tick(in); CHECK(r.m.state() == St::Armed);
        in.turn_dps = 0; for (int i = 0; i < 15; ++i) r.tick(in);
        in.turn_dps = 400; Out o = r.tick(in); CHECK(r.m.state() == St::Tap && o.e_down && o.aim);
        in.turn_dps = 0;
        for (int i = 0; i < 20; ++i) r.tick(in);
        CHECK(r.m.state() == St::Wait && r.ups == 1);
        in.grabbing = true;
        o = r.tick(in); CHECK(r.m.state() == St::Pull && o.pull == 0);
        float last = 0;
        for (int i = 0; i < 80 && r.m.state() == St::Pull; ++i) {
            o = r.tick(in);
            if (r.m.state() == St::Pull) { CHECK(o.pull >= last && o.pull <= 1); CHECK(o.pose == Pose::Open); last = o.pull; }
        }
        CHECK(r.m.state() == St::Hold); CHECK(r.last.hold_begin);
        in.grip = false; for (int i = 0; i < 10; ++i) r.tick(in);
        CHECK(r.m.state() == St::Idle && r.downs == 2 && r.ups == 2);
    }
    // pull towards you also pulls; the hand opens in flight (Alyx flick): the flight still completes, then the
    // grip catches it within catch_ms; not caught -> dropped at the hand (E)
    for (int caught = 0; caught < 2; ++caught) {
        Run r; In in; in.grip = true; in.at_ray = true;
        r.tick(in); in.at_ray = false;
        for (int i = 0; i < 15; ++i) r.tick(in);
        in.close_cms = 200; r.tick(in); in.close_cms = 0;
        CHECK(r.m.state() == St::Tap);
        for (int i = 0; i < 20; ++i) r.tick(in);
        in.grabbing = true; r.tick(in); CHECK(r.m.state() == St::Pull);
        r.tick(in);
        in.grip = false; Out o = r.tick(in); CHECK(r.m.state() == St::Pull && !o.e_down && !o.mask && o.pull > 0);
        for (int i = 0; i < 60 && r.m.state() == St::Pull; ++i) r.tick(in);
        CHECK(r.m.state() == St::Catch && r.last.pull == 1 && r.last.pose == Pose::Open);
        if (caught) {
            r.tick(in); in.grip = true; o = r.tick(in);
            CHECK(r.m.state() == St::Hold && o.hold_begin && o.mask);
        } else {
            for (int i = 0; i < 60 && r.m.state() == St::Catch; ++i) r.tick(in);
            CHECK(r.m.state() == St::Drop);
            for (int i = 0; i < 10; ++i) r.tick(in);
            CHECK(r.m.state() == St::Idle && !r.e_held && r.downs == 2);
        }
    }
    // no floating carry: the game carries something the hand didn't take
    {
        // far (plain E from afar, e.g. a short grip on the ATV): dropped at once, then at most every 300 ms
        Run r; In in; in.grabbing = true;
        Out o = r.tick(in); CHECK(o.drop_now);
        int drops = 0;
        for (int i = 0; i < 20; ++i) { o = r.tick(in); if (o.drop_now) ++drops; }
        CHECK(drops == 0 && r.m.state() == St::Idle);
        // right after our own drop tap the game gets 250 ms to let go before we drop again
        {
            Run q; In a; a.grip = true; a.at_palm = true;
            q.tick(a); a.at_palm = false;
            for (int i = 0; i < 20; ++i) q.tick(a);
            a.grabbing = true; q.tick(a); CHECK(q.m.state() == St::Hold);
            a.grip = false; for (int i = 0; i < 8; ++i) q.tick(a);
            CHECK(q.m.state() == St::Idle);
            o = q.tick(a); CHECK(!o.drop_now);
        }
        // grip layer held (Pass): left alone until the grip is let go
        Run p; In g; g.grip = true; g.layer = true; p.tick(g); CHECK(p.m.state() == St::Pass);
        g.grabbing = true; for (int i = 0; i < 40; ++i) { o = p.tick(g); CHECK(!o.drop_now); }
        // allowed with far_carry
        Run f; f.m.s.far_carry = true; In h; h.grabbing = true;
        for (int i = 0; i < 40; ++i) { o = f.tick(h); CHECK(!o.drop_now); }
        // heavy drag at the hand stays the game's, from afar it is dropped
        Run k; In hv; hv.grabbing = true; hv.heavy = true; hv.foreign_near = true;
        for (int i = 0; i < 40; ++i) { o = k.tick(hv); CHECK(!o.drop_now); }
        hv.foreign_near = false; drops = 0;
        for (int i = 0; i < 40; ++i) { o = k.tick(hv); if (o.drop_now) ++drops; }
        CHECK(drops >= 1);
        // started at the gripping hand while ours was masked (game took it late): into the hand
        Run m; In n; n.grip = true; n.at_palm = true;
        for (int i = 0; i < 60; ++i) { m.tick(n); n.at_palm = false; }
        CHECK(m.m.state() == St::Masked);
        n.grabbing = true; n.foreign_near = true; o = m.tick(n);
        CHECK(m.m.state() == St::Hold && o.hold_begin && o.mask && !o.drop_now);
    }
    // pull off: far prop does nothing (no old floating carry) unless far_carry
    {
        Run r; r.m.s.pull = false; In in; in.grip = true; in.at_ray = true;
        Out o = r.tick(in); CHECK(r.m.state() == St::Masked && o.mask);
        Run q; q.m.s.pull = false; q.m.s.far_carry = true;
        o = q.tick(in); CHECK(q.m.state() == St::Pass && !o.mask);
    }
    // grip with nothing at the palm: the game's E only when its look hit is within touch reach (no far use)
    {
        Run r; In in; in.grip = true; in.use_d = 150;
        Out o = r.tick(in); CHECK(r.m.state() == St::Masked && o.mask && !o.e_down);
        Run q; in.use_d = 12; o = q.tick(in); CHECK(q.m.state() == St::Pass && !o.mask);
        Run n; in.use_d = -1; o = n.tick(in); CHECK(n.m.state() == St::Pass);
        Run f; f.m.s.far_use = true; in.use_d = 150; o = f.tick(in); CHECK(f.m.state() == St::Pass && !o.mask);
        // closed sliding door as the E target: kept back even within touch reach (only its handle opens it)
        Run h; in.use_d = 12; in.handle_only = "door_2"; o = h.tick(in); CHECK(h.m.state() == St::Masked && o.mask && !o.e_down);
        Run hp; in.at_palm = true; o = hp.tick(in); CHECK(hp.m.state() == St::Tap);   // a prop at the palm still wins
        in.at_palm = false; in.handle_only.clear();
    }
    // abort mid-tap releases E
    {
        Run r; In in; in.grip = true; in.at_palm = true;
        r.tick(in); in.at_palm = false; r.tick(in); CHECK(r.e_held);
        in.abort = true; Out o = r.tick(in); CHECK(o.e_up && !r.e_held && r.m.state() == St::Masked);
    }
    // the game drops it (throw with the trigger, B, inventory): masked until the grip is let go, no E
    {
        Run r; In in; in.grip = true; in.at_palm = true;
        r.tick(in); in.at_palm = false;
        for (int i = 0; i < 20; ++i) r.tick(in);
        in.grabbing = true; r.tick(in); CHECK(r.m.state() == St::Hold);
        in.grabbing = false; r.tick(in); CHECK(r.m.state() == St::Masked && r.last.mask);
        in.grip = false; r.tick(in); CHECK(r.m.state() == St::Idle && r.downs == 1);
    }
    // a target that vanishes while armed
    {
        Run r; In in; in.grip = true; in.at_ray = true;
        r.tick(in); in.at_ray = false; in.target_ok = false; r.tick(in);
        CHECK(r.m.state() == St::Masked);
    }
    // grip spots: suitcase-like bounds (25 wide in X, 15 deep in Y, 40 tall in Z, mesh origin at the bottom)
    {
        for (int mir : {1, -1}) {
            const HandleGrip g = handle_grip({-12.5f, -7.5f, 0}, {12.5f, 7.5f, 40}, {1, 1, 1}, 2, mir, M{});
            CHECK(near_eq(g.spot.x, 0) && near_eq(g.spot.y, 0) && near_eq(g.spot.z, 38));
            CHECK(near_eq(len(g.rel.x), 1) && near_eq(len(g.rel.y), 1) && near_eq(len(g.rel.z), 1));
            CHECK(near_eq(dot(cross(g.rel.x, g.rel.y), g.rel.z), 1));                 // a proper rotation
            CHECK(near_eq(std::fabs(dot(mv(g.rel, {1, 0, 0}), bar_axis(mir))), 1));   // bar (prop X) along the grip
            const V body = mv(g.rel, {0, 0, -1});                                      // body below the bar
            CHECK(near_eq(body.z, -1));                                                // upright under a palm-down hand
        }
        // deeper than wide: the bar follows the longer horizontal side (Y)
        const HandleGrip g2 = handle_grip({-5, -20, -10}, {5, 20, 10}, {2, 1, 1}, 2, 1, M{});
        CHECK(near_eq(std::fabs(dot(mv(g2.rel, {0, 1, 0}), bar_axis(1))), 1));
        CHECK(near_eq(g2.spot.z, 8));
        // of the two ways round, the one nearer the current rotation
        const HandleGrip a = handle_grip({-12.5f, -7.5f, 0}, {12.5f, 7.5f, 40}, {1, 1, 1}, 2, 1, M{});
        const HandleGrip b = handle_grip({-12.5f, -7.5f, 0}, {12.5f, 7.5f, 40}, {1, 1, 1}, 2, 1, mm(a.rel, from_rot({0, 20, 5})));
        CHECK(angle_between(a.rel, b.rel) < 0.1f);
        const M other_z = mm(a.rel, from_rot({0, 180, 0}));   // turned 180 about the hang axis
        const HandleGrip c = handle_grip({-12.5f, -7.5f, 0}, {12.5f, 7.5f, 40}, {1, 1, 1}, 2, 1, other_z);
        CHECK(angle_between(c.rel, other_z) < 0.1f && angle_between(c.rel, a.rel) > 179.f);
        // the hold target puts the grip spot at the hand: spot -> G, centre of mass offset by the turned difference
        const M hand = from_rot({10, 40, -20});
        const V G{100, 50, 20}, com{0, 0, 15};
        const V T = hold_target(G, hand, a.rel, com, a.spot);
        const V spot_w = add(T, mv(mm(hand, a.rel), sub(a.spot, com)));
        CHECK(near_eq(spot_w.x, G.x, 0.01f) && near_eq(spot_w.y, G.y, 0.01f) && near_eq(spot_w.z, G.z, 0.01f));
        CHECK(in_list("prop_a_C, prop_container_suitcase_C", "prop_container_suitcase_C"));
        CHECK(!in_list("prop_container_suitcase_C2", "prop_container_suitcase_C"));
        CHECK(!in_list("prop_container_suitcase_C", "prop_container_suitcase"));
        CHECK(!in_list("", "x") && !in_list("a", ""));
    }
    // palm aim: straight ahead counts, off to the side or behind doesn't, within reach is a hand pick-up
    {
        const V P{0, 0, 0}, n{1, 0, 0}, e{5, 5, 5};
        CHECK(palm_score(P, n, {100, 0, 0}, e, 10, 200, 12) >= -0.01f);
        CHECK(palm_score(P, n, {100, 60, 0}, e, 10, 200, 12) < -0.5f);      // 31 deg off
        CHECK(palm_score(P, n, {-100, 0, 0}, e, 10, 200, 12) < -0.5f);      // behind the palm
        CHECK(palm_score(P, n, {8, 0, 0}, e, 10, 200, 12) < -0.5f);         // within reach
        CHECK(palm_score(P, n, {300, 0, 0}, e, 10, 200, 12) < -0.5f);       // beyond range
        CHECK(palm_score(P, n, {100, 20, 0}, {5, 20, 20}, 10, 200, 12) > -0.5f);   // big object: its size widens the cone
        CHECK(palm_score(P, n, {100, 5, 0}, e, 10, 200, 12) < palm_score(P, n, {100, 15, 0}, e, 10, 200, 12));
    }
    // shoulder backpack: released over a shoulder -> stash (no E); stored -> idle, refused -> the game's drop (E tap)
    {
        auto hold = [](Run& r, In& in) {
            in.grip = true; in.at_palm = true;
            for (int i = 0; i < 20; ++i) { r.tick(in); in.at_palm = false; }
            in.grabbing = true; r.tick(in);
            CHECK(r.m.state() == St::Hold);
        };
        { Run r; In in; hold(r, in);
          in.at_shoulder = true; r.tick(in); CHECK(r.m.state() == St::Hold);   // gripping over the shoulder: still held
          in.grip = false; Out o = r.tick(in);
          CHECK(o.stash && !o.e_down && r.m.state() == St::Stash);
          CHECK(!r.m.stash_done(true, r.t).empty()); CHECK(r.m.state() == St::Idle);
          in.grabbing = false; r.tick(in); CHECK(r.downs == 1 && r.ups == 1 && r.m.state() == St::Idle); }
        { Run r; In in; hold(r, in);
          in.at_shoulder = true; in.grip = false; Out o = r.tick(in); CHECK(o.stash);
          r.m.stash_done(false, r.t); CHECK(r.m.state() == St::Drop);
          o = r.tick(in); CHECK(o.e_down);
          for (int i = 0; i < 10; ++i) r.tick(in);
          CHECK(r.downs == 2 && r.ups == 2 && r.m.state() == St::Idle); }
        { Run r; r.m.s.stash = false; In in; hold(r, in);   // off: a normal drop
          in.at_shoulder = true; in.grip = false; Out o = r.tick(in); CHECK(!o.stash && o.e_down && r.m.state() == St::Drop); }
        { Run r; In in; hold(r, in);   // no answer: falls back to the drop after wait_ms
          in.at_shoulder = true; in.grip = false; r.tick(in); CHECK(r.m.state() == St::Stash);
          for (int i = 0; i < 60; ++i) r.tick(in);
          CHECK(r.downs == 2 && r.ups == 2 && r.m.state() == St::Idle); }
    }
    // two hands: the frame follows the palms; an object captured in it keeps its pose relative to both hands
    {
        const V a{0, -15, 100}, b{0, 15, 100}, f{1, 0, 0};
        const M F = two_frame(a, b, f, f);
        CHECK(near_eq(F.x.y, 1) && near_eq(F.y.x, 1) && near_eq(F.z.z, -1));   // X a->b, Y fingers, Z = X x Y
        const M obj = from_rot({10, 30, 5});
        const V com{20, 0, 105};
        const TwoHold h = two_capture(F, {0, 0, 100}, obj, com);
        M o; V c;
        two_apply(h, F, {0, 0, 100}, o, c);
        CHECK(angle_between(o, obj) < 0.05f && near_eq(c.x, 20) && near_eq(c.z, 105));
        // both hands turn 90 deg left about their middle and move up 10 cm: the object turns and moves with them
        const V a2{15, 0, 110}, b2{-15, 0, 110}, f2{0, 1, 0};
        two_apply(h, two_frame(a2, b2, f2, f2), {0, 0, 110}, o, c);
        CHECK(near_eq(c.x, 0) && near_eq(c.y, 20) && near_eq(c.z, 115));
        CHECK(angle_between(o, mm(from_rot({0, 90, 0}), obj)) < 0.1f);
        // palms facing each other with opposite finger directions (one hand under, one over): still a valid frame
        const M G = two_frame(a, b, {0, 0, 1}, {0, 0, 1});
        CHECK(near_eq(len(G.x), 1) && near_eq(len(G.y), 1) && near_eq(dot(G.x, G.y), 0));
        const M H = two_frame(a, b, {0, 1, 0}, {0, 1, 0});   // fingers along the line between the hands: falls back
        CHECK(near_eq(len(H.y), 1) && near_eq(dot(H.x, H.y), 0));
    }
    // a new hand takes over an idle machine: its first grip down is a press
    {
        Run r;
        In in;
        r.tick(in);
        in.grip = true; in.at_palm = true;
        r.m.new_hand();
        r.tick(in);
        CHECK(r.m.state() == St::Tap);
    }
    // second object (free hand): near pick-up holds at once, grip release lets go
    {
        Settings st; Second s2; In2 in; double t = 0;
        auto tk = [&](In2 i) { t += 11; i.t = t; return s2.step(i, st); };
        in.allowed = true; in.grip = true; in.at_palm = true;
        Out2 o = tk(in);
        CHECK(o.grab && o.hold_begin && o.hold && o.mask && s2.state() == S2::Hold);
        in.at_palm = false;
        o = tk(in); CHECK(o.hold && !o.grab);
        in.grip = false;
        o = tk(in); CHECK(o.release && s2.state() == S2::Idle && !o.mask);
        // not allowed (nothing carried in the other hand): the grip passes through untouched
        in.allowed = false; in.grip = true; in.at_palm = true;
        o = tk(in); CHECK(!o.grab && !o.mask && s2.state() == S2::Pass);
        in.grip = false; tk(in); CHECK(s2.state() == S2::Idle);
        // far: armed, flick before arm_ms is ignored, after it pulls; flight completes with the hand open, grip catches
        in.allowed = true; in.grip = true; in.at_palm = false; in.at_cand = true; in.turn_dps = 1000;
        o = tk(in); CHECK(s2.state() == S2::Armed && !o.grab);
        o = tk(in); CHECK(s2.state() == S2::Armed);
        for (int i = 0; i < 15 && s2.state() == S2::Armed; ++i) o = tk(in);
        CHECK(s2.state() == S2::Pull && o.grab && o.pull == 0);
        in.grip = false; in.turn_dps = 0;
        for (int i = 0; i < 30; ++i) { o = tk(in); CHECK(!o.release); }
        CHECK(s2.state() == S2::Pull);
        for (int i = 0; i < 30 && s2.state() == S2::Pull; ++i) o = tk(in);
        CHECK(s2.state() == S2::Catch);
        in.grip = true; o = tk(in);
        CHECK(s2.state() == S2::Hold && o.hold_begin);
        // object destroyed while held (eaten, collected): released
        in.held_ok = false; o = tk(in);
        CHECK(o.release && s2.state() == S2::Pass);
        in.grip = false; in.held_ok = true; tk(in); CHECK(s2.state() == S2::Idle);
        // not caught within catch_ms: released at the hand
        in.grip = true; in.at_cand = true; in.turn_dps = 1000;
        for (int i = 0; i < 20 && s2.state() != S2::Pull; ++i) tk(in);
        in.grip = false; in.turn_dps = 0;
        bool rel = false;
        for (int i = 0; i < 200 && !rel; ++i) rel = tk(in).release;
        CHECK(rel && s2.state() == S2::Idle);
        // grab failed in the glue: pass until the grip is let go
        in.grip = true; in.at_palm = true; in.at_cand = false;
        o = tk(in); CHECK(o.grab);
        std::string ev; s2.fail(t, "test", ev);
        CHECK(s2.state() == S2::Pass && !ev.empty());
        in.grip = false; tk(in); CHECK(s2.state() == S2::Idle);
    }
    // catching: a grip pressed while something flies at the hand waits for it, then picks it up through the game
    {
        Run r;
        In in;
        r.tick(in);
        in.grip = true; in.incoming = true;
        r.tick(in);
        CHECK(r.m.state() == St::Seek && r.last.mask && r.downs == 0);
        in.incoming = false;
        for (int i = 0; i < 10; ++i) r.tick(in);
        CHECK(r.m.state() == St::Seek && r.downs == 0);
        in.at_palm = true;   // it reached the palm
        r.tick(in);
        CHECK(r.m.state() == St::Tap);
        // nothing arrives within catch_seek_ms: masked until released, no E
        Run q; In j;
        q.tick(j);
        j.grip = true; j.incoming = true;
        q.tick(j); j.incoming = false;
        for (int i = 0; i < 60; ++i) q.tick(j);
        CHECK(q.m.state() == St::Masked && q.downs == 0);
        j.grip = false; q.tick(j); CHECK(q.m.state() == St::Idle);
        // released before it arrived
        Run u; In k;
        u.tick(k); k.grip = true; k.incoming = true; u.tick(k);
        k.grip = false; k.incoming = false; u.tick(k);
        CHECK(u.m.state() == St::Idle && u.downs == 0);
        // off: the old way (nothing at the palm, nothing to catch)
        Run w; w.m.s.catch_on = false; In l;
        w.tick(l); l.grip = true; l.incoming = true; w.tick(l);
        CHECK(w.m.state() != St::Seek);
        // free hand: the same with the mod's handle
        Settings st; Second s2; In2 a; double t = 0;
        auto tk = [&](In2 i) { t += 11; i.t = t; return s2.step(i, st); };
        a.allowed = true; a.grip = true; a.incoming = true;
        Out2 o = tk(a);
        CHECK(s2.state() == S2::Seek && o.mask && !o.grab);
        a.incoming = false; a.at_palm = true;
        o = tk(a);
        CHECK(s2.state() == S2::Hold && o.grab && o.hold_begin);
        a.grip = false; a.at_palm = false; o = tk(a); CHECK(o.release);
        a.grip = true; a.incoming = true; tk(a); a.incoming = false;
        for (int i = 0; i < 60; ++i) tk(a);
        CHECK(s2.state() == S2::Pass);
    }
    // shoulder zones: head at 170 cm facing +X; right shoulder = +Y, left = -Y, behind and below the eyes
    {
        shoulder::Zones z;
        const V head{0, 0, 170};
        CHECK(z.update(0.011f, head, 0, 0, 0, {-10, 18, 155}) == 1);
        CHECK(z.update(0.011f, head, 0, 0, 0, {-10, -18, 155}) == 0);
        CHECK(z.update(0.011f, head, 0, 0, 0, {30, 18, 130}) == -1);   // hand in front of the chest
        CHECK(z.update(0.011f, head, 0, 0, 0, {-10, 0, 140}) == -1);   // behind the neck, between the zones
        // body turned 90 deg (facing +Y): the right shoulder is now at -X
        shoulder::Zones t;
        CHECK(t.update(0.011f, head, 0, 90, 90, {18, 10, 155}) == -1);
        CHECK(t.update(0.011f, head, 0, 90, 90, {-18, -10, 155}) == 1);
        // looking over the right shoulder (head 40 deg right, inside the 45 deg dead zone): zones stay put
        shoulder::Zones h;
        h.update(0.011f, head, 0, 0, 0, {0, 0, 0});
        CHECK(h.update(0.011f, head, -20, 40, 0, {-10, 18, 155}) == 1);
        // off: never
        shoulder::Zones o; o.s.on = false;
        CHECK(o.update(0.011f, head, 0, 0, 0, {-10, 18, 155}) == -1);
        // bigger radius reaches further
        shoulder::Zones b; b.s.r_cm = 30;
        CHECK(b.update(0.011f, head, 0, 0, 0, {10, 18, 155}) == 1);
    }
    {   // broom grip: controller pointing +X (world), up +Z; head 60 deg below forward, hand 110 cm up the handle
        const M ctl{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const M hand{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}};   // any hand frame: rel is relative to it
        const HandleGrip g = broom_grip({-32, -11, -11}, {32, 6, 156}, {1, 1, 1}, 110, 60, {}, hand, ctl);
        CHECK(near_eq(g.spot.z, 99) && near_eq(g.spot.x, 0) && near_eq(g.spot.y, -2.5f));
        const M w = mm(hand, g.rel);                          // world rotation of the broom
        const V head = mv(w, {0, 0, -1});                     // grip -> head
        CHECK(near_eq(head.x, 0.5f) && near_eq(head.z, -0.866f) && near_eq(head.y, 0));
        CHECK(near_eq(std::fabs(mv(w, {1, 0, 0}).y), 1));     // head's wide side across
        CHECK(near_eq(dot(cross(w.x, w.y), w.z), 1));         // proper rotation
        CHECK(w.y.x > 0.8f);                                   // broom face (local +Y) forward, not back at the player
        const M w2 = mm(hand, broom_grip({-32, -11, -11}, {32, 6, 156}, {1, 1, 1}, 110, 60, {0, 180, 0}, hand, ctl).rel);
        CHECK(w2.y.x < -0.8f && near_eq(mv(w2, {0, 0, -1}).z, -0.866f));   // yaw 180 = turned on the handle, head stays
        // grip past the handle top is clamped to it
        CHECK(near_eq(broom_grip({-32, -11, -11}, {32, 6, 156}, {1, 1, 1}, 500, 60, {}, hand, ctl).spot.z, 156));
    }
    {   // broom strokes: head on the floor moving 100 cm/s sweeps; lifted, slow or no floor does not
        broom::Stroke s;
        int n = 0;
        for (int i = 0; i <= 100; ++i) n += s.update(i * 10.0, {i * 1.f, 0, 3}, 3) ? 1 : 0;   // 1 s, 100 cm
        CHECK(n >= 3 && n <= 4);                              // every 250 ms (stroke 15 cm reached in 150 ms)
        CHECK(near_eq(s.dir.x, 1) && s.speed > 90);
        broom::Stroke up; n = 0;
        for (int i = 0; i <= 100; ++i) n += up.update(i * 10.0, {i * 1.f, 0, 30}, 30) ? 1 : 0;
        CHECK(n == 0);
        broom::Stroke slow; n = 0;
        for (int i = 0; i <= 100; ++i) n += slow.update(i * 10.0, {i * 0.2f, 0, 2}, 2) ? 1 : 0;   // 20 cm/s
        CHECK(n == 0);
        broom::Stroke nofloor; n = 0;
        for (int i = 0; i <= 100; ++i) n += nofloor.update(i * 10.0, {i * 1.f, 0, 2}, -1) ? 1 : 0;
        CHECK(n == 0);
    }
    {   // heavy props: corner and cart handle geometry (scrap box bounds ~ +-55, +-42, 5..85)
        const V mn{-55, -42, 5}, mx{55, 42, 85};
        CHECK(near_eq(corner_dist({50, 40, 80}, mn, mx), std::sqrt(5.f * 5 + 2 * 2 + 5 * 5)));
        CHECK(corner_dist({0, 0, 45}, mn, mx) > 50);
        V at;
        CHECK(near_eq(cart_handle({53, 10, 81}, mn, mx, 4, 4, at), 2.f) && near_eq(at.x, 51) && near_eq(at.y, 10) && near_eq(at.z, 81));
        CHECK(near_eq(cart_handle({-60, 50, 81}, mn, mx, 4, 4, at), std::sqrt(9.f * 9 + 8 * 8)) && near_eq(at.x, -51) && near_eq(at.y, 42));
        // grab zone from the bar (81) up 10 cm: a palm 8 cm above the bar is in it, 15 cm above is 5 cm out
        CHECK(near_eq(cart_handle({51, 0, 89}, mn, mx, 4, 4, at, 10), 0.f) && near_eq(at.z, 89));
        CHECK(near_eq(cart_handle({51, 0, 96}, mn, mx, 4, 4, at, 10), 5.f) && near_eq(at.z, 91));
    }
    if (fails) { std::printf("grab_test: %d failure(s)\n", fails); return 1; }
    std::printf("grab_test: all passed\n");
    return 0;
}
