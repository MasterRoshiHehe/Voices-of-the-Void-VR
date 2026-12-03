// VOTV VR: push hinged doors with the hand, game side (UEVR calls). Logic and the why: door.hpp.
//
// Checked in the game (decompiled prop_swinger, research doors.md 2026-11-30): every physics-hinged door is a
// prop_swinger_C or child (swingdoor/kitchen/toilet stall/fridge/microwave/fire door/safe/...): leaf = its
// StaticMesh (simulated), PhysicsConstraint to the host. Closed lockable leaves have the constraint Locked until
// prop_swinger_C.open(damage) frees the swing (it returns at once if `locked`); non-lockable swingers call open()
// at BeginPlay. Its Tick relatches (close()) when a leaf comes back shut. We never set rotation and never call
// playerGrabbed/mouseAssign (those bind the mouse and drop items); we call open() and push the leaf with
// AddImpulseAtLocation, the same body the game's own swingdoor slams with SetPhysicsAngularVelocity.
// Not handled here: the sliding base doors (door_C, automatic), lockers (timeline), plain prop_C gate leaves.
#pragma once
#include <string>
#include <vector>

#include "door.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "uevr/API.hpp"

namespace doorgame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using handmesh::V3;

inline door::V dv(V3 v) { return {v.x, v.y, v.z}; }
inline V3 hv(door::V v) { return {v.x, v.y, v.z}; }

class DoorGlue {
public:
    door::Settings s;
    std::function<void(const std::string&)> event;
    std::function<bool(V3&)> head;

    // Call before grab_.tick: a grab (grip + trigger, door_grab_trigger) on a door leaf is taken from the game and from
    // hand pickup. blocked: menu/typing/pointer/computer has the hands.
    // Fridge test 2026-12-03 (logs/test-fridge-door-1): (1) a touch called open() on a leaf the game had just latched
    // shut ("let go" then 33 ms later "was latched shut, called its open()", 5 times), so the closed door was freed
    // again and bounced ajar; now only a grab unlatches (door_touch_unlatch 0). (2) pushes were slow: collision
    // stopped the palm at the leaf (props_block, "hand stopped by door_b", 197 times), so the palm only moved as fast
    // as the door, and the leaf's angular drive (jointStiffness 10) ate the small impulses. Now the hands pass
    // through free leaves (pass_through for collide_game) and the leaf's turn rate is set from the hand, the way the
    // game's swingdoor_C slams with SetPhysicsAngularVelocityInDegrees.
    void tick(votv::PadState& p, uint16_t raw, double t, bool blocked, handmesh::HandMeshes& hands) {
        if (!s.on || blocked) { release_all(); return; }
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr) { release_all(); doors_.clear(); return; }
        V3 hd;
        if (!head || !head(hd)) return;
        if (t - list_t_ > 1000) { list_t_ = t; refresh(pawn, hd); }
        API::UObject* held_by_game = grabgame::GrabGlue::obj_prop_pub(pawn, L"grabbing_actor");

