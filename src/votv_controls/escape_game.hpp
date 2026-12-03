// VOTV VR: a way out of any game screen that leaves you stuck (user 2026-12-02: a mini game paused the game, showed
// on the flat HUD and could not be used or closed; Alt+F4 was the only way out).
//
// Game side (dumps): every interactive screen opens through mainPlayer.setActiveInterface(widget, ...) (mainPlayer 6654)
// and closes through its own function: quitServer / exit (ui_serverMinigame), quit (ui_safe, ui_atm, ui_alarmClock),
// end (ui_FreeLayoutInventory); those all call setActiveInterface(None, "", false, self, ...) and, for the paused ones,
// SetGamePaused(false). So: hold B (1.5 s) while mainPlayer.activeInterface is set -> the screen's own close function;
// if after 0.5 s the game is still paused or the screen still active -> the same steps by hand (setActiveInterface(None),
// the widget collapsed, SetGamePaused(false)). The pause menu (ui_menu_C) is left alone.
#pragma once
#include <cstdio>
#include <functional>
#include <string>

#include "world_ui_game.hpp"

namespace worldui {

struct EscapeSettings {
    bool on = true;          // hud3d_escape
    float hold_ms = 1500;    // hud3d_escape_ms
};

class StuckEscape {
public:
    EscapeSettings s;
    std::function<void(const std::string&)> event;

    // b: the B button held this tick. Returns true while the hold is being used (keep B from the game).
    bool tick(API::UObject* pawn, bool b, double t) {
        if (!s.on || pawn == nullptr) { held_ = false; return false; }
        API::UObject* ai = grabgame::GrabGlue::obj_prop_pub(pawn, L"activeInterface");
        const bool have = alive(ai) && !is_menu(ai);
        if (stage_ == 1 && t >= check_t_) { stage_ = 0; check(pawn, target_); }
        if (!have || !b) { held_ = false; return have && b; }
        if (!held_) { held_ = true; down_t_ = t; fired_ = false; }
        if (!fired_ && t - down_t_ >= s.hold_ms) {
            fired_ = true;
            target_ = ai;
            const std::string name = HudParts::narrow(ai->get_class()->get_fname()->to_string());
            const bool paused = is_paused(pawn);
            const wchar_t* tried = nullptr;
            for (const wchar_t* fn : {L"quitServer", L"quit", L"exit", L"end"}) {
                Call c(ai, fn);
                if (c.ok()) { c.run(); tried = fn; break; }
            }
            log("escape: B held " + std::to_string((int)s.hold_ms) + " ms on " + name + (paused ? " (game paused)" : "")
                + (tried ? ": closed with its own " + HudParts::narrow(tried) + "()" : ": it has no close function, closing it by hand"));
            if (tried == nullptr) force(pawn, ai, name);
            else { stage_ = 1; check_t_ = t + 500; }
        }
        return true;
    }

private:
    bool held_ = false, fired_ = false;
    int stage_ = 0;
    double down_t_ = 0, check_t_ = 0;
    API::UObject* target_ = nullptr;
    void log(const std::string& m) { if (event) event(m); }
    static bool is_menu(API::UObject* w) {
        auto* c = w->get_class();
        return c != nullptr && c->get_fname()->to_string() == L"ui_menu_C";
    }
    static bool is_paused(API::UObject* pawn) {
        auto* gs = cdo_of(L"Class /Script/Engine.GameplayStatics");
        if (gs == nullptr) return false;
        Call c(gs, L"IsGamePaused");
        c.set(L"WorldContextObject", pawn);
        bool r = false;
        if (c.run()) c.get(L"ReturnValue", r);
        return r;
    }
    void check(API::UObject* pawn, API::UObject* w) {
        API::UObject* ai = grabgame::GrabGlue::obj_prop_pub(pawn, L"activeInterface");
        const bool still = alive(w) && ai == w;
        const bool paused = is_paused(pawn);
        if (!still && !paused) { log("escape: screen closed, game running"); return; }
        force(pawn, alive(w) ? w : nullptr, alive(w) ? HudParts::narrow(w->get_class()->get_fname()->to_string()) : std::string("screen"));
    }
    void force(API::UObject* pawn, API::UObject* w, const std::string& name) {
        API::UObject* ai = grabgame::GrabGlue::obj_prop_pub(pawn, L"activeInterface");
        if (w != nullptr && ai == w) {   // as the screens' own exit: setActiveInterface(None, "", false, self, false, false, false)
            Call c(pawn, L"setActiveInterface");
            c.set(L"activeInterface", (API::UObject*)nullptr); c.set(L"zoom", false); c.set(L"sentBy", w);
            c.set(L"ignoreZoom", false); c.set(L"isActiveINterface3D", false); c.set(L"showInterface", false);
            c.run();
        }
        if (w != nullptr) { Call v(w, L"SetVisibility"); v.set(L"InVisibility", (uint8_t)1); v.run(); }
        bool unpaused = false;
        if (is_paused(pawn)) {
            auto* gs = cdo_of(L"Class /Script/Engine.GameplayStatics");
            if (gs) { Call c(gs, L"SetGamePaused"); c.set(L"WorldContextObject", pawn); c.set(L"bPaused", false); c.run(); unpaused = !is_paused(pawn); }
        }
        log("escape: " + name + " closed by hand (active screen cleared, hidden" + (unpaused ? ", game unpaused)" : ")"));
    }
};

}  // namespace worldui
