// Offline test for grab.hpp (hand pickup + Alyx pull state machine and math).
#include "grab.hpp"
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
    if (fails) { std::printf("grab_test: %d failure(s)\n", fails); return 1; }
    std::printf("grab_test: all passed\n");
    return 0;
}
