// VOTV VR: wrist watch (3D HUD step 3, method B in docs/HUD-INVENTORY.md). Time, weekday + day number, and food /
// sleep / health on a small face on the wrist, instead of the flat HUD's clock and stats (those made invisible with
// worldui::HudParts).
//
// Game side (dumps):
//  - ui_UI timeDsplay 1DAF..2237: clock = (daynightCycle.day / maxTime + 1) % 1 * 1440 minutes -> "{h} {m}" (two digits,
//    blinking colon text_clockTime_colon); only updated while text_clockTime is visible.
//  - mainPlayer updateEquipment (7729..7849): canvas_clock / img_compass collapsed (1), then HitTestInvisible (3) when
//    the "watches" / "compass" equipment is worn. So canvas_clock shown = the game's watch is worn.
//  - clocks.lookAt: "Day: " + (gamemode.time.Z + 1) + weekday, days[daynightCycle.weekDay] = Monday..Sunday.
//  - ui_UI tick 0D8A..1101: text_hunger / text_sleep / text_heal from mainPlayer save_food / save_sleep / save_health
//    ("100+" over 100). The mod reads those texts, so it shows what the game shows.
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "hand_mesh.hpp"
#include "world_ui_game.hpp"

namespace worldui {

struct WatchSettings {
    int mode = 1;            // hud3d_watch: 0 off, 1 time only while the game's watch is worn, 2 time always
    bool stats = true;       // hud3d_watch_stats: food / sleep / health on the watch
    int hand = 0;            // hud3d_watch_hand: 0 left wrist, 1 right wrist
    float size = 7;          // hud3d_watch_size: face width, cm
    float back_cm = 4;       // hud3d_watch_back: from the wrist joint towards the elbow
    float lift_cm = 2.5f;    // hud3d_watch_lift: above the wrist bone (skin + strap)
    float turn_deg = 0;      // hud3d_watch_turn: around the arm (0 = back of the wrist)
};

class Watch {
public:
    WatchSettings s;
    std::function<void(const std::string&)> event;

