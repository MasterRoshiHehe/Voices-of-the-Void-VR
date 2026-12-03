// VOTV VR: the delivery drone on the trigger, game side (UEVR calls).
//
// Bug (user 2026-12-03): "error no interface" when interacting with the drone in VR. Cause, from the dumps:
// the trigger is the game's LMB (fire). mainPlayer_C ubergraph 3FF4..474A: LMB with nothing carried (grabbing_actor
// invalid) and no drop key calls lookAtActor.playerUsedOn(self, hitResult, comp, holdingActor_main, ...) even when
// the inventory hand is empty. drone_C.playerUsedOn (ubergraph 3B85) then runs player.dropItem_mainhand(...) and
// inventoryComponent.addItemAsObject(droppedObject); with an empty hand droppedObject is None, and
// inventoryComponent.addItemAsObject 0005..0274 shows the hint "error no interface" (None has no int_save).
// So it is the game's own message for "left click on the drone with empty hands"; the flat game opens the drone
// with the hold-E list (drone_C.actionOptionIndex: action 4 = ui_FLI_inventory.begin(drone inventory) when
// canTakeoff, else the hint "The drone is in motion"; action 7 = drop the sack).
// VR: a trigger press aimed at the drone with nothing carried and nothing in the inventory hand makes that same
// actionOptionIndex(4) call instead of the left click (the press is swallowed). With an item in the inventory hand
// the left click still goes through: that is the game's "load this item into the drone".
#pragma once
#include <functional>
#include <string>

#include "grab_game.hpp"
#include "mapper.hpp"
#include "uevr/API.hpp"

namespace dronegame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;

struct Settings {
    bool on{true};   // drone_trigger_open
};

class DroneGlue {
public:
    Settings s;
    std::function<void(const std::string&)> event;

    // p: raw pad (before the mapper's left-handed swap). Swallows the fire trigger for a press it handles.
    void tick(votv::PadState& p, bool left_handed, float press, float release, bool trigger_overridden, bool blocked) {
        float& v = left_handed ? p.lt : p.rt;
        if (swallow_) {
            if (v <= release) swallow_ = false; else v = 0.f;
            return;
        }
        const bool down = v >= press;
        const bool edge = down && !down_;
        if (down) down_ = true; else if (v <= release) down_ = false;
        if (!edge || !s.on || blocked || trigger_overridden) return;
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr) return;
        API::UObject* drone = obj(pawn, L"lookAtActor");
        if (!alive(drone) || !is_drone(drone)) return;
        const std::string nm = name(drone);
        if (alive(obj(pawn, L"grabbing_actor")) || alive(obj(pawn, L"activeInterface"))) return;
        if (alive(obj(pawn, L"holdingActor_main"))) {
            if (event) event("drone: trigger on " + nm + " with an item in the inventory hand: left click passed (the game loads the item into the drone)");
            return;
        }
        Call c(drone, L"actionOptionIndex");
        const uint8_t open = 4;   // drone_C ubergraph 3A70: action 4 = open its inventory
        API::UObject* comp = obj(pawn, L"lookAtComponent");
        bool ok = c.ok() && c.set(L"player", pawn) && c.set(L"action", open);
        if (ok && comp != nullptr) c.set(L"lookAtComponent", comp);
        ok = ok && c.run();
        v = 0.f; swallow_ = true;
        const bool* can = drone->get_property_data<bool>(L"canTakeoff");
        if (event) event("drone: trigger on " + nm + " with empty hands: " + (!ok ? "actionOptionIndex not found, press swallowed (no left click, so no 'error no interface')"
                         : can != nullptr && !*can ? "asked the game to open it, the game says it is in motion"
                         : "opened its inventory (the game's Open action) instead of the left click that gives 'error no interface'"));
    }

private:
    bool down_ = false, swallow_ = false;
    static API::UObject* obj(API::UObject* o, const wchar_t* n) { auto** p = o->get_property_data<API::UObject*>(n); return p ? *p : nullptr; }
    static std::string name(API::UObject* o) {
        std::wstring w = o->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }
    static bool is_drone(API::UObject* a) {
        for (API::UStruct* c = a->get_class(); c != nullptr; c = c->get_super())
            if (c->get_fname()->to_string() == L"drone_C") return true;
        return false;
    }
};

}  // namespace dronegame
