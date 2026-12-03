// VOTV VR: wrist compass (3D HUD step 4, method B in docs/HUD-INVENTORY.md). The game's compass is worn equipment
// (prop_equipment_compass, equipment name "compass"); while worn the flat HUD shows img_compass. In VR a level needle
// floats over the back of the hand and points where the game's compass points; the flat one is made invisible.
//
// Game side (dumps):
//  - mainPlayer updateEquipment 7729..7847: img_compass collapsed (1), HitTestInvisible (3) when "compass" is worn.
//  - ui_UI compassAngle: ui_UI.compassLocation (set by the radar, ui_radar 064C, and the console's server finder,
//    ui_console 3A03) when not (0,0,0); else gamemode.compassTarget (ui_console 10CB: the server being searched);
//    else north. North works out to world +Y (worldui::compass_dir, checked in world_ui_test).
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "hand_mesh.hpp"
#include "world_ui_game.hpp"

namespace worldui {

struct CompassSettings {
    int mode = 1;          // hud3d_compass: 0 off, 1 only while the game's compass is worn, 2 always
    int hand = 0;          // follows the watch wrist (hud3d_watch_hand): 0 left, 1 right
    float size = 5;        // hud3d_compass_size: cm
    float fwd_cm = 3;      // hud3d_compass_fwd: from the wrist joint towards the fingers
    float lift_cm = 4;     // hud3d_compass_lift: above the back of the hand
};

class Compass {
public:
    CompassSettings s;
    std::function<void(const std::string&)> event;

    void tick(API::UObject* pawn, double t, handmesh::HandMeshes& hands, HudParts& hud) {
        hud.set(L"img_compass", s.mode != 0, "compass on the hand");
        if (s.mode == 0 || pawn == nullptr) { set_shown(false, "off"); return; }
        if (!card_.ensure(pawn)) {
            if (card_.last_error != err_) { err_ = card_.last_error; log("compass: can't draw it: " + err_); }
            return;
        }
        if (t - read_t_ >= 250) { read_t_ = t; read(pawn); }
        if (s.mode == 1 && !worn_) { set_shown(false, "game compass not worn"); return; }
        const int side = s.hand & 1;
        handmesh::V3 at, back, along;
        if (!hands.wrist_world(side, at, back, along)) { set_shown(false, "hand not drawn"); return; }
        const handmesh::V3 c = at + back * s.lift_cm + along * s.fwd_cm;
        int kind = 0;
        const V3 dir = compass_dir({c.x, c.y, c.z}, have_loc_, loc_, have_actor_, actor_, kind);
        if (kind != kind_) {
            kind_ = kind;
            log(kind == 0 ? std::string("compass: points north (+Y, as the game's compass with no target)")
                          : kind == 1 ? "compass: points to the radar / console location" : "compass: points to the server the console is finding");
        }
        card_.needle(kind == 0 ? L"N" : L"target");
        card_.place(frame_xz({c.x, c.y, c.z}, V3{0, 0, 1}, dir, s.size, s.size));   // level, card top = needle = dir
        set_shown(true, "");
    }

private:
    Card card_{256, 256};
    bool worn_ = false, have_loc_ = false, have_actor_ = false;
    V3 loc_, actor_;
    int shown_ = -1, kind_ = -1;
    double read_t_ = -1e9;
    std::string err_, why_;
    void log(const std::string& m) { if (event) event(m); }
    void set_shown(bool on, const std::string& why) {
        card_.show(on);
        if ((int)on == shown_ && (on || why == why_)) return;
        shown_ = on; why_ = why;
        if (on) {
            char b[200];
            snprintf(b, sizeof b, "compass: shown over the %s hand, %.0f cm wide, %.0f cm up (%s)", s.hand ? "right" : "left", s.size, s.lift_cm,
                     worn_ ? "game compass worn" : "always on");
            log(b);
            kind_ = -1;   // re-log where it points
        } else log("compass: hidden (" + why + ")");
    }
    static bool visible(API::UObject* w) {
        if (!alive(w)) return false;
        auto* v = w->get_property_data<uint8_t>(L"Visibility");
        return v != nullptr && (*v == 0 || *v == 3 || *v == 4);
    }
    void read(API::UObject* pawn) {
        API::UObject* ui = HudParts::player_ui(pawn);
        worn_ = ui != nullptr && visible(grabgame::GrabGlue::obj_prop_pub(ui, L"img_compass"));
        auto* lp = ui != nullptr ? ui->get_property_data<float>(L"compassLocation") : nullptr;
        have_loc_ = lp != nullptr;
        if (lp) loc_ = {lp[0], lp[1], lp[2]};
        auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
        auto* tg = alive(gm) ? grabgame::GrabGlue::obj_prop_pub(gm, L"compassTarget") : nullptr;
        handmesh::V3 p;
        have_actor_ = alive(tg) && handmesh::HandMeshes::vec_call(tg, L"K2_GetActorLocation", p);
        if (have_actor_) actor_ = {p.x, p.y, p.z};
    }
};

}  // namespace worldui
