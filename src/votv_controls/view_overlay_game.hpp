// VOTV VR: view overlays on the eyes, the game side (UEVR calls). Math and settings: view_overlay.hpp.
// Overlay list and plan: docs/VIEW-OVERLAYS.md.
//
// Build 1: the damage indicator (dumps umg/components/ui_damageIndicator, a part inside the always-on HUD ui_UI as
// ui_UI.umg_damageIndicator). It draws: dmg_right/left/up/down = red flash from the side you were hit (mat_dmgInd,
// scalar "alpha" = damage_<side>, which mainPlayer adds to on a hit, mainPlayer 7423-7487, and the widget fades by
// 1/7.5 per second), dmg_tunnel = red edges while hurt (mat_tunnel alpha = 1 - save_health/100; 1 when dead),
// dmg_heal = heal flash (mainPlayer 7974: damage_heal = 1, healOpacity; widget opacity lerp(0, healOpacity, heal^2)).
//
// How: the game's own instance keeps running untouched (mainPlayer writes into it as always) but is drawn at opacity 0
// through the 3D HUD framework's worldui::HudParts (part "umg_damageIndicator"), so it is gone from the flat HUD square. A second instance of the same widget class (WidgetBlueprintLibrary::Create)
// sits on a see-through WidgetComponent locked to the head (view_overlay.hpp place()), and each frame gets the game
// instance's values copied in. So the look is the game's own (same materials, same fades), only on the eyes.
// Nothing is hooked: plain property reads/writes and UFunction calls.
#pragma once
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>

#include "grab_game.hpp"
#include "uevr/API.hpp"
#include "view_overlay.hpp"
#include "world_ui_game.hpp"

namespace viewov {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;

class EyeOverlays {
public:
    DamageSettings ds;
    float dist_cm = 20, fov_w = 100, fov_h = 90;   // vov_dist / vov_fov_w / vov_fov_h
    std::function<void(const std::string&)> event;
    worldui::HudParts* parts = nullptr;   // hides/restores the flat copy (votv_controls.cpp hud_parts_)

    // Game thread, once per frame (on_pre_engine_tick).
    void tick(API::UObject* pawn) {
        game_tid_ = std::this_thread::get_id();
        if (alive(pawn) && pawn->get_property_data<float>(L"save_health") != nullptr && pawn != player_) {   // mainPlayer_C
            if (player_ != nullptr) reset("new player");   // the old one's components went with it
            player_ = pawn;
        }
        if (!alive(player_)) { if (player_ != nullptr) reset("player gone"); return; }

        API::UObject* ind = game_indicator();
        hide_flat(ds.on && !broken_, !ds.on ? "view overlays switched off" : broken_ ? "view overlays: eye copy failed" : "view overlays: damage red on the eyes");
        if (!ds.on) { show(false, "switched off"); return; }
        if (ind == nullptr) {
            if (!ind_missing_) { ind_missing_ = true; log("view overlays: game damage indicator not found (GameMode.playerInterface.umg_damageIndicator), nothing on the eyes yet"); }
            show(false, "no damage indicator");
            return;
        }
        if (ind_missing_) { ind_missing_ = false; log("view overlays: game damage indicator found, eye copy active"); }

        DamageState d;
        d.right = f(ind, L"damage_right"); d.left = f(ind, L"damage_left"); d.up = f(ind, L"damage_up"); d.down = f(ind, L"damage_down");
        d.heal = f(ind, L"damage_heal"); d.heal_opacity = f(ind, L"healOpacity");
        d.health = f(player_, L"save_health", 100.f);
        if (auto* dp = player_->get_property_data<bool>(L"dead")) d.dead = *dp;

        const bool want = damage_visible(d, ds);
        if (want && !ensure(ind)) { show(false, err_.c_str()); return; }
        if (!alive(mine_)) { show(false, "no copy"); return; }

        // copy the game's values into the copy on the eyes (its own Tick fades them the same way in between)
        put(mine_, L"damage_right", d.right); put(mine_, L"damage_left", d.left);
        put(mine_, L"damage_up", d.up); put(mine_, L"damage_down", d.down);
        put(mine_, L"damage_heal", d.heal);
        put(mine_, L"healOpacity", ds.heal ? d.heal_opacity * ds.heal_k : 0.f);
        const float hit = ds.hit ? ds.hit_k : 0.f, tun = ds.tunnel ? ds.tunnel_k : 0.f;
        if (hit != set_hit_ || tun != set_tun_) {
            for (auto* n : {L"dmg_right", L"dmg_left", L"dmg_up", L"dmg_down"}) opacity(obj(mine_, n), hit);
            opacity(obj(mine_, L"dmg_tunnel"), tun);
            set_hit_ = hit; set_tun_ = tun;
            char b[160];
            snprintf(b, sizeof b, "view overlays (effective on the eyes): hit flash %.0f%%, low-health edges %.0f%%, heal flash %.0f%%",
                     hit * 100, tun * 100, (ds.heal ? ds.heal_k : 0.f) * 100);
            log(b);
        }

        char why[200];
        snprintf(why, sizeof why, "hit right/left/up/down %.2f/%.2f/%.2f/%.2f, health %.0f, heal %.2f%s",
                 d.right, d.left, d.up, d.down, d.health, d.heal, d.dead ? ", dead" : "");
        show(want, why);

        // Fallback when the eye-view callback doesn't run on this thread: place from last frame's eyes (1 frame late).
        if (shown_ && cb_off_thread_ && have_pose_) place_now(pose_eye_, pose_rot_);
    }

