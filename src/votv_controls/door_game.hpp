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

    // Call before grab_.tick: a grip held on a door leaf is taken from the game and from hand pickup.
    // blocked: menu/typing/pointer/computer has the hands.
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
            const bool grip_press = grip && !h.grip_was;
            h.grip_was = grip;
            V3 palm, fx, fy, fz;
            if (!hands.palm_world(side, palm, fx, fy, fz)) { h.holding = false; h.touch = nullptr; continue; }
            const door::V vel = h.vel.step(dv(palm), t);

            // held door: keep pulling the grabbed point toward the palm
            if (h.holding) {
                Door& d = h.held;
                if (!grip || !alive(d.leaf) || d.actor == held_by_game) { say(side, "let go of", d, grip ? "the game took it" : "grip released"); h.holding = false; }
                else {
                    p.buttons &= ~grip_bit;
                    const V3 pt = h.held_world(d);
                    const float gap = dv(palm - pt).len();
                    if (gap > s.drag_break_cm) { char b[64]; snprintf(b, sizeof b, "hand %.0f cm from the held spot", gap); say(side, "let go of", d, b); h.holding = false; }
                    else push(d, door::drag_impulse(s, mass(d), dv(palm), dv(pt), dv(point_vel(d, pt))), pt);
                    continue;
                }
            }

            // touching? nearest leaf surface to the palm
            Door* best = nullptr; V3 best_pt; float best_d = 1e9f;
            for (auto& d : doors_) {
                if (!alive(d.leaf) || d.actor == held_by_game) continue;
                V3 pt; float dist;
                if (!closest(d.leaf, palm, pt, dist)) continue;
                if (dist < best_d) { best_d = dist; best = &d; best_pt = pt; }
            }
            if (best == nullptr || best_d > s.touch_cm) {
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
                h.touch = d.actor; h.touch_name = d.name;
                char b[96]; snprintf(b, sizeof b, "%.1f cm from the palm, hand speed %.0f cm/s", best_d, vel.len());
                say(side, "touched", d, b);
                if (s.haptic) buzz(side);
            }
            if (grip) p.buttons &= ~grip_bit;      // no game E (mouse-drag mode) while the hand is on a door
            if (!free_swing(d, t)) continue;       // locked: the game's locked sound, no push

            if (s.grip_pull && grip_press) {        // grab the leaf where the palm touches it
                h.holding = true; h.held = d;
                h.set_local(d, best_pt);
                say(side, "grabbed", d, "grip pressed on the leaf");
            } else if (!grip) {
                const door::V imp = door::push_impulse(s, mass(d), vel, dv(point_vel(d, best_pt)), dv(h.n));
                if (imp.len() > 0) {
                    push(d, imp, best_pt);
                    if (t - h.push_log_t > 1000) { h.push_log_t = t; char b[96]; snprintf(b, sizeof b, "hand %.0f cm/s, impulse %.0f, mass %.1f kg", vel.len(), imp.len(), mass(d)); say(side, "pushed", d, b); }
                }
            }
        }
    }

    void release_all() { for (auto& h : hand_) { h.holding = false; h.touch = nullptr; } }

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
        bool grip_was = false;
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

    // false = the door is locked (nothing moves); frees a latched leaf the way the game's E does (open(false)).
    bool free_swing(Door& d, double t) {
        if (d.actor->get_bool_property(L"locked")) {
            if (t - d.locked_t > 1500) {
                d.locked_t = t;
                bool played = false;
                if (s.open_locked_feedback)
                    for (const wchar_t* n : {L"audio_locked", L"locked_audio", L"audioLocked", L"lockedSound", L"audio_lock"}) {
                        API::UObject* a = grabgame::GrabGlue::obj_prop_pub(d.actor, n);
                        if (alive(a)) { Call c(a, L"Play"); played = c.run(); break; }
                    }
                say_raw("doors: " + d.name + " is locked, not pushed (" + (played ? "played the game's locked sound" : "no locked sound found") + ")");
            }
            return false;
        }
        if (!d.actor->get_bool_property(L"opened")) {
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
