// VOTV VR: sliding base doors, game side (UEVR calls). Touch a red handle, press grip: the door opens.
// Logic and the handle area: slide.hpp.
//
// Checked in the game (decompiled /Game/objects/door, door_scaled, door_pryable, 2026-11-30): door_C :
// triggerBase__C, int_player_C. Its getActionOptions offers only action 4 (Use) and lookAt shows "Open\Close"
// unless ignoreInteractions. The player's E calls actionOptionIndex(player, hit, 4, component), which runs the
// door's own checks: `coll` still valid (destroyed = broken door), `active` (else only with ignoreBlackout and no
// blackout), not isMoving, then doorOpen(true) / doorClose(true) (superClosed blocks, jammed plays openJammed,
// trigger_opened fires, doorOpened broadcasts, autoclose after 5 s). We call that same function, so every lock,
// power and jam rule stays the game's. We only call it on a closed door: the handles slide away with the leaves.
// Handle area: the `coll` BoxComponent (extent 100x5x125, under `resize`), box frame -> slide.hpp.
#pragma once
#include <string>
#include <vector>

#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "slide.hpp"
#include "uevr/API.hpp"

namespace slidegame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using handmesh::V3;

class SlideGlue {
public:
    slide::Settings s;
    std::function<void(const std::string&)> event;
    std::function<bool(V3&)> head;

    // Call before grab_.tick: a grip pressed on a handle (and held after) is kept from the game and hand pickup.
    void tick(votv::PadState& p, uint16_t raw, double t, bool blocked, handmesh::HandMeshes& hands) {
        if (!s.on || blocked) { release_all(); return; }
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr) { release_all(); doors_.clear(); return; }
        V3 hd;
        if (!head || !head(hd)) return;
        if (t - list_t_ > 1000) { list_t_ = t; refresh(pawn, hd); }

        for (int side = 0; side < 2; ++side) {
            Hand& h = hand_[side];
            const uint16_t grip_bit = side ? votv::PAD_RSHOULDER : votv::PAD_LSHOULDER;
            const bool grip = (raw & grip_bit) != 0;
            const bool press = grip && !h.grip_was;
            h.grip_was = grip;
            if (!grip) h.claimed = false;
            if (h.claimed) { p.buttons &= ~grip_bit; continue; }   // grip that opened a door stays ours until let go

            V3 pts[2]; int n = 0; V3 fx, fy, fz; bool pointing = false;
            if (hands.palm_world(side, pts[n], fx, fy, fz)) ++n;
            if (hands.tip_world(side, pts[n], pointing)) ++n;
            if (n == 0) { h.touch = nullptr; continue; }

            Door* best = nullptr; float best_d = 1e9f, best_door = 1e9f; V3 best_l{};
            for (auto& d : doors_) {
                Box b;
                if (!alive(d.actor) || !alive(d.coll) || !box(d.coll, b)) continue;
                for (int i = 0; i < n; ++i) {
                    const V3 r = pts[i] - b.c;
                    const V3 l{r.dot(b.fx), r.dot(b.fy), r.dot(b.fz)};
                    const float hdst = slide::handle_dist(s, l.x, l.y, l.z, b.e.x, b.e.y, b.e.z);
                    if (hdst < best_d) { best_d = hdst; best = &d; best_l = l; best_door = slide::door_dist(l.x, l.y, l.z, b.e.x, b.e.y, b.e.z); best_l.z += b.e.z; }
                }
            }
            const bool on_handle = best != nullptr && best_d <= s.reach_cm;
            if (!on_handle) {
                if (h.touch != nullptr) { say(side, "left the handle of " + h.touch_name); h.touch = nullptr; }
                if (press && best != nullptr && best_door <= 30) {   // tuning data: where the hand was instead
                    char b[200];
                    snprintf(b, sizeof b, "grip %.0f cm from the handle area of %s (hand %.0f cm from the seam, %.0f cm up the door, %.0f cm from its face): not opened",
                             best_d, best->name.c_str(), best_l.x, best_l.z, std::fabs(best_l.y));
                    say(side, b);
                }
                continue;
            }
            Door& d = *best;
            if (h.touch != d.actor) {
                h.touch = d.actor; h.touch_name = d.name;
                char b[160]; snprintf(b, sizeof b, "touched the handle of %s (%.0f cm from the seam, %.0f cm up)", d.name.c_str(), best_l.x, best_l.z);
                say(side, b);
                if (s.haptic) buzz(side);
            }
            if (!press) continue;
            p.buttons &= ~grip_bit;   // no game E / hand pickup for this grip
            h.claimed = true;
            open(side, d, pawn);
        }
    }

    // For hand pickup: is `a` (the game's look target) a closed sliding door? Then a grip that would reach the
    // game's E (which opens the door the player looks at, from anywhere) is kept back: only the handle opens it,
    // for both hands. Open doors still close with E (the handles slid away with the leaves).
    bool handle_only(API::UObject* a, std::string& name) const {
        if (!s.on || a == nullptr || !alive(a)) return false;
        for (auto& d : doors_) {
            if (d.actor != a) continue;
            if (a->get_bool_property(L"isOpened")) return false;
            name = d.name;
            return true;
        }
        return false;
    }

    void release_all() { for (auto& h : hand_) { h.touch = nullptr; } }

