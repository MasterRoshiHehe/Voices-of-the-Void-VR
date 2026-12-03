// Laser on the main (middle) computer's own screen while the hands are not on its keyboard (user 2026-12-03:
// "navigate the middle computer with my laser pointer if my hands aren't on its keyboard").
//
// How the game does it (dumps): laptop_C.enter -> mainPlayer.Enter Interface(ui_laptop_C, shown on laptop.screen, a
// WidgetComponent). Mouse input reaches that screen only through mainPlayer.WidgetInteraction (InteractionSource Mouse =
// the mouse ray from the locked camera): any key while activeInterface is set -> WidgetInteraction.SetFocus +
// PressPointerKey(key) (mainPlayer EE72..EEC8), wheel axis -> ScrollWheel (9A94). ui_laptop draws its own cursor at
// WidgetInteraction.GetLastHitResult relative to laptop.screenCorner (ui_laptop 2805..2C82).
// So the mod switches that same component to Custom hits and feeds it where the laser meets the screen: the right
// trigger (mapper "fire" = left mouse button) and the stick wheel then act where the laser points, through the game's
// own path, and the game's cursor follows the laser. Back to Mouse as soon as the laser stops.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "world_ui_game.hpp"

namespace pclaser {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using worldui::V3;

struct Settings {
    bool on = true;        // pc_laser: laser at the main computer while the hands are off its keyboard
    float reach = 200;     // pc_laser_reach (cm)
};

class Laser {
public:
    Settings s;
    std::function<void(const std::string&)> event;
    bool active() const { return custom_; }        // the game's widget pointer follows the laser
    bool on_screen() const { return on_screen_; }

    // want: sat at the main computer (ui_laptop_C) with the hands off its keyboard. side: the laser hand.
    void tick(API::UObject* pawn, bool want, int side, worldui::Host& host) {
        if (!want || !s.on || pawn == nullptr) { stop(!s.on ? "switched off in the menu" : "hands on the keyboard or left the computer", host); return; }
        API::UObject* wi = grabgame::GrabGlue::obj_prop_pub(pawn, L"WidgetInteraction");
        API::UObject* ui = grabgame::GrabGlue::obj_prop_pub(pawn, L"activeInterface");
        API::UObject* pc = ui ? grabgame::GrabGlue::obj_prop_pub(ui, L"laptop") : nullptr;
        API::UObject* scr = pc ? grabgame::GrabGlue::obj_prop_pub(pc, L"screen") : nullptr;
        worldui::Frame f;
        if (!alive(wi) || !alive(scr) || !frame(scr, f)) {
            if (!warned_) { warned_ = true; say(std::string("pc laser: no laser, ") + (!alive(wi) ? "player WidgetInteraction" : !alive(scr) ? "ui_laptop.laptop.screen" : "screen size") + " not found"); }
            stop("screen not found", host); return;
        }
        V3 p, d;
        if (!host.beam_ray(pawn, side, p, d)) { stop("no laser beam (a world screen has it)", host); return; }
        if (f.n.dot(d) > 0) f.n = f.n * -1.f;   // the plane is all hit() needs from n; widget u/v keep the game's sides
        float u = 0, v = 0, dist = 0; V3 w;
        const bool on_scr = worldui::hit(f, p, d, s.reach, u, v, w, dist, 0.15f);
        if (on_scr) {   // just past the edge: the cursor stays on the edge (no jump to the corner)
            u = std::clamp(u, 0.002f, 0.998f); v = std::clamp(v, 0.002f, 0.998f);
            w = f.c + f.r * ((u - 0.5f) * f.w) - f.u * ((v - 0.5f) * f.h);
        }
        if (!custom_ || wi != wi_) {
            auto* src = wi->get_property_data<uint8_t>(L"InteractionSource");
            if (src == nullptr) { if (!warned_) { warned_ = true; say("pc laser: InteractionSource not found, no laser"); } return; }
            wi_ = wi; orig_src_ = *src; *src = 3;   // EWidgetInteractionSource::Custom
            custom_ = true;
            char b[200];
            snprintf(b, sizeof b, "pc laser on: %s hand points at the main computer (game pointer source %d -> custom; screen %.0f x %.0f cm)",
                     side ? "right" : "left", (int)orig_src_, f.w, f.h);
            say(b);
        }
        set_hit(wi, on_scr ? &w : nullptr, pc, scr, f.n, p, p + d * s.reach);
        host.beam_show(true, on_scr ? dist : 60.f);
        if (on_scr != on_screen_) {
            on_screen_ = on_scr;
            char b[160];
            if (on_scr) snprintf(b, sizeof b, "pc laser: on the screen at %.0f%% across, %.0f%% down, %.0f cm away (trigger = click, stick = wheel)", u * 100, v * 100, dist);
            else snprintf(b, sizeof b, "pc laser: off the screen");
            say(b);
        }
    }

