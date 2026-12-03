// bag.hpp checks (no UEVR).
#include <cmath>
#include <cstdio>

#include "bag.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }
using grab::V;

int main() {
    // body frame: head at (0,0,170) looking +X (yaw 0). Left shoulder spot = (-10, -18, 155).
    const V head{0, 0, 170}, lsh{-10, -18, 155}, rsh{-10, 18, 155}, away{40, 0, 140};
    auto in0 = [&]() { bag::In in; in.dt = 0.011f; in.head = head; in.have_hand[0] = in.have_hand[1] = true; in.free[0] = in.free[1] = true;
                       in.palm[0] = away; in.palm[1] = away; return in; };
    {   // default: bag at the left shoulder only; right shoulder takes nothing
        bag::Machine m;
        bag::In in = in0();
        m.update(in);
        in.palm[1] = rsh; in.grip[1] = true;
        bag::Out o = m.update(in);
        CHECK(o.take == -1 && m.out_side() == -1 && !o.mask[1]);
        in.grip[1] = false; in.palm[1] = away; m.update(in);
        // right hand to the left shoulder: buzz, then grip takes it
        in.palm[1] = lsh;
        o = m.update(in);
        CHECK(o.buzz == 1);
        in.grip[1] = true;
        o = m.update(in);
        CHECK(o.take == 1 && m.out_side() == 1 && o.mask[1] && !o.mask[0]);
        // let go of the grip away from the shoulder: the bag stays in the hand
        in.palm[1] = away; in.grip[1] = false;
        o = m.update(in);
        CHECK(m.out_side() == 1 && o.mask[1] && o.stow == -1);
        // grip away from the slot: nothing
        in.grip[1] = true; o = m.update(in); CHECK(m.out_side() == 1 && o.stow == -1);
        in.grip[1] = false; m.update(in);
        // left hand (empty) at the slot while the bag is out: takes nothing
        in.palm[0] = lsh; in.grip[0] = true; o = m.update(in);
        CHECK(o.take == -1 && o.stow == -1 && !o.mask[0]);
        in.grip[0] = false; in.palm[0] = away; m.update(in);
        // back at the slot + grip: stowed; the press stays masked until the grip is let go
        in.palm[1] = lsh; in.grip[1] = true; o = m.update(in);
        CHECK(o.stow == 1 && m.out_side() == -1 && o.mask[1]);
        in.grip[1] = false; o = m.update(in);
        CHECK(!o.mask[1]);
    }
    {   // a hand holding something can't take the bag (that grip is the shoulder stash)
        bag::Machine m;
        bag::In in = in0();
        in.free[0] = false; in.palm[0] = lsh; m.update(in);
        in.grip[0] = true;
        bag::Out o = m.update(in);
        CHECK(o.take == -1 && !o.mask[0]);
    }
    {   // blocked (menu open): no take
        bag::Machine m;
        bag::In in = in0();
        in.palm[0] = lsh; m.update(in);
        in.grip[0] = true; in.blocked = true;
        CHECK(m.update(in).take == -1);
    }
    {   // bag assigned to the right hip instead; body turned 90 deg: slot follows the body
        bag::Machine m;
        m.s.item[bag::kLShoulder] = bag::kNothing; m.s.item[bag::kRHip] = bag::kBag;
        bag::In in = in0();
        in.head_yaw = 90; in.pawn_yaw = 90;   // facing +Y: right is -X
        const V rhip{-22, 5, 105};
        in.palm[0] = rhip; m.update(in);
        in.grip[0] = true;
        bag::Out o = m.update(in);
        CHECK(o.take == 0 && m.slot() == bag::kRHip);
        // the slot is cleared in the menu while the bag is out: it goes back
        in.grip[0] = false; in.palm[0] = away; m.update(in);
        m.s.item[bag::kRHip] = bag::kNothing;
        o = m.update(in);
        CHECK(o.stow == 0 && m.out_side() == -1);
    }
    {   // screen placement: identity origin; anchor 0.5 m ahead, 0.2 m down -> distance 0.5, y -0.2; +25 cm up
        bag::UiQuad q = bag::quad_at({0.1f, -0.2f, -0.5f}, {0, 0, 0}, {}, 0, 25, 0);
        CHECK(near(q.x, 0.1f) && near(q.y, 0.05f) && near(q.distance, 0.5f));
        // standing origin moved and turned 90 deg left (yaw +90 about Y): forward is -X
        const float h = std::sqrt(0.5f);
        q = bag::quad_at({-1.5f, 1.f, 0.f}, {-1.f, 1.f, 0.f}, {0, h, 0, h}, 0, 0, 10);
        CHECK(near(q.x, 0) && near(q.y, 0) && near(q.distance, 0.6f));
        // behind the origin: clamped
        q = bag::quad_at({0, 0, 0.3f}, {0, 0, 0}, {}, 0, 0, 0);
        CHECK(near(q.distance, 0.25f));
        // controller offset: 10 cm forward of an unrotated grip = -Z
        bag::V3 p = bag::on_controller({0, 1, 0}, {}, 10, 0, 5);
        CHECK(near(p.z, -0.1f) && near(p.y, 1.05f));
    }
    std::printf(fails ? "bag_test: %d FAILED\n" : "bag_test: all passed\n", fails);
    return fails ? 1 : 0;
}