        for (int side = 0; side < 2; ++side) {
            Hand& h = hand_[side];
            const uint16_t grip_bit = side ? votv::PAD_RSHOULDER : votv::PAD_LSHOULDER;
            const bool grip = (raw & grip_bit) != 0;
            float& trig = side ? p.rt : p.lt;
            const bool trig_on = trig >= 0.55f;
            const bool want_grab = grip && (trig_on || !s.grab_trigger);
            const bool grab_press = want_grab && !h.grab_was;
            h.grab_was = want_grab;
            V3 palm, fx, fy, fz;
            if (!hands.palm_world(side, palm, fx, fy, fz)) { h.holding = false; h.touch = nullptr; continue; }
            const door::V vel = h.vel.step(dv(palm), t);

            // held door: swing it so the held spot follows the hand around the hinge
            if (h.holding) {
                Door& d = h.held;
                const char* why = nullptr;
                char b[96];
                if (!grip) why = "grip released";
                else if (!alive(d.leaf) || d.actor == held_by_game) why = "the game took it";
                else if (!d.actor->get_bool_property(L"opened")) why = "it clicked shut (the game latched it)";
                else {
                    const V3 pt = h.held_world(d);
                    const float gap = dv(palm - pt).len();
                    if (gap > s.drag_break_cm) { snprintf(b, sizeof b, "hand %.0f cm from the held spot", gap); why = b; }
                    else {
                        V3 pv, ax;
                        if (hinge(d, pv, ax)) set_turn(d, ax, door::drag_omega(s, dv(palm), dv(pt), dv(pv), dv(ax)));
                    }
                }
                if (why != nullptr) { say(side, "let go of", d, why); h.holding = false; }
                else {
                    p.buttons &= ~grip_bit;
                    trig = 0;   // no game fire/LMB while a hand holds a door
                    continue;
                }
            }

            // nearest leaf surface to the palm
            Door* best = nullptr; V3 best_pt; float best_d = 1e9f;
            for (auto& d : doors_) {
                if (!alive(d.leaf) || d.actor == held_by_game) continue;
                V3 pt; float dist;
                if (!closest(d.leaf, palm, pt, dist)) continue;
                if (dist < best_d) { best_d = dist; best = &d; best_pt = pt; }
            }
            const float reach = std::max(s.touch_cm, s.grip_pull ? s.grab_cm : 0.f);
            if (best == nullptr || best_d > reach) {
                if (h.touch != nullptr) { say_name(side, "stopped touching", h.touch_name); h.touch = nullptr; }
                continue;
            }
            Door& d = *best;
            V3 n = best_pt - palm;
            const float nl = std::sqrt(n.dot(n));
            const bool first = h.touch != d.actor;
            if (nl > 0.1f) h.n = n * (1.f / nl);                    // from the palm into the leaf
            else if (first) { const float vl = vel.len(); h.n = vl > 1 ? hv(vel * (1.f / vl)) : fz * -1.f; }
            if (first) {
                h.touch = d.actor; h.touch_name = d.name; h.latched_said = false;
                char b[96]; snprintf(b, sizeof b, "%.1f cm from the palm, hand speed %.0f cm/s", best_d, vel.len());
                say(side, "touched", d, b);
                if (s.haptic) buzz(side);
            }
            if (grip) p.buttons &= ~grip_bit;      // no game E (mouse-drag mode) while the hand is on a door
            if (want_grab) trig = 0;

            if (s.grip_pull && grab_press) {        // grab the leaf where the palm is (frees a latched door, like E)
                if (!free_swing(d, t, true)) continue;
                h.holding = true; h.held = d;
                h.set_local(d, best_pt);
                say(side, "grabbed", d, s.grab_trigger ? "grip + trigger on the leaf" : "grip on the leaf");
                continue;
            }
            if (grip || best_d > s.touch_cm) continue;
            if (!d.actor->get_bool_property(L"opened") && !s.touch_unlatch) {   // shut: stays shut until grabbed
                if (!h.latched_said) { h.latched_said = true; say(side, "touched shut", d, "stays latched, grab it with grip + trigger to open"); }
                continue;
            }
            if (!free_swing(d, t, s.touch_unlatch)) continue;
            V3 pv, ax;
            if (!hinge(d, pv, ax)) continue;
            const float w_now = turn_rate(d, ax);
            float w = 0;
            if (door::push_omega(s, vel, dv(best_pt), dv(pv), dv(ax), dv(h.n), w_now, w)) {
                set_turn(d, ax, w);
                if (t - h.push_log_t > 1000) {
                    h.push_log_t = t;
                    char b[128]; snprintf(b, sizeof b, "hand %.0f cm/s, door turn %.0f -> %.0f deg/s", vel.len(), w_now * 57.2958f, w * 57.2958f);
                    say(side, "pushed", d, b);
                }
            }
        }
    }

    void release_all() { for (auto& h : hand_) { h.holding = false; h.touch = nullptr; } }

    // Leaves the hands go through (collide_game): free (opened, not at the shut angle) or held. Shut leaves stay solid.
    void pass_through(std::vector<API::UObject*>& out) {
        out.clear();
        for (auto& h : hand_) if (h.holding && alive(h.held.actor)) out.push_back(h.held.actor);
        for (auto& d : doors_) {
            if (!alive(d.actor) || !alive(d.leaf)) continue;
            if (d.actor->get_bool_property(L"opened") && !at_shut_angle(d)) out.push_back(d.actor);
        }
    }

