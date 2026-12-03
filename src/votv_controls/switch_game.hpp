// VOTV VR: switches and buttons react to anything that touches them, game side (UEVR calls). Logic: switches.hpp.
// Menu VR settings > Switches (keys switch_*).
//
// Checked in the game (dumps, 2026-12-01). Each of these is pressed in the flat game with E, which calls
// int_player.actionOptionIndex(player, hit, action, lookAtComponent) with the action from its getActionOptions
// (all of them offer only 4 = Use). We make that same call, so every rule (power, linked triggers, sounds) stays
// the game's:
// - lightswitch_C (objects/lightswitch, "Toggle lights"): actionOptionIndex -> use(): runTrigger on objects[0]
//   (its lights), PlaySound2D lightswitch, a = !a, Cube mesh lswitch_on/off. Action and hit not read. Press area:
//   Cube (the switch plate).
// - buttons_C (objects/buttons, "Open garage": the red garage door button): actionOptionIndex plays
//   button_Skeleton_Montage "press" and runTrigger(self, 0) on objects[0] (garage_C: opens/closes the door).
//   Action and hit not read. Press area: Box (10 x 5 x 10 cm half sizes, the game's own E target).
// - trigger_button_C (objects/triggers/trigger_button, "Use"; also its children trigger_button_labeled_C and
//   trigger_button_cake_C): actionOptionIndex -> runAll(-1) (every linked trigger). Press area: Cube.
// - cargoLift_C (objects/cargoLift): actionOptionIndex: if action == 4 and not moving, the lift goes the other way
//   (buttonmetallic2 sound). Any of its three button boxes buttonsElev/buttonsElev1/buttonsElev2 (5 x 7 x 14 cm)
//   is the E target; one rides on the lift.
// Left out on purpose: trigger_buttonBox_C (an invisible 100 cm E box, touching it would fire from far away), the
//   wire props prop_wireComponent_button/switch (loose objects you carry: holding one would press it), levers and
//   power panels (they are drag mini-games, not presses).
// What presses: index fingertips and palms of both hands (where the collision mod stopped them), the carried item
// (mainPlayer_C.grabbing_component: its real collision; every carried prop simulates physics, so it has simple
// collision), the hand tool (holdingActor_main, its mesh box, only when it is at a hand), and loose physics objects
// moving into a switch (the game's physics object type 3, like grab_game; speed relative to the switch).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>

#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "switches.hpp"
#include "uevr/API.hpp"

namespace swgame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using handmesh::V3;

struct Kind { const wchar_t* cls; const wchar_t* comps[3]; const char* what; };
inline const Kind kKinds[] = {
    {L"BlueprintGeneratedClass /Game/objects/lightswitch.lightswitch_C", {L"Cube", nullptr, nullptr}, "light switch"},
    {L"BlueprintGeneratedClass /Game/objects/buttons.buttons_C", {L"Box", nullptr, nullptr}, "garage door button"},
    {L"BlueprintGeneratedClass /Game/objects/triggers/trigger_button.trigger_button_C", {L"Cube", nullptr, nullptr}, "button"},
    {L"BlueprintGeneratedClass /Game/objects/cargoLift.cargoLift_C", {L"buttonsElev", L"buttonsElev1", L"buttonsElev2"}, "cargo lift button"},
    // main (middle) computer's power button on the tower: laptop_C.lookAt says "Turn on" for boxBlock, getActionOptions
    // gives action 8 for it, actionOptionIndex(8) toggles isOpened after the boot/shutdown sound (needs base power,
    // ignored while `anim`). Hands only: the tower prop sits right at the button.
    {L"BlueprintGeneratedClass /Game/objects/laptop.laptop_C", {L"boxBlock", nullptr, nullptr}, "computer power button"},
};
constexpr int kPcPower = 4;   // index of the computer power button above
constexpr int kNumKinds = (int)(sizeof(kKinds) / sizeof(kKinds[0]));

class Glue {
public:
    sw::Settings s;
    std::function<void(const std::string&)> event;

    // blocked: menu, typing, pointer, computer or seat has the hands. hd: eye point (world cm). palm_r: the collision
    // mod's palm ball radius. item_side: the hand that carries (for vibration).
    void tick(double t, bool blocked, V3 hd, handmesh::HandMeshes& hands, float palm_r, int item_side) {
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn != pawn_) { pawn_ = pawn; zones_.clear(); list_t_ = -1e9; counts_.clear(); }
        if (pawn == nullptr || !s.on) { hold_[0] = hold_[1] = false; return; }
        if (t - list_t_ > 2000) { list_t_ = t; scan(pawn, hd); }
        hold_[0] = hold_[1] = false;
        if (zones_.empty()) return;

