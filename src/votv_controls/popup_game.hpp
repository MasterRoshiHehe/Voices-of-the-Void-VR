// VOTV VR: object pop-ups on a world panel at their object (3D HUD step 7, method A in docs/HUD-INVENTORY.md):
// the safe's dial, the ATM, the table alarm clock.
//
// Game side (dumps): each is created once by mainGamemode and kept in the viewport (A78F atm, A8FA ui_safe,
// A86B ui_alarmClock, AddToViewport(1)). Opening: ui_safe.enter(safe) (prop_safeDoor 0138), ui_atm.open(atm),
// ui_alarmClock.enter(clock) (prop_tableclock 0479) -> mainPlayer.setActiveInterface(self, ...) and SetVisibility(4);
// quit() -> setActiveInterface(None, ...), SetVisibility(1). Escape -> quit() (their OnKeyUp). So the open one is
// mainPlayer.activeInterface, and the object it belongs to is the widget's safe / atm / tableclock variable.
// Inputs: safe dial = mouse wheel (OnMouseWheel: the laser's stick), ATM = buttons, alarm clock hands = dragged with
// the mouse read from GetMousePositionOnViewport (Tick 00C9): the real mouse follows the laser there.
#pragma once
#include <cstdio>
#include <functional>
#include <string>

#include "hand_mesh.hpp"
#include "minigame_game.hpp"
#include "world_ui_game.hpp"

namespace worldui {

struct PopupSettings {
    bool on = true;          // hud3d_pop: pop-ups at their objects (off: flat HUD as before)
    float width_cm = 50;     // hud3d_pop_size
    float toward_cm = 35;    // hud3d_pop_toward: from the object towards your eyes
    float min_cm = 40;       // never closer to the eyes than this
    bool any = true;         // hud3d_pop_any: every other screen the game opens on the flat HUD goes on a panel too
};

class Popups {
public:
    PopupSettings s;
    std::function<void(const std::string&)> event;

    bool hosting(const Host& h) const {
        if (!h.showing()) return false;
        for (auto& k : kinds_) if (h.what() == k.what) return true;
        return h.what() == kGeneric.what;
    }