    // UEVR's eye-view callback, once both eyes of this frame are known (eye midpoint + view rotation).
    void on_views(V3 eye, Rot view) {
        pose_eye_ = eye; pose_rot_ = view; have_pose_ = true;
        if (game_tid_ == std::thread::id{}) return;   // no frame tick seen yet
        const bool same = std::this_thread::get_id() == game_tid_;
        if (!place_logged_) {
            place_logged_ = true;
            log(same ? "view overlays: placed in the eye-view callback on the game thread (same frame as the picture)"
                     : "view overlays: eye-view callback is on another thread; placing once per frame from the last eye view instead (one frame late)");
        }
        cb_off_thread_ = !same;
        if (same && shown_) place_now(eye, view);
    }

    // Player gone / replaced: its components went with it (the flat copy's hiding is per HUD, kept by HudParts).
    void reset(const char* why) {
        log(std::string("view overlays: reset (") + why + ")");
        comp_ = mine_ = nullptr; player_ = nullptr; shown_ = false; made_w_ = made_h_ = 0;
        set_hit_ = set_tun_ = -1; broken_ = false; last_err_.clear();
    }

private:
    static constexpr int kPxW = 1920, kPxH = 1080;   // the game's HUD layout size (ui_UI is laid out at 1080p)

    API::UObject* player_ = nullptr;
    API::UObject* comp_ = nullptr;
    API::UObject* mine_ = nullptr;
    bool ind_missing_ = false;
    bool shown_ = false, broken_ = false;   // broken_: the eye copy could not be made, flat one stays
    float set_hit_ = -1, set_tun_ = -1;
    float made_w_ = 0, made_h_ = 0;
    std::string err_, last_err_;
    std::thread::id game_tid_{};
    bool cb_off_thread_ = false, place_logged_ = false, have_pose_ = false;
    V3 pose_eye_{}; Rot pose_rot_{};

    void log(const std::string& m) { if (event) event(m); }

    static float f(API::UObject* o, const wchar_t* n, float def = 0.f) {
        auto* p = o ? o->get_property_data<float>(n) : nullptr;
        return p ? *p : def;
    }
    static void put(API::UObject* o, const wchar_t* n, float v) {
        if (auto* p = o ? o->get_property_data<float>(n) : nullptr) *p = v;
    }
    static API::UObject* obj(API::UObject* o, const wchar_t* n) {
        auto* p = alive(o) ? o->get_property_data<API::UObject*>(n) : nullptr;
        return (p && alive(*p)) ? *p : nullptr;
    }
    static bool opacity(API::UObject* w, float v) {
        if (!alive(w)) return false;
        Call c(w, L"SetRenderOpacity"); c.set(L"InOpacity", v);
        return c.run();
    }

    // mainPlayer.GameMode.playerInterface.umg_damageIndicator (the game's own instance). "GameMode", not "gamemode": UEVR
    // matches the name table's spelling exactly (UE4SS dump: mainPlayer_C:GameMode; the BP dump prints it lowercase).
    API::UObject* game_indicator() const {
        return obj(obj(obj(player_, L"GameMode"), L"playerInterface"), L"umg_damageIndicator");
    }

    void hide_flat(bool hide, const char* who) {
        if (parts != nullptr) parts->set(L"umg_damageIndicator", hide, who);
    }

    void show(bool on, const char* why) {
        if (on == shown_) return;
        shown_ = on;
        if (alive(comp_)) { Call a(comp_, L"SetVisibility"); a.set(L"bNewVisibility", on); a.set(L"bPropagateToChildren", false); a.run(); }
        log(std::string("view overlays: damage overlay on the eyes ") + (on ? "shown (" : "hidden (") + why + ")");
    }

    struct alignas(16) Xf { float q[4]; float t[3]; float p0; float s[3]; float p1; };
    API::UObject* add_component(const wchar_t* cls_name) {
        auto* cls = API::get()->find_uobject<API::UClass>(cls_name);
        if (cls == nullptr) return nullptr;
        Call c(player_, L"AddComponentByClass");
        const Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
        c.set(L"Class", (API::UObject*)cls); c.set(L"bManualAttachment", true);
        c.set(L"RelativeTransform", id); c.set(L"bDeferredFinish", true);
        if (!c.run()) return nullptr;
        API::UObject* out = nullptr;
        c.get(L"ReturnValue", out);
        return out;
    }
    template <class T> static bool prop(API::UObject* o, const wchar_t* n, T v) {
        auto* p = o->get_property_data<T>(n);
        if (p == nullptr) return false;
        *p = v;
        return true;
    }
    bool fail(const std::string& why) {
        err_ = why; broken_ = true;
        if (err_ != last_err_) { last_err_ = err_; log("view overlays: can't show the damage overlay on the eyes: " + why + " (the flat HUD copy is shown again)"); }
        return false;
    }