        // contact points of the hands (palm: its ball radius counts as touching)
        struct Pt { V3 p; float slack; int side; const char* what; };
        Pt pts[4]; int np = 0;
        if (!blocked) {
            for (int side = 0; side < 2; ++side) {
                V3 p, fx, fy, fz; bool pointing = false;
                if (hands.tip_world(side, p, pointing)) pts[np++] = {p, 0, side, "fingertip"};
                if (hands.palm_world(side, p, fx, fy, fz)) pts[np++] = {p, palm_r, side, "palm"};
            }
        }
        // carried item and hand tool
        API::UObject* carried_a = prop(pawn, L"grabbing_actor");
        API::UObject* carried = s.items && !blocked ? prop(pawn, L"grabbing_component") : nullptr;
        if (!alive(carried)) carried = nullptr;
        API::UObject* tool_a = prop(pawn, L"holdingActor_main");
        API::UObject* tool = nullptr;
        sw::Box tool_box;
        if (s.items && !blocked && alive(tool_a)) {
            tool = prop(tool_a, L"StaticMesh");
            if (!alive(tool)) tool = root_prim(tool_a);
            bool at_hand = false;
            if (tool != nullptr && box_of(tool, tool_box)) {
                for (int i = 0; i < np; ++i) if (sw::len(sv(pts[i].p) - tool_box.c) < 100.f) at_hand = true;
            }
            if (!at_hand) tool = nullptr;
        }

        for (auto& z : zones_) {
            if (!alive(z.actor) || !alive(z.comp)) continue;
            V3 loc;
            if (!handmesh::HandMeshes::vec_call(z.comp, L"K2_GetComponentLocation", loc)) continue;
            const V3 dh = loc - hd;
            if (dh.dot(dh) > 250.f * 250.f) { z.st = sw::State{}; z.is_near = false; continue; }   // far: forget (re-primed on return)
            sw::Box b;
            if (!box_of(z.comp, b)) continue;
            // the switch's own speed (cargo lift button rides the lift): loose objects count by speed relative to it
            V3 zv{};
            if (z.prev_t > 0 && t > z.prev_t) zv = (vs(b.c) - z.prev_c) * (float)(1000.0 / (t - z.prev_t));
            z.prev_c = vs(b.c); z.prev_t = t;

            float best = 1e9f; int src = -1; const char* what = "";
            for (int i = 0; i < np; ++i) {
                const float d = sw::dist(b, sv(pts[i].p)) - pts[i].slack;
                if (d < best) { best = d; src = pts[i].side; what = pts[i].what; }
            }
            const float reach = len3(b.e) + s.touch_cm + s.rearm_cm + 5.f;
            const bool hands_only = z.kind == kPcPower;
            if (carried != nullptr && !hands_only) {
                const float d = shape_dist(b, carried, reach);
                if (d < best) { best = d; src = 2; what = "carried item"; }
            }
            if (tool != nullptr && !hands_only) {
                const float d = box_box(b, tool_box);
                if (d < best) { best = d; src = 3; what = "hand tool"; }
            }
            if (s.props && !blocked && !hands_only) {
                std::string pn;
                const float d = props_dist(pawn, z, b, reach, zv, {carried_a, tool_a}, pn);
                if (d < best) { best = d; src = 4; what = "pushed object"; z.prop_name = pn; }
            }
            near_log(z, best, src, what, t);
            const bool press = sw::step(z.st, best, t, s);
            if (press) do_press(pawn, z, best, src, what, item_side);
            // the hand that pressed keeps its grip from the game until it backs off (no second toggle from E)
            if (!z.st.armed && z.press_side >= 0 && z.press_side < 2) hold_[z.press_side] = true;
            if (z.st.armed) z.press_side = -1;
        }
    }

    // True while this hand is on a switch it just pressed (its grip must not also send the game's E).
    bool hand_on_switch(int side) const { return s.on && s.grip_block && hold_[side & 1]; }

