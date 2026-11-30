// VOTV VR: eating by bringing food to the mouth, game side (UEVR calls). Logic: eat.hpp.
//
// How the game eats (dumps, 2026-11-30): every edible prop (prop_food_C and subclasses, prop_cannedFood_C,
// prop_snack_C, prop_pizza_C, prop_popcorn_C, prop_jar_honey_C, prop_arirGamerYogur_C) eats on the interaction
// action Use (enum_interactionActions 4): getActionOptions returns [Use], and the hold-E list's useSelectedAction
// calls int_objects.actionOptionIndex(player, hitResult, action, hitComponent). prop_food_C then checks notEdible /
// too hot / too cold (hints), calls mainPlayer_C.addFood (plays the eat sound, raises save_food, out full: no bite
// when full), then used(): invRead_Uses -= 1, bitten(), and at 0 eaten() -> K2_DestroyActor. The flat game's other
// route is RMB with the food in the inventory hand (holdingActor_main -> playerHandUse_RMB), same code.
// VR: the hand holds food through the game's own carry (grabbing_actor, hand pickup). When that food's bounds stay
// within eat_mouth_cm of the mouth point, we make the same actionOptionIndex(Use) call, one bite per eat_bite_ms.
// The game does not let go of a carried prop it destroys, so before a bite that will use the food up (prop_food_C
// with invRead_Uses <= 1, or any other edible class, whose bite count we can't read) the hand drops it first
// (mainPlayer_C.dropGrabObject, the game's own drop).
#pragma once
#include <functional>
#include <string>

#include "eat.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "uevr/API.hpp"

namespace eatgame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;

class EatGlue {
public:
    eat::Settings s;
    std::function<void(const std::string&)> event;
    std::function<bool(handmesh::V3&, float&, float&)> head_rot;   // eye midpoint (world cm), yaw, pitch

    void tick(double t, int use_side, bool blocked) {
        API::UObject* pawn = s.on && !blocked ? API::get()->get_local_pawn(0) : nullptr;
        API::UObject* food = pawn ? obj(pawn, L"grabbing_actor") : nullptr;
        API::UObject* comp = pawn ? obj(pawn, L"grabbing_component") : nullptr;
        if (!alive(food) || !alive(comp) || !edible(food)) { biter_.reset(); near_ = false; return; }
        handmesh::V3 h; float yaw = 0, pitch = 0;
        if (!head_rot || !head_rot(h, yaw, pitch)) { biter_.reset(); return; }
        const eat::V m = eat::mouth({h.x, h.y, h.z}, yaw, pitch, s);
        float d = 1e9f;
        {
            Call c(ksl(), L"GetComponentBounds");
            handmesh::V3 o{}, e{}; float r = 0;
            if (c.ok() && c.set(L"Component", comp) && c.run() && c.get(L"Origin", o) && c.get(L"BoxExtent", e) && c.get(L"SphereRadius", r))
                d = grab::box_dist({m.x, m.y, m.z}, {o.x, o.y, o.z}, {e.x, e.y, e.z});
        }
        const bool at = d <= s.mouth_cm;
        if (at != near_) {
            near_ = at;
            if (s.log && event) { char b[200]; snprintf(b, sizeof b, "eat: %s %s the mouth (%.0f cm, limit %.0f cm)", name(food).c_str(), at ? "at" : "away from", d, s.mouth_cm); event(b); }
        }
        if (biter_.step(t, at, food, s)) bite(pawn, food, comp, use_side, d);
    }

private:
    eat::Biter biter_;
    bool near_ = false;
    API::UObject* ksl_ = nullptr;

    static API::UObject* obj(API::UObject* o, const wchar_t* n) { auto** p = o->get_property_data<API::UObject*>(n); return p ? *p : nullptr; }
    static std::string name(API::UObject* o) {
        if (!alive(o)) return "?";
        std::wstring w = o->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }
    API::UObject* ksl() {
        if (ksl_ == nullptr) {
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetSystemLibrary");
            if (cls != nullptr) ksl_ = cls->get_class_default_object();
        }
        return ksl_;
    }
    // The class or one of its parents is in the eat_foods list.
    bool edible(API::UObject* a) const {
        for (API::UStruct* c = a->get_class(); c != nullptr; c = c->get_super()) {
            std::wstring w = c->get_fname()->to_string();
            if (grab::in_list(s.foods, std::string(w.begin(), w.end()))) return true;
        }
        return false;
    }
    void bite(API::UObject* pawn, API::UObject* food, API::UObject* comp, int use_side, float d) {
        auto* uses_p = food->get_property_data<int32_t>(L"invRead_Uses");   // prop_food_C only
        const int uses = uses_p ? *uses_p : -1;
        const bool not_edible = uses_p != nullptr && food->get_bool_property(L"notEdible");
        const bool last = uses_p == nullptr || uses <= 1;
        auto* fp = pawn->get_property_data<float>(L"save_food");   // hunger bar, 0..100 (addFood: full at >= 100)
        const float before = fp ? *fp : -1;
        const bool full = before >= 100;
        const std::string nm = name(food);
        bool dropped = false;
        if (last && !not_edible && !full) { Call dg(pawn, L"dropGrabObject"); dropped = dg.run(); }
        Call c(food, L"actionOptionIndex");
        const uint8_t use = 4;   // enum_interactionActions::Use
        bool ok = c.ok() && c.set(L"player", pawn) && c.set(L"action", use) && c.set(L"lookAtComponent", comp);   // hit: zeroed
        ok = ok && c.run();
        const float after = fp ? *fp : -1;
        if (ok && after > before && s.haptic) {
            auto src = use_side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
            API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.08f, 80.f, s.haptic_amp, src);
        }
        if (s.log && event) {
            char b[300];
            const char* res = !ok ? "the game's Use call was not found"
                : after > before ? "the game ate it"
                : not_edible ? "the game says it is not edible"
                : full ? "the game says you are full"
                : "the game refused (too hot or too cold? see the game's hint)";
            snprintf(b, sizeof b, "eat: bite of %s at %.0f cm from the mouth, bites left before %d%s; hunger %.0f -> %.0f: %s",
                     nm.c_str(), d, uses, dropped ? ", last bite so the hand let go first" : "", before, after, res);
            event(b);
        }
    }
};

}  // namespace eatgame