    void stop(const char* why, worldui::Host& host) {
        if (!custom_) return;
        if (alive(wi_)) {
            set_hit(wi_, nullptr, nullptr, nullptr, V3{1, 0, 0}, V3{}, V3{});
            if (auto* src = wi_->get_property_data<uint8_t>(L"InteractionSource")) *src = orig_src_;
        }
        custom_ = on_screen_ = false; wi_ = nullptr;
        host.beam_show(false, 0);
        say(std::string("pc laser off: ") + why + " (game pointer back to the mouse)");
    }

private:
    API::UObject* wi_ = nullptr;
    uint8_t orig_src_ = 0;
    bool custom_ = false, on_screen_ = false, warned_ = false;
    void say(const std::string& m) { if (event) event(m); }

    // Screen rectangle from the WidgetComponent: DrawSize x scale, Pivot (0..1 from the top-left), local +X = front,
    // widget right = local -Y, up = +Z (worldui::Frame convention).
    static bool frame(API::UObject* scr, worldui::Frame& f) {
        using H = handmesh::HandMeshes;
        handmesh::V3 loc, fx, fy, fz, sc;
        if (!H::vec_call(scr, L"K2_GetComponentLocation", loc) || !H::vec_call(scr, L"GetForwardVector", fx) || !H::vec_call(scr, L"GetRightVector", fy)
            || !H::vec_call(scr, L"GetUpVector", fz) || !H::vec_call(scr, L"K2_GetComponentScale", sc)) return false;
        struct IP { int32_t x, y; };
        struct F2 { float x, y; };
        auto* ds = scr->get_property_data<IP>(L"DrawSize");
        auto* pv = scr->get_property_data<F2>(L"Pivot");
        if (ds == nullptr || ds->x <= 0 || ds->y <= 0) return false;
        f.n = {fx.x, fx.y, fx.z}; f.r = V3{fy.x, fy.y, fy.z} * -1.f; f.u = {fz.x, fz.y, fz.z};
        f.w = ds->x * std::fabs(sc.y); f.h = ds->y * std::fabs(sc.z);
        const float px = pv ? pv->x : 0.5f, py = pv ? pv->y : 0.5f;
        f.c = V3{loc.x, loc.y, loc.z} + f.r * ((0.5f - px) * f.w) - f.u * ((0.5f - py) * f.h);
        return f.w > 1 && f.h > 1;
    }

    // Custom hit for the player's WidgetInteraction: on the laptop screen at world point w, or nothing.
    static void set_hit(API::UObject* wi, const V3* w, API::UObject* actor, API::UObject* comp, V3 n, V3 start, V3 end) {
        static API::UObject* gs = nullptr;
        if (gs == nullptr) if (auto* c = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics")) gs = c->get_class_default_object();
        if (gs == nullptr) return;
        Call m(gs, L"MakeHitResult");
        const handmesh::V3 nn{n.x, n.y, n.z};
        const handmesh::V3 at = w ? handmesh::V3{w->x, w->y, w->z} : handmesh::V3{};
        m.set(L"bBlockingHit", w != nullptr); m.set(L"bInitialOverlap", false);
        m.set(L"Time", 0.f); m.set(L"Distance", 0.f);
        m.set(L"Location", at); m.set(L"ImpactPoint", at); m.set(L"Normal", nn); m.set(L"ImpactNormal", nn);
        m.set(L"PhysMat", (API::UObject*)nullptr);
        m.set(L"HitActor", w ? actor : (API::UObject*)nullptr);
        m.set(L"HitComponent", w ? comp : (API::UObject*)nullptr);
        m.set(L"TraceStart", handmesh::V3{start.x, start.y, start.z}); m.set(L"TraceEnd", handmesh::V3{end.x, end.y, end.z});
        if (!m.run()) return;
        struct HitBytes { uint8_t b[0x88]; } hb{};
        if (!m.get(L"ReturnValue", hb)) return;
        Call c(wi, L"SetCustomHitResult");
        c.set(L"HitResult", hb);
        c.run();
    }
};

}  // namespace pclaser