    bool ensure(API::UObject* ind) {
        if (!alive(comp_)) {
            comp_ = add_component(L"Class /Script/UMG.WidgetComponent");
            if (comp_ == nullptr) return fail("AddComponentByClass(WidgetComponent) failed");
            struct IP { int32_t x, y; };
            // Space World 0, BlendMode Transparent 2 (soft edges), one-sided, drawn after other see-through things.
            // Written before FinishAddComponent: materials are picked when it registers (world_ui_game.hpp).
            const bool ok = prop<uint8_t>(comp_, L"Space", 0) && prop<uint8_t>(comp_, L"BlendMode", 2)
                            && prop<bool>(comp_, L"bIsTwoSided", false) && prop<IP>(comp_, L"DrawSize", IP{kPxW, kPxH})
                            && prop<bool>(comp_, L"TickWhenOffscreen", false) && prop<int32_t>(comp_, L"TranslucencySortPriority", 1000);
            Call fin(player_, L"FinishAddComponent");
            const Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
            fin.set(L"Component", comp_); fin.set(L"bManualAttachment", true); fin.set(L"RelativeTransform", id);
            if (!fin.run()) { comp_ = nullptr; return fail("FinishAddComponent(WidgetComponent) failed"); }
            { Call a(comp_, L"SetAbsolute"); a.set(L"bNewAbsoluteLocation", true); a.set(L"bNewAbsoluteRotation", true); a.set(L"bNewAbsoluteScale", true); a.run(); }
            { Call a(comp_, L"SetCollisionEnabled"); a.set(L"NewType", (uint8_t)0); a.run(); }
            { Call a(comp_, L"SetCastShadow"); a.set(L"NewCastShadow", false); a.run(); }
            { Call a(comp_, L"SetVisibility"); a.set(L"bNewVisibility", false); a.set(L"bPropagateToChildren", false); a.run(); }
            shown_ = false; made_w_ = made_h_ = 0;
            log(std::string("view overlays: eye quad made (WidgetComponent, see-through, no collision, draw ") + std::to_string(kPxW) + "x"
                + std::to_string(kPxH) + ")" + (ok ? "" : ", some properties not found"));
        }
        if (!alive(mine_)) {
            auto* lib_cls = API::get()->find_uobject<API::UClass>(L"Class /Script/UMG.WidgetBlueprintLibrary");
            auto* lib = lib_cls ? lib_cls->get_class_default_object() : nullptr;
            if (lib == nullptr) return fail("WidgetBlueprintLibrary not found");
            Call c(lib, L"Create");
            c.set(L"WorldContextObject", player_);
            c.set(L"WidgetType", (API::UObject*)ind->get_class());
            c.set(L"OwningPlayer", obj(player_, L"Controller"));
            if (!c.run()) return fail("WidgetBlueprintLibrary.Create not found");
            API::UObject* w = nullptr;
            c.get(L"ReturnValue", w);
            if (!alive(w)) return fail("Create(ui_damageIndicator_C) returned nothing");
            Call sw(comp_, L"SetWidget"); sw.set(L"Widget", w);
            if (!sw.run()) return fail("WidgetComponent.SetWidget not found");
            mine_ = w; set_hit_ = set_tun_ = -1;
            log("view overlays: own copy of the damage indicator made and put on the eye quad");
        }
        err_.clear();
        return true;
    }

    void place_now(V3 eye, Rot view) {
        if (!alive(comp_)) return;
        const Placement p = place(eye, view, dist_cm, fov_w, fov_h);
        struct F3 { float x, y, z; };
        Call c(comp_, L"K2_SetWorldLocationAndRotation");
        c.set(L"NewLocation", F3{p.c.x, p.c.y, p.c.z});
        c.set(L"NewRotation", p.r);
        c.set(L"bSweep", false);
        c.set(L"bTeleport", true);
        c.run();
        if (p.w != made_w_ || p.h != made_h_) {   // 1 widget px = 1 local unit: scale Y by width, Z by height
            made_w_ = p.w; made_h_ = p.h;
            Call sc(comp_, L"SetWorldScale3D");
            sc.set(L"NewScale", F3{1.f, p.w / kPxW, p.h / kPxH});
            sc.run();
            char b[160];
            snprintf(b, sizeof b, "view overlays: eye quad %.0f x %.0f cm at %.0f cm (fills %.0f x %.0f degrees)", p.w, p.h, dist_cm, fov_w, fov_h);
            log(b);
        }
    }
};

}  // namespace viewov
