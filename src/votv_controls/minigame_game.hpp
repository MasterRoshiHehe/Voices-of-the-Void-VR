// VOTV VR: server mini games on a world panel towards the server (3D HUD step 7, method A in docs/HUD-INVENTORY.md).
//
// Game side (dumps):
//  - mainGamemode A989: ui_serverMinigame_C created once, AddToViewport(2), kept as gamemode.serverMinigame.
//  - serverBox 447: gamemode.launchServerMinigame(self, ...) -> serverMinigame.enter(player, server.minigame, ...),
//    then serverMinigame.server = self. enter: SetGamePaused(true), SetVisibility(4), isActive = true.
//    exit: SetGamePaused(false), SetVisibility(1), isActive = false. quitServer = end(false) (OnKeyDown 084D).
//  - minigameType (enter 0424..062E): 0 math, 1 wires, 2 hack, 3 sliders, 4 maze, 5 pipes, 6 simon, 7 bitfit.
//  - Cursor reads that pointer events don't feed: wires Tick 0066 GetMousePositionScaledByDPI -> connectLine (viewport
//    pixels / DPI scale = the 1080p layout); maze 1811..1930 GetMousePositionOnPlatform -> AbsoluteToLocal(canvas_maze
//    tick geometry), which on a world panel is the panel's own pixel space. So while the laser is on the panel the mod
//    moves the real mouse (PlayerController.SetMouseLocation) to the matching spot: wires -> viewport u * width,
//    maze -> layout u * px_w (right when the game window sits at the desktop's top-left, as fullscreen does).
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "hand_mesh.hpp"
#include "world_ui_game.hpp"

namespace worldui {

// Moves the real mouse (PlayerController.SetMouseLocation) to where the laser is on the hosted panel, for game screens
// that read the mouse position themselves instead of their pointer events. panel_px: the position the screen reads is
// absolute (GetMousePositionOnPlatform -> AbsoluteToLocal), which on a world panel is panel pixels; else it reads the
// viewport position (GetMousePositionScaledByDPI / GetMousePositionOnViewport), so viewport u * width.
inline bool mouse_to_laser(API::UObject* pawn, const Host& host, bool panel_px, int32_t& x, int32_t& y) {
    float u = 0, v = 0;
    if (!host.laser_uv(u, v)) return false;
    auto* pc = grabgame::GrabGlue::obj_prop_pub(pawn, L"Controller");
    if (!alive(pc)) return false;
    if (panel_px) { x = (int32_t)(u * host.s.px_w); y = (int32_t)(v * host.s.px_h); }
    else {
        auto* wll = cdo_of(L"Class /Script/UMG.WidgetLayoutLibrary");
        struct V2 { float x, y; } vp{1920, 1080};
        if (wll) { Call g(wll, L"GetViewportSize"); g.set(L"WorldContextObject", pawn); if (g.run()) g.get(L"ReturnValue", vp); }
        x = (int32_t)(u * vp.x); y = (int32_t)(v * vp.y);
    }
    Call c(pc, L"SetMouseLocation");
    c.set(L"X", x); c.set(L"Y", y);
    return c.run();
}

struct MiniGameSettings {
    bool on = true;         // hud3d_mg: server mini games on a world panel (off: flat HUD as before)
    bool mouse = true;      // hud3d_mg_mouse: the real mouse follows the laser (wires / maze need it)
    float width_cm = 80;    // hud3d_mg_size
    float dist_cm = 70;     // hud3d_mg_dist: from the eyes towards the server
    float down_cm = 15;     // hud3d_mg_down: below eye height
};

class MiniGames {
public:
    MiniGameSettings s;
    std::function<void(const std::string&)> event;
    static constexpr const char* kWhat = "server mini game";

    bool hosting(const Host& h) const { return h.showing() && h.what() == kWhat; }

    void tick(API::UObject* pawn, bool have_eye, handmesh::V3 eye, float eye_yaw, Host& host) {
        API::UObject* mg = nullptr;
        bool active = false;
        int type = -1;
        if (pawn != nullptr) {
            auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
            mg = alive(gm) ? grabgame::GrabGlue::obj_prop_pub(gm, L"serverMinigame") : nullptr;
            if (alive(mg)) {
                auto* a = mg->get_property_data<bool>(L"isActive");
                active = a != nullptr && *a;
                auto* ty = mg->get_property_data<int32_t>(L"minigameType");
                type = ty ? *ty : -1;
            }
        }
        const bool want = s.on && active && have_eye;
        if (!want) {
            if (hosting(host)) host.hide(!s.on ? "server mini games on the panel turned off" : !active ? "mini game closed" : "no head position");
            placed_ = false;
            return;
        }
        if (!placed_ || type != type_) {
            placed_ = true; type_ = type;
            const V3 e{eye.x, eye.y, eye.z};
            V3 dir{std::cos(eye_yaw * kPi / 180.f), std::sin(eye_yaw * kPi / 180.f), 0};
            const char* aim = "where you look";
            auto* server = grabgame::GrabGlue::obj_prop_pub(mg, L"server");
            handmesh::V3 sp;
            if (alive(server) && handmesh::HandMeshes::vec_call(server, L"K2_GetActorLocation", sp)) {
                V3 d{sp.x - e.x, sp.y - e.y, 0};
                if (d.len() > 1.f) { dir = d * (1.f / d.len()); aim = "towards the server"; }
            }
            const V3 c = e + dir * s.dist_cm + V3{0, 0, -s.down_cm};
            const float h = s.width_cm * (float)host.s.px_h / (float)std::max(1, host.s.px_w);
            frame_ = facing(c, e, s.width_cm, h, true);
            static const char* kNames[8] = {"math", "wires", "hack", "sliders", "maze", "pipes", "simon", "bitfit"};
            char b[200];
            snprintf(b, sizeof b, "mini game: %s (type %d) on a %.0f cm panel %.0f cm %s, %.0f cm below the eyes; game paused by the game",
                     type >= 0 && type < 8 ? kNames[type] : "unknown", type, s.width_cm, s.dist_cm, aim, s.down_cm);
            if (event) event(b);
        }
        host.show(pawn, mg, 2, frame_, kWhat);   // z-order 2: mainGamemode A9D1 AddToViewport(2)
        if (hosting(host)) mouse(pawn, host);
    }

private:
    Frame frame_;
    bool placed_ = false;
    int type_ = -1;
    int mouse_logged_ = -1;
    void mouse(API::UObject* pawn, Host& host) {
        if (!s.mouse || !(type_ == 1 || type_ == 4)) return;
        int32_t x = 0, y = 0;
        if (!mouse_to_laser(pawn, host, type_ == 4, x, y)) return;
        if (mouse_logged_ != type_) {
            mouse_logged_ = type_;
            char b[160];
            snprintf(b, sizeof b, "mini game: real mouse follows the laser (%s mapping, now at %d, %d)", type_ == 4 ? "maze: panel pixels" : "wires: viewport", x, y);
            if (event) event(b);
        }
    }
};

}  // namespace worldui