private:
    struct Door { API::UObject* actor = nullptr; API::UObject* coll = nullptr; API::UObject* leaf = nullptr; std::string name; };
    struct Hand { API::UObject* touch = nullptr; std::string touch_name; bool grip_was = false, claimed = false; };
    struct Box { V3 c, fx, fy, fz, e; };
    std::vector<Door> doors_;
    Hand hand_[2];
    double list_t_ = 0;
    API::UClass* door_cls_ = nullptr;
    API::UObject* gps_ = nullptr;
    size_t logged_count_ = (size_t)-1;

    static bool box(API::UObject* c, Box& b) {
        using H = handmesh::HandMeshes;
        return H::vec_call(c, L"K2_GetComponentLocation", b.c) && H::vec_call(c, L"GetForwardVector", b.fx)
            && H::vec_call(c, L"GetRightVector", b.fy) && H::vec_call(c, L"GetUpVector", b.fz)
            && H::vec_call(c, L"GetScaledBoxExtent", b.e);
    }

    void open(int side, Door& d, API::UObject* pawn) {
        API::UObject* a = d.actor;
        if (a->get_bool_property(L"ignoreInteractions")) { say(side, "grip on " + d.name + ": the game has interactions off for this door, not opened"); return; }
        if (a->get_bool_property(L"isOpened")) { say(side, "grip on " + d.name + ": already open"); return; }
        if (a->get_bool_property(L"isMoving")) { say(side, "grip on " + d.name + ": already moving"); return; }
        Call c(a, L"actionOptionIndex");   // the game's E on this door (action 4 = Use); hit left empty
        const uint8_t use = 4;
        const bool ok = c.set(L"player", pawn) && c.set(L"action", use) && c.set(L"lookAtComponent", d.leaf) && c.run();
        if (!ok) { say(side, "grip on " + d.name + ": actionOptionIndex not found, not opened"); return; }
        // requested is not done: read back what the door did
        const bool moving = a->get_bool_property(L"isMoving"), jammed = a->get_bool_property(L"jammed");
        std::string why;
        if (moving) why = jammed ? "the game plays its jammed animation" : "the game is sliding it open";
        else if (!a->get_bool_property(L"active")) why = "the game did nothing: door has no power (not active)";
        else if (a->get_bool_property(L"superClosed")) why = "the game did nothing: door is sealed (superClosed)";
        else why = "the game did nothing (no reason found)";
        say(side, "grip on the handle of " + d.name + ": asked the game to open it, " + why);
    }

    void refresh(API::UObject* pawn, V3 hd) {
        doors_.clear();
        if (door_cls_ == nullptr) door_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/door.door_C");
        if (gps_ == nullptr) {
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics");
            if (cls != nullptr) gps_ = cls->get_class_default_object();
        }
        if (door_cls_ == nullptr || gps_ == nullptr) return;
        Call c(gps_, L"GetAllActorsOfClass");   // includes door_scaled_C, door_pryable_C
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        if (!c.set(L"WorldContextObject", pawn) || !c.set(L"ActorClass", door_cls_) || !c.run() || !c.get(L"OutActors", out)) return;
        API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        int total = 0;
        for (int i = 0; i < out.num; ++i) {
            API::UObject* a = out.data[i];
            if (!alive(a)) continue;
            ++total;
            V3 l;
            if (!handmesh::HandMeshes::vec_call(a, L"K2_GetActorLocation", l)) continue;
            const V3 dd = l - hd;
            if (dd.dot(dd) > s.scan_cm * s.scan_cm) continue;
            Door d; d.actor = a;
            d.coll = grabgame::GrabGlue::obj_prop_pub(a, L"coll");
            d.leaf = grabgame::GrabGlue::obj_prop_pub(a, L"door_R");
            if (!alive(d.coll)) continue;   // coll destroyed (del): the game's E does nothing either
            d.name = grabgame::GrabGlue::name_pub(a);
            doors_.push_back(d);
        }
        if (doors_.size() != logged_count_) {
            logged_count_ = doors_.size();
            if (event) event("sliding doors: " + std::to_string(total) + " in the level, " + std::to_string(doors_.size()) + " within reach range");
        }
    }

    void buzz(int side) {
        auto src = side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
        API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.04f, 120.f, std::clamp(s.haptic_amp, 0.f, 1.f), src);
    }
    void say(int side, const std::string& m) {
        if (s.log && event) event(std::string("sliding doors: ") + (side ? "right" : "left") + " hand " + m);
    }
};

}  // namespace slidegame