    void tick(API::UObject* pawn, double t, handmesh::HandMeshes& hands, HudParts& hud) {
        const bool on = s.mode != 0;
        hud.set(L"canvas_clock", on && time_shown_, "time on the wrist watch");
        hud.set(L"^text_hunger", on && s.stats, "food on the wrist watch");
        hud.set(L"^text_sleep", on && s.stats, "sleep on the wrist watch");
        hud.set(L"^text_heal", on && s.stats, "health on the wrist watch");
        if (!on || pawn == nullptr) { set_shown(false, "off"); return; }
        if (!card_.ensure(pawn)) {
            if (card_.last_error != err_) { err_ = card_.last_error; log("watch: can't draw the face: " + err_); }
            return;
        }
        if (t - read_t_ >= 250) { read_t_ = t; read(pawn); }
        if (lines_.empty()) { set_shown(false, worn_ ? "nothing to show" : "game watch not worn and food/sleep/health off"); return; }
        const int side = s.hand & 1;
        handmesh::V3 at, back, along;
        if (!hands.wrist_world(side, at, back, along)) { set_shown(false, "hand not drawn"); return; }
        // turn around the arm (positive = towards the thumb on either hand)
        const float a = s.turn_deg * kPi / 180.f * (side == 0 ? 1.f : -1.f);
        const handmesh::V3 side_dir = along.cross(back);
        const handmesh::V3 n = back * std::cos(a) + side_dir * std::sin(a);
        const handmesh::V3 c = at + n * s.lift_cm - along * s.back_cm;
        // text reads left to right towards the fingers on the left wrist, away from them on the right
        const V3 X{n.x, n.y, n.z}, R = V3{along.x, along.y, along.z} * (side == 0 ? 1.f : -1.f);
        const V3 up{R.y * X.z - R.z * X.y, R.z * X.x - R.x * X.z, R.x * X.y - R.y * X.x};   // R x X
        card_.text(lines_);
        card_.place(frame_xz({c.x, c.y, c.z}, X, up, s.size, s.size * card_.aspect()));
        set_shown(true, "");
    }

private:
    Card card_{512, 320};
    std::vector<std::wstring> lines_;
    bool worn_ = false, time_shown_ = false;
    int shown_ = -1;
    double read_t_ = -1e9;
    std::string err_, why_;
    void log(const std::string& m) { if (event) event(m); }
    void set_shown(bool on, const std::string& why) {
        card_.show(on);
        if ((int)on == shown_ && (on || why == why_)) return;
        shown_ = on; why_ = why;
        if (on) {
            char b[240];
            snprintf(b, sizeof b, "watch: on the %s wrist, %.0f cm wide: %s (%s)", s.hand ? "right" : "left", s.size,
                     HudParts::narrow(join()).c_str(), time_shown_ ? (worn_ ? "game watch worn" : "time always on") : "game watch not worn: no time");
            log(b);
        } else log("watch: hidden (" + why + ")");
    }
    std::wstring join() const { std::wstring r; for (auto& l : lines_) { if (!r.empty()) r += L" | "; r += l; } return r; }
    static bool visible(API::UObject* w) {
        if (!alive(w)) return false;
        auto* v = w->get_property_data<uint8_t>(L"Visibility");
        return v != nullptr && (*v == 0 || *v == 3 || *v == 4);
    }
    void read(API::UObject* pawn) {
        const bool was = time_shown_;
        lines_.clear();
        API::UObject* ui = HudParts::player_ui(pawn);
        auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
        worn_ = ui != nullptr && visible(grabgame::GrabGlue::obj_prop_pub(ui, L"canvas_clock"));
        time_shown_ = s.mode == 2 || (s.mode == 1 && worn_);
        if (time_shown_ && alive(gm)) {
            auto* dnc = grabgame::GrabGlue::obj_prop_pub(gm, L"daynightCycle");
            auto* day = alive(dnc) ? dnc->get_property_data<float>(L"day") : nullptr;
            auto* mx = alive(dnc) ? dnc->get_property_data<float>(L"maxTime") : nullptr;
            if (day != nullptr && mx != nullptr && *mx > 0) {
                const float mins = std::fmod(std::fmod(*day / *mx + 1.f, 1.f) + 1.f, 1.f) * 1440.f;   // timeDsplay 1E20..1F9D
                wchar_t b[32];
                swprintf(b, 32, L"%02d:%02d", (int)(mins / 60.f), (int)std::fmod(mins, 60.f));
                lines_.push_back(b);
            }
            static const wchar_t* kDays[7] = {L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday", L"Sunday"};
            auto* wd = alive(dnc) ? dnc->get_property_data<int32_t>(L"weekDay") : nullptr;
            auto* tm = gm->get_property_data<int32_t>(L"time");   // FIntVector: X, Y, Z
            std::wstring l2;
            if (wd != nullptr && *wd >= 0 && *wd < 7) l2 = kDays[*wd];
            if (tm != nullptr) { if (!l2.empty()) l2 += L", "; l2 += L"Day " + std::to_wstring(tm[2] + 1); }
            if (!l2.empty()) lines_.push_back(l2);
        }
        if (s.stats && ui != nullptr) {
            std::wstring f, sl, h;
            text_of(grabgame::GrabGlue::obj_prop_pub(ui, L"text_hunger"), L"Text", f);
            text_of(grabgame::GrabGlue::obj_prop_pub(ui, L"text_sleep"), L"Text", sl);
            text_of(grabgame::GrabGlue::obj_prop_pub(ui, L"text_heal"), L"Text", h);
            std::wstring l3;
            if (!f.empty()) l3 += L"Food " + f;
            if (!sl.empty()) l3 += (l3.empty() ? L"" : L"  ") + std::wstring(L"Sleep ") + sl;
            if (!h.empty()) l3 += (l3.empty() ? L"" : L"  ") + std::wstring(L"Health ") + h;
            if (!l3.empty()) lines_.push_back(l3);
        }
        if (was != time_shown_ && shown_ == 1) shown_ = -1;   // re-log the line with the new reason
    }
};

}  // namespace worldui