private:
    struct Door {
        API::UObject* actor = nullptr;
        API::UObject* leaf = nullptr;
        std::string name;
        double locked_t = -1e9;
    };
    struct Hand {
        door::Vel vel;
        API::UObject* touch = nullptr;   // actor the palm touches now
        std::string touch_name;
        bool holding = false;            // grip held on a leaf
        Door held;
        V3 n{0, 0, 1};
        V3 local;          // held spot in the leaf's own axes (cm)
        bool grab_was = false;
        bool latched_said = false;
        double push_log_t = -1e9;
        void set_local(Door& d, V3 w) {
            V3 loc, fx, fy, fz;
            if (!axes(d.leaf, loc, fx, fy, fz)) { local = {}; return; }
            const V3 r = w - loc;
            local = {r.dot(fx), r.dot(fy), r.dot(fz)};
        }
        V3 held_world(Door& d) const {
            V3 loc, fx, fy, fz;
            if (!axes(d.leaf, loc, fx, fy, fz)) return {};
            return loc + fx * local.x + fy * local.y + fz * local.z;
        }
    };
    std::vector<Door> doors_;   // swing doors near the head, rebuilt each second
    Hand hand_[2];
    double list_t_ = 0;
    API::UClass* swinger_cls_ = nullptr;
    API::UObject* gps_ = nullptr;
    size_t logged_count_ = (size_t)-1;

    static bool axes(API::UObject* c, V3& loc, V3& fx, V3& fy, V3& fz) {
        using H = handmesh::HandMeshes;
        return H::vec_call(c, L"K2_GetComponentLocation", loc) && H::vec_call(c, L"GetForwardVector", fx)
            && H::vec_call(c, L"GetRightVector", fy) && H::vec_call(c, L"GetUpVector", fz);
    }

    void refresh(API::UObject* pawn, V3 hd) {
        std::vector<Door> old;
        old.swap(doors_);
        if (swinger_cls_ == nullptr) swinger_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop_swinger.prop_swinger_C");
        if (gps_ == nullptr) {
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics");
            if (cls != nullptr) gps_ = cls->get_class_default_object();
        }
        if (swinger_cls_ == nullptr || gps_ == nullptr) return;
        // GetAllActorsOfClass includes child classes (fridge, microwave, fire door, safe, ...)
        Call c(gps_, L"GetAllActorsOfClass");
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        if (!c.set(L"WorldContextObject", pawn) || !c.set(L"ActorClass", swinger_cls_) || !c.run() || !c.get(L"OutActors", out)) return;
        API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        int total = 0;
        for (int i = 0; i < out.num; ++i) {
            API::UObject* a = out.data[i];
            if (!alive(a)) continue;
            ++total;
            if (!s.heavy && a->get_bool_property(L"isHeavy")) continue;
            V3 l;
            if (!handmesh::HandMeshes::vec_call(a, L"K2_GetActorLocation", l)) continue;
            const V3 dd = l - hd;
            if (dd.dot(dd) > s.scan_cm * s.scan_cm) continue;
            API::UObject* leaf = grabgame::GrabGlue::obj_prop_pub(a, L"StaticMesh");
            if (!alive(leaf)) continue;
            Door d; d.actor = a; d.leaf = leaf; d.name = grabgame::GrabGlue::name_pub(a);
            for (auto& o : old) if (o.actor == a) { d.locked_t = o.locked_t; break; }
            doors_.push_back(d);
        }
        if (doors_.size() != logged_count_) {
            logged_count_ = doors_.size();
            say_raw("doors: " + std::to_string(total) + " swing doors in the level, " + std::to_string(doors_.size()) + " within reach range");
        }
    }

    static bool closest(API::UObject* leaf, V3 p, V3& pt, float& dist) {
        Call c(leaf, L"GetClosestPointOnCollision");   // BoneName None
        if (!c.set(L"Point", p) || !c.run() || !c.get(L"OutPointOnBody", pt) || !c.get(L"ReturnValue", dist)) return false;
        return dist >= 0;   // -1: no collision geometry
    }
    static V3 point_vel(Door& d, V3 pt) {
        Call c(d.leaf, L"GetPhysicsLinearVelocityAtPoint");
        V3 v{};
        if (c.set(L"Point", pt) && c.run()) c.get(L"ReturnValue", v);
        return v;
    }
    static float mass(Door& d) {
        Call c(d.leaf, L"GetMass");
        float m = 0;
        if (c.run()) c.get(L"ReturnValue", m);
        return m;
    }
    static void push(Door& d, door::V imp, V3 at) {
        Call c(d.leaf, L"AddImpulseAtLocation");
        c.set(L"Impulse", hv(imp)) && c.set(L"Location", at) && c.run();
    }

    // Hinge axis (the game's getAxis) and pivot (PhysicsConstraint, set() puts it at axisLocation on the leaf).
    static bool hinge(Door& d, V3& pivot, V3& ax) {
        Call c(d.actor, L"getAxis");
        if (!c.run() || !c.get(L"ReturnValue", ax)) return false;
        const float l = std::sqrt(ax.dot(ax));
        if (l < 0.5f) return false;
        ax = ax * (1.f / l);
        API::UObject* pc = grabgame::GrabGlue::obj_prop_pub(d.actor, L"PhysicsConstraint");
        if (!alive(pc) || !handmesh::HandMeshes::vec_call(pc, L"K2_GetComponentLocation", pivot))
            return handmesh::HandMeshes::vec_call(d.leaf, L"K2_GetComponentLocation", pivot);
        return true;
    }
    static float turn_rate(Door& d, V3 ax) {   // rad/s about ax
        Call c(d.leaf, L"GetPhysicsAngularVelocityInRadians");
        V3 w{};
        if (c.run()) c.get(L"ReturnValue", w);
        return w.dot(ax);
    }
    static void set_turn(Door& d, V3 ax, float w) {   // as swingdoor_C: SetPhysicsAngularVelocityInDegrees (wakes it)
        Call c(d.leaf, L"SetPhysicsAngularVelocityInDegrees");
        c.set(L"NewAngVel", ax * (w * 57.2958f)) && c.run();
    }
    // The game's own shut test (prop_swinger ReceiveTick): mirrorAxis vs forward along `axis`, dot >= 0.999.
    static bool at_shut_angle(Door& d) {
        API::UObject* m = grabgame::GrabGlue::obj_prop_pub(d.actor, L"mirrorAxis");
        API::UObject* f = grabgame::GrabGlue::obj_prop_pub(d.actor, L"forward");
        if (!alive(m) || !alive(f)) return false;
        const uint8_t* axp = d.actor->get_property_data<uint8_t>(L"axis");
        const wchar_t* fn = L"GetUpVector";
        if (axp != nullptr && *axp == 1) fn = L"GetRightVector";
        else if (axp != nullptr && *axp == 2) fn = L"GetForwardVector";
        V3 a, b;
        if (!handmesh::HandMeshes::vec_call(m, fn, a) || !handmesh::HandMeshes::vec_call(f, fn, b)) return false;
        return a.dot(b) >= 0.999f;
    }

    // false = the door can't swing now (locked, or latched shut and unlatch not allowed); unlatch = free a latched
    // leaf the way the game's E does (open(false)).
    bool free_swing(Door& d, double t, bool unlatch) {
        if (d.actor->get_bool_property(L"locked")) {
            if (t - d.locked_t > 1500) {
                d.locked_t = t;
                bool played = false;
                if (s.open_locked_feedback) {
                    API::UObject* a = grabgame::GrabGlue::obj_prop_pub(d.actor, L"audio_locked");
                    if (alive(a)) { Call c(a, L"Play"); played = c.run(); }
                }
                say_raw("doors: " + d.name + " is locked, not moved (" + (played ? "played the game's locked sound" : "no locked sound found") + ")");
            }
            return false;
        }
        if (!d.actor->get_bool_property(L"opened")) {
            if (!unlatch) return false;
            Call c(d.actor, L"open");   // damage = false (zeroed)
            const bool ok = c.run();
            say_raw("doors: " + d.name + " was latched shut, " + (ok ? "called its open() so the hand can swing it" : "open() not found"));
            return ok;
        }
        return true;
    }

    void buzz(int side) {
        auto src = side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
        API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.04f, 120.f, std::clamp(s.haptic_amp, 0.f, 1.f), src);
    }
    void say(int side, const char* what, const Door& d, const std::string& why) {
        if (!s.log) return;
        say_raw(std::string("doors: ") + (side ? "right" : "left") + " hand " + what + " " + d.name + (why.empty() ? "" : " (" + why + ")"));
    }
    void say_name(int side, const char* what, const std::string& name) {
        if (s.log) say_raw(std::string("doors: ") + (side ? "right" : "left") + " hand " + what + " " + name);
    }
    void say_raw(const std::string& m) { if (event) event(m); }
};

}  // namespace doorgame