private:
    struct Zone {
        API::UObject* actor = nullptr;
        API::UObject* comp = nullptr;
        int kind = 0;
        sw::State st;
        V3 prev_c{}; double prev_t = -1;
        bool is_near = false; double near_t = -1e9;
        int press_side = -1;
        std::vector<API::UObject*> props_in;   // loose objects touching it last tick (they count without speed)
        std::string prop_name;
    };
    std::vector<Zone> zones_;
    std::vector<int> counts_;
    API::UObject* pawn_ = nullptr;
    API::UObject *ksl_ = nullptr, *gps_ = nullptr;
    API::UClass* cls_[kNumKinds] = {};
    double list_t_ = -1e9;
    bool hold_[2] = {false, false};

    static sw::V sv(V3 v) { return {v.x, v.y, v.z}; }
    static V3 vs(sw::V v) { return {v.x, v.y, v.z}; }
    static float len3(const float e[3]) { return std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); }
    // Object property by name, case-insensitive like UE's FName. UEVR compares the exact text, and an FName keeps the
    // casing it was first made with: lightswitch_C's component is "cube" in this game (SDK dump: 19 classes have
    // "* cube;"), so the lookup of "Cube" failed and no light switch ever got a press area (run 2026-12-02_00-45-13:
    // "light switch 42 ... 0 press areas within 6 m").
    static API::UObject* prop(API::UObject* o, const wchar_t* n) {
        if (!alive(o)) return nullptr;
        if (auto* pp = o->get_property_data<API::UObject*>(n)) return *pp;
        for (API::UStruct* c = o->get_class(); c != nullptr; c = c->get_super())
            for (API::FField* f = c->get_child_properties(); f != nullptr; f = f->get_next()) {
                auto* fn = f->get_fname();
                if (fn != nullptr && _wcsicmp(fn->to_string().c_str(), n) == 0)
                    return *(API::UObject**)((uint8_t*)o + ((API::FProperty*)f)->get_offset());
            }
        return nullptr;
    }
    static std::string name(API::UObject* o) { return grabgame::GrabGlue::name_pub(o); }
    void say(const std::string& m) { if (s.log && event) event("switches: " + m); }

    API::UObject* cdo(API::UObject*& slot, const wchar_t* path) {
        if (slot == nullptr) { auto* c = API::get()->find_uobject<API::UClass>(path); if (c != nullptr) slot = c->get_class_default_object(); }
        return slot;
    }
    API::UObject* ksl() { return cdo(ksl_, L"Class /Script/Engine.KismetSystemLibrary"); }
    API::UObject* gps() { return cdo(gps_, L"Class /Script/Engine.GameplayStatics"); }

    static API::UObject* root_prim(API::UObject* a) {
        Call c(a, L"K2_GetRootComponent");
        API::UObject* r = nullptr;
        return c.run() && c.get(L"ReturnValue", r) && alive(r) ? r : nullptr;
    }
    static API::UObject* owner(API::UObject* comp) {
        Call c(comp, L"GetOwner");
        API::UObject* a = nullptr;
        return c.run() && c.get(L"ReturnValue", a) ? a : nullptr;
    }
    static API::UObject* parent_actor(API::UObject* a) {
        Call c(a, L"GetParentActor");
        API::UObject* p = nullptr;
        return alive(a) && c.run() && c.get(L"ReturnValue", p) ? p : nullptr;
    }

    // Oriented box of a component's local bounds.
    static bool box_of(API::UObject* comp, sw::Box& b) {
        using H = handmesh::HandMeshes;
        // GetLocalBounds exists only on StaticMeshComponent (SDK dump: UStaticMeshComponent). A BoxComponent (red garage
        // button Box, cargo lift buttons) has no such function, so it gave no press area (run 2026-12-02_01-10-26:
        // light switches pressed, garage button never): its box is GetUnscaledBoxExtent around its own origin.
        V3 mn{}, mx{}, loc, fx, fy, fz, sc;
        Call c(comp, L"GetLocalBounds");
        if (c.ok()) {
            if (!c.run() || !c.get(L"Min", mn) || !c.get(L"Max", mx)) return false;
        } else {
            Call e(comp, L"GetUnscaledBoxExtent");
            V3 ex{};
            if (!e.run() || !e.get(L"ReturnValue", ex)) return false;
            mn = V3{} - ex; mx = ex;
        }
        if (!H::vec_call(comp, L"K2_GetComponentLocation", loc) || !H::vec_call(comp, L"GetForwardVector", fx)
            || !H::vec_call(comp, L"GetRightVector", fy) || !H::vec_call(comp, L"GetUpVector", fz)
            || !H::vec_call(comp, L"K2_GetComponentScale", sc)) return false;
        b = sw::box_from(sv(mn), sv(mx), sv(loc), sv(fx), sv(fy), sv(fz), sv(sc));
        return b.e[0] + b.e[1] + b.e[2] > 0.01f;
    }
    // Closest point on a component's collision (simple shapes; -1 from the engine = none).
    static bool coll_point(API::UObject* comp, sw::V p, sw::V& out) {
        Call c(comp, L"GetClosestPointOnCollision");
        V3 q{}; float d = -1;
        if (!c.set(L"Point", vs(p)) || !c.run() || !c.get(L"ReturnValue", d) || d < 0 || !c.get(L"OutPointOnBody", q)) return false;
        out = sv(q);
        return true;
    }
    // Switch box to an object: its collision; its mesh box if it has none we can measure.
    float shape_dist(const sw::Box& b, API::UObject* comp, float reach) {
        sw::V first;
        if (coll_point(comp, b.c, first)) {
            if (sw::dist(b, first) > reach + 50.f) return 1e9f;   // far: skip the rounds
            return sw::dist_shape(b, [comp](sw::V p, sw::V& o) { return coll_point(comp, p, o); }, first);
        }
        sw::Box ob;
        return box_of(comp, ob) ? box_box(b, ob) : 1e9f;
    }
    static float box_box(const sw::Box& b, const sw::Box& o) {
        return sw::dist_shape(b, [&o](sw::V p, sw::V& q) { q = sw::closest(o, p); return true; }, o.c);
    }

    // Loose physics objects at the switch. Moving ones (relative to the switch) count; one already touching keeps
    // counting until it leaves, so a box resting on a switch after pressing it doesn't let it re-arm.
    float props_dist(API::UObject* pawn, Zone& z, const sw::Box& b, float reach, V3 zv, std::initializer_list<API::UObject*> skip, std::string& pn) {
        Call c(ksl(), L"SphereOverlapComponents");
        static uint8_t types[1] = {3};   // lib_obj_C.obj_phys: the game's physics-object type query
        handmesh::TArr<uint8_t> ta{types, 1, 1};
        API::UObject* ign[1] = {pawn};
        handmesh::TArr<API::UObject*> ia{ign, 1, 1};
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        API::UObject* none = nullptr;
        std::vector<API::UObject*> now;
        float best = 1e9f;
        bool ok = c.ok() && c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", vs(b.c)) && c.set(L"SphereRadius", reach)
            && c.set(L"ObjectTypes", ta) && c.set(L"ComponentClassFilter", none) && c.set(L"ActorsToIgnore", ia) && c.set(L"OutComponents", out);
        if (ok && c.run() && c.get(L"OutComponents", out)) {
            API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
            for (int i = 0; i < out.num; ++i) {
                API::UObject* comp = out.data[i];
                if (!alive(comp)) continue;
                API::UObject* a = owner(comp);
                if (a == nullptr || a == z.actor || parent_actor(a) == z.actor) continue;   // the lift's own parts
                bool sk = false;
                for (auto* x : skip) if (x != nullptr && a == x) sk = true;   // carried item / hand tool: counted above
                if (sk) continue;
                const bool was = std::find(z.props_in.begin(), z.props_in.end(), comp) != z.props_in.end();
                if (!was) {
                    Call v(comp, L"GetPhysicsLinearVelocity");   // BoneName = None (zeroed)
                    V3 vel{};
                    if (!v.run() || !v.get(L"ReturnValue", vel)) continue;
                    const V3 rel = vel - zv;
                    if (rel.dot(rel) < s.prop_speed * s.prop_speed) continue;
                }
                const float d = shape_dist(b, comp, reach);
                if (d <= s.touch_cm + s.rearm_cm) now.push_back(comp);
                if (d < best) { best = d; pn = name(a); }
            }
        }
        z.props_in.swap(now);
        return best;
    }

    void scan(API::UObject* pawn, V3 hd) {
        std::vector<Zone> old; old.swap(zones_);
        std::vector<int> counts(kNumKinds, 0);
        int in_range = 0;
        for (int k = 0; k < kNumKinds; ++k) {
            if (cls_[k] == nullptr) cls_[k] = API::get()->find_uobject<API::UClass>(kKinds[k].cls);   // loaded with the level
            if (cls_[k] == nullptr) continue;
            Call c(gps(), L"GetAllActorsOfClass");
            handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
            if (!c.set(L"WorldContextObject", pawn) || !c.set(L"ActorClass", cls_[k]) || !c.run() || !c.get(L"OutActors", out)) continue;
            API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
            for (int i = 0; i < out.num; ++i) {
                API::UObject* a = out.data[i];
                if (!alive(a)) continue;
                ++counts[k];
                for (const wchar_t* cn : kKinds[k].comps) {
                    if (cn == nullptr) continue;
                    API::UObject* comp = prop(a, cn);
                    V3 l;
                    if (!alive(comp) || !handmesh::HandMeshes::vec_call(comp, L"K2_GetComponentLocation", l)) continue;
                    const V3 d = l - hd;
                    if (d.dot(d) > 600.f * 600.f) continue;
                    Zone z; z.actor = a; z.comp = comp; z.kind = k;
                    for (auto& o : old) if (o.actor == a && o.comp == comp) { z = o; break; }
                    zones_.push_back(z);
                    ++in_range;
                }
            }
        }
        counts.push_back(in_range);   // log when the level's switches or the ones in range change
        if (counts != counts_) {
            counts_ = counts;
            std::string m = "in the level:";
            for (int k = 0; k < kNumKinds; ++k) { char b[80]; snprintf(b, sizeof b, " %s %d%s", kKinds[k].what, counts[k], k + 1 < kNumKinds ? "," : ""); m += b; }
            char b[80]; snprintf(b, sizeof b, "; %d press areas within 6 m", in_range);
            say(m + b);
        }
    }

    // State transitions only: something came within 15 cm of a switch without pressing it (why not, with numbers).
    void near_log(Zone& z, float d, int src, const char* what, double t) {
        if (d < 15.f && !z.is_near) {
            z.is_near = true;
            if (t - z.near_t > 2000 && d > s.touch_cm) {
                z.near_t = t;
                char b[240];
                snprintf(b, sizeof b, "%s %s %s is %.1f cm from %s %s (presses at %.1f cm)%s", src == 0 ? "left" : src == 1 ? "right" : "the",
                         what, src == 4 ? z.prop_name.c_str() : "", d, kKinds[z.kind].what, name(z.actor).c_str(), s.touch_cm,
                         z.st.armed ? "" : ", not armed: last press not backed off yet");
                say(b);
            }
        } else if (d > 20.f) z.is_near = false;
    }

    void do_press(API::UObject* pawn, Zone& z, float d, int src, const char* what, int item_side) {
        const int k = z.kind;
        const bool is_light = k == 0, is_lift = k == 3;
        const bool is_pc = k == kPcPower;
        const bool before = is_lift ? z.actor->get_bool_property(L"moving") : is_pc ? z.actor->get_bool_property(L"isOpened") : false;
        const bool pc_power = is_pc && z.actor->get_bool_property(L"powered"), pc_busy = is_pc && z.actor->get_bool_property(L"anim");
        Call c(z.actor, L"actionOptionIndex");   // the game's E on it (action 4 = Use, 8 = the computer's power); hit left empty (none of them read it)
        const uint8_t use = is_pc ? 8 : 4;
        const bool ok = c.set(L"player", pawn) && c.set(L"action", use) && c.set(L"lookAtComponent", z.comp) && c.run();
        z.press_side = src < 2 ? src : (src == 2 || src == 3) ? item_side : -1;
        std::string res;
        if (!ok) res = "the game's Use call was not found, nothing happened";
        else if (is_light) res = "the game toggled it (its lights, switch sound and on/off mesh)";
        else if (is_lift) res = before ? "the lift is already moving, the game ignores presses until it stops" : (z.actor->get_bool_property(L"moving") ? "the game sent the lift" : "the game did not move the lift");
        else if (k == 1) res = "the game plays the button press and runs the garage door";
        else if (is_pc) {
            sw::Box pb; const bool hb = box_of(z.comp, pb);
            char e[200];
            snprintf(e, sizeof e, "%s (computer was %s, base power %s; button box %.1f x %.1f x %.1f cm)",
                     !pc_power ? "no power to the computer: the game ignores the button" : pc_busy ? "the computer is still booting or shutting down: the game ignores the button"
                     : z.actor->get_bool_property(L"anim") ? (before ? "the game plays the shutdown sound and turns it off" : "the game plays the boot sound and turns it on") : "the game did not react",
                     before ? "on" : "off", pc_power ? "on" : "off", hb ? pb.e[0] * 2 : 0.f, hb ? pb.e[1] * 2 : 0.f, hb ? pb.e[2] * 2 : 0.f);
            res = e;
        }
        else res = "the game ran its linked triggers";
        char b[300];
        snprintf(b, sizeof b, "%s %s %s pressed %s %s (%.1f cm): %s", src == 0 ? "left" : src == 1 ? "right" : "the", what,
                 src == 4 ? z.prop_name.c_str() : "", kKinds[k].what, name(z.actor).c_str(), d, res.c_str());
        say(b);
        if (ok && s.haptic && z.press_side >= 0) {
            auto srcj = z.press_side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
            API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.03f, 120.f, std::clamp(s.haptic_amp, 0.f, 1.f), srcj);
        }
    }
};

}  // namespace swgame