    void tick(API::UObject* pawn, bool have_eye, handmesh::V3 eye, Host& host) {
        const Kind* kind = nullptr;
        API::UObject* w = nullptr;
        if (pawn != nullptr && s.on && have_eye) {
            auto* ai = grabgame::GrabGlue::obj_prop_pub(pawn, L"activeInterface");
            auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
            if (alive(ai) && alive(gm))
                for (auto& k : kinds_)
                    if (grabgame::GrabGlue::obj_prop_pub(gm, k.gm_prop) == ai) { kind = &k; w = ai; break; }
            // Any other screen the game opens as the active interface while it sits on the flat HUD (a mini game not
            // listed above, a machine's panel...): on a panel at the looked-at point, so nothing interactive is ever
            // stuck on the face-locked HUD. Left out: the inventory (the bag places it), the pause menu, the server
            // mini games (MiniGames), and screens already in the world (computers: not in the viewport).
            if (kind == nullptr && s.any && alive(ai) && ai->get_class() != nullptr) {
                const std::wstring cls = ai->get_class()->get_fname()->to_string();
                const bool skip = cls == L"ui_FreeLayoutInventory_C" || cls == L"ui_menu_C" || cls == L"ui_serverMinigame_C";
                bool in_vp = host.hosted() == ai;
                if (!skip && !in_vp) { struct { bool r; } q{false}; Call c(ai, L"IsInViewport"); if (c.run()) c.get(L"ReturnValue", q.r); in_vp = q.r; }
                if (!skip && in_vp) { kind = &kGeneric; w = ai; }
                if (!skip && !in_vp && ai != logged_skip_) { logged_skip_ = ai; if (event) event("pop-up: " + HudParts::narrow(cls) + " is active but not on the flat HUD (already in the world), left alone"); }
            }
            // Screens that open without becoming the active interface (mainGamemode creates ~20 at start and only
            // switches their visibility, e.g. ui_pryingCrowbar AAE4, ui_boltMinigameTest): a gamemode widget that is
            // shown and in the viewport, other than the always-on HUD pieces.
            if (kind == nullptr && s.any) {
                if (t_scan_ <= 0) { t_scan_ = 4; shown_gm_ = visible_gm_widget(gm, host); } else --t_scan_;
                if (alive(shown_gm_)) { kind = &kGeneric; w = shown_gm_; }
            }
        }
        if (kind == nullptr) {
            if (hosting(host)) host.hide(!s.on ? "pop-ups at objects turned off" : "pop-up closed");
            open_ = nullptr;
            return;
        }
        if (w != open_) {
            open_ = w;
            const V3 e{eye.x, eye.y, eye.z};
            auto* obj = kind->obj_prop ? grabgame::GrabGlue::obj_prop_pub(w, kind->obj_prop) : nullptr;
            handmesh::V3 op;
            V3 c;
            const char* at = "";
            if (alive(obj) && handmesh::HandMeshes::vec_call(obj, L"K2_GetActorLocation", op)) {
                const V3 o{op.x, op.y, op.z};
                V3 to = e - o;
                const float d = to.len();
                if (d > 1.f) to = to * (1.f / d);
                c = o + to * std::min(s.toward_cm, d * 0.6f);
                at = "at its object";
            } else {
                auto* pr = grabgame::GrabGlue::obj_prop_pub(pawn, L"lookatBox");   // the thing looked at when it opened
                handmesh::V3 lp;
                if (alive(pr) && handmesh::HandMeshes::vec_call(pr, L"K2_GetComponentLocation", lp)) { c = {lp.x, lp.y, lp.z}; at = "at the looked-at point (object not found)"; }
                else { c = e + V3{60, 0, -10}; at = "in front (no object, no look point)"; }
            }
            V3 fe = c - e;
            if (fe.len() < s.min_cm) c = e + (fe.len() > 1.f ? fe * (1.f / fe.len()) : V3{1, 0, 0}) * s.min_cm;
            const float h = s.width_cm * (float)host.s.px_h / (float)std::max(1, host.s.px_w);
            frame_ = facing(c, e, s.width_cm, h, true);
            char b[200];
            snprintf(b, sizeof b, "pop-up: %s (%s) on a %.0f cm panel %s, %.0f cm from the eyes", kind->what,
                     HudParts::narrow(w->get_class()->get_fname()->to_string()).c_str(), s.width_cm, at, (c - e).len());
            if (event) event(b);
            logged_mouse_ = false;
        }
        host.show(pawn, w, 1, frame_, kind->what);   // z-order 1: as mainGamemode added them
        if (hosting(host) && kind->mouse) {
            int32_t x = 0, y = 0;
            if (mouse_to_laser(pawn, host, false, x, y) && !logged_mouse_) {
                logged_mouse_ = true;
                if (event) event(std::string("pop-up: real mouse follows the laser on the ") + kind->what + " (it reads the mouse itself)");
            }
        }
    }

private:
    struct Kind { const wchar_t* gm_prop; const wchar_t* obj_prop; const char* what; bool mouse; };
    static constexpr Kind kinds_[3] = {
        {L"ui_safe", L"safe", "safe", false},
        {L"atm", L"atm", "ATM", false},
        {L"ui_alarmClock", L"tableclock", "alarm clock", true},
    };
    static constexpr Kind kGeneric{nullptr, nullptr, "game screen", true};
    int t_scan_ = 0;
    API::UObject* shown_gm_ = nullptr;
    static bool vis_on(API::UObject* w) { auto* v = w->get_property_data<uint8_t>(L"Visibility"); return v && (*v == 0 || *v == 3 || *v == 4); }
    API::UObject* visible_gm_widget(API::UObject* gm, const Host& host) {
        if (!alive(gm)) return nullptr;
        static const wchar_t* kSkip[] = {L"ui_UI_C", L"ui_hints_C", L"ui_hovertextPropHealth_C", L"ui_menu_C", L"ui_FreeLayoutInventory_C",
                                         L"ui_serverMinigame_C", L"ui_subtitles_C", L"ui_quicksave_C", L"ui_damageIndicator_C", L"ui_signalName_C"};
        for (API::FField* f = gm->get_class()->get_child_properties(); f != nullptr; f = f->get_next()) {
            auto* fn = f->get_fname();
            if (fn == nullptr) continue;
            auto* w = grabgame::GrabGlue::obj_prop_pub(gm, fn->to_string().c_str());
            if (!alive(w) || w->get_class() == nullptr) continue;
            const std::wstring cls = w->get_class()->get_fname()->to_string();
            if (cls.rfind(L"ui_", 0) != 0) continue;
            bool skip = false;
            for (auto* k : kSkip) if (cls == k) { skip = true; break; }
            if (skip || !vis_on(w)) continue;
            if (host.hosted() == w) return w;
            struct { bool r; } q{false};
            Call c(w, L"IsInViewport");
            if (c.run()) c.get(L"ReturnValue", q.r);
            if (q.r) return w;
        }
        return nullptr;
    }
    API::UObject* open_ = nullptr;
    API::UObject* logged_skip_ = nullptr;
    Frame frame_;
    bool logged_mouse_ = false;
};

}  // namespace worldui
