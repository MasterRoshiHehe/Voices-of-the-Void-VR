// VOTV VR: inventory bag on the body, game side (UEVR calls). Slots, take and put back: bag.hpp. Bag model in the
// hand: votv_bag.lua (event "votv_bag"). Laser hand: votv_pointer.dll asks votv_bag_side() (exported by votv_controls).
//
// How the game opens and closes the player's inventory (dumps, 2026-12-02):
//   - mainPlayer_C InpActEvt_inventory (ubergraph E9BD): unless animation / dreaming / sleeping / paused / an
//     activeInterface is open, gamemode.ui_FLI_inventory.begin(None) (ui_FreeLayoutInventory_C: player canvas,
//     SetVisibility visible, inventoryActive = true, mouse cursor, input mode UI only). The mod sends the game's own
//     inventory key (Tab by default, from the key bindings) so all of those rules stay the game's.
//   - ui_FreeLayoutInventory_C.OnKeyUp: the inventory key (or Escape) -> end() (inventoryActive = false, game input).
//     Putting the bag back calls end() directly, the same function.
//   - Backpack or not: mainPlayer_C.updateEquipment fills equipmentNames from the equipment slots; the store backpack
//     is the equipment row "backpack" (list_equipmentSpecials, slot class "back"). votv_bag.lua reads it.
// Inventory screen over the bag (3D HUD build 1, 2026-12-02): only the game's inventory widget leaves the flat HUD and
// sits on a world panel over the bag (world_ui_game.hpp, docs/HUD-INVENTORY.md); the rest of the HUD stays where it is.
// Before, UEVR's whole UI quad (the full HUD) was moved over the bag; user 2026-12-02: "what you ended up doing was just
// moving the entire HUD to that spot". restore() still puts back UEVR HUD values an older build left saved.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <cstring>
#include <map>
#include <vector>
#include <string>

#include "bag.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "uevr/API.hpp"
#include "world_ui_game.hpp"

namespace baggame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;

inline std::atomic<int> g_side{-1};   // hand holding the bag (0 left, 1 right), -1 = put away

struct Screen {
    bool open = true;          // bag_open_inv: taking the bag out opens the inventory
    bool place = true;         // bag_screen_on: the inventory screen sits over the bag (off: where the HUD is)
    bool follow = true;        // bag_screen_follow: the screen moves with the bag (off: stays where it opened)
    float up = 20, right = 0, away = 0;   // bag_screen_up / _right / _away (cm, play space)
    float size = 0.6f;         // bag_screen_size (m)
    float smooth = 0.1f;       // bag_screen_smooth (s)
    bool tilt = true;          // bag_screen_tilt: the screen leans to face your eyes (off: stands upright)
    float grip_fwd = 0, grip_right = 0, grip_up = 0;   // bag_x / bag_y / bag_z: the bag's top relative to the hand (cm)
    bool y_world = true;       // hud3d_inv_y: inventory opened without the bag in hand (Y / Tab) goes on a panel in front of you
    float y_cm = 60, y_down = 15;   // hud3d_inv_y_cm / hud3d_inv_y_down: that panel's distance in front of the eyes and drop below them (cm)
};

class BagGlue {
public:
    bag::Machine m;
    Screen ss;
    bool haptic = true;
    float haptic_amp = 0.35f;
    std::string inv_key = "Tab";
    std::function<void(const std::string&)> event;
    std::function<bool(handmesh::V3&, float&, float&)> head_rot;
    std::function<void(const std::string&, bool)> key;
    std::function<void()> after_restore;   // re-applies the user's HUD values from the VR menu
    worldui::Host* world = nullptr;        // world screens (world_ui_game.hpp): the inventory panel over the bag

    // raw: physical buttons. Returns raw without the grips the bag keeps; p loses them too, and the bag hand's trigger.
    uint16_t tick(votv::PadState& p, uint16_t raw, double t, int use_side, bool blocked, handmesh::HandMeshes& hands, grabgame::GrabGlue& grab) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        const float dt = t_ > 0 ? (float)std::clamp((t - t_) / 1000.0, 0.0, 0.1) : 0.f;
        t_ = t;
        if (key_up_t_ > 0 && t >= key_up_t_) { key_up_t_ = 0; if (key) key(inv_key, false); }

        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn != nullptr && !is_player(pawn)) pawn = nullptr;
        if (pawn != pawn_) {
            if (m.out_side() >= 0 && event) event("bag: player changed (load / respawn), bag put away");
            pawn_ = pawn; m.reset(); set_side(-1, t, true);
        }

        bag::In in;
        in.dt = dt;
        in.blocked = blocked || pawn == nullptr;
        handmesh::V3 h; float yaw = 0, pitch = 0;
        const bool have_head = pawn != nullptr && head_rot && head_rot(h, yaw, pitch);
        if (have_head) {
            in.head = {h.x, h.y, h.z}; in.head_yaw = yaw; in.head_pitch = pitch;
            grab::Rot pr{}; pr.yaw = yaw;
            Call c(pawn, L"K2_GetActorRotation");
            if (c.run()) c.get(L"ReturnValue", pr);
            in.pawn_yaw = pr.yaw;
        } else in.blocked = true;
        const int carry = grab.m.state() != grab::St::Idle ? grab.active_side(use_side) : -1;
        for (int side = 0; side < 2; ++side) {
            handmesh::V3 pw, fx, fy, fz;
            in.have_hand[side] = hands.palm_world(side, pw, fx, fy, fz);
            in.palm[side] = {pw.x, pw.y, pw.z};
            in.grip[side] = (raw & bits[side]) != 0;
            const int f = hands.flag(side);
            in.free[side] = f != 21 && f != 23 && carry != side && !grab.two_handed();
        }
        const bag::Out o = m.update(in);
        if (!o.log.empty() && event) event(o.log + (o.take >= 0 ? (inventory_active(pawn, true) ? " (inventory already open)" : (ss.open ? ", opening the inventory" : "")) : ""));
        if (o.buzz >= 0 && haptic) buzz(o.buzz, haptic_amp * 0.5f);
        if (o.take >= 0) {
            if (haptic) buzz(o.take, haptic_amp);
            set_side(o.take, t, true);
            if (ss.open && !inventory_active(pawn, true) && key) { pre_hide(pawn, t); key(inv_key, true); key_up_t_ = t + 60; }
        }
        if (o.stow >= 0) {
            if (haptic) buzz(o.stow, haptic_amp);
            set_side(-1, t, true);
            close_inventory(pawn);
        }
        if (t - sent_t_ > 1000) set_side(m.out_side(), t, false);   // resent each second (Lua script reloads)

        for (int side = 0; side < 2; ++side) {
            if (!o.mask[side]) continue;
            raw &= ~bits[side];
            p.buttons &= ~bits[side];
        }
        if (m.out_side() == 0) p.lt = 0;
        if (m.out_side() == 1) p.rt = 0;

        place_screen(pawn, t, dt, hands);
        if (hid_w_ != nullptr && (world == nullptr || world->hosted() != hid_w_) && t - hid_t_ > 1500) unhide("not on the bag within 1.5 s");
        if (pawn != nullptr && t - mesh_t_ > 3000) { mesh_t_ = t; load_meshes(); }
        return raw;
    }

    // Settings reload / menu: the user's UI values may have been re-applied; the next tick places the screen again.
    void settings_changed() { placed_ = false; }

private:
    API::UObject* pawn_ = nullptr;
    API::UClass* player_cls_ = nullptr;
    double t_ = 0, key_up_t_ = 0, sent_t_ = 0;
    std::map<std::string, std::string> saved_;   // UEVR UI values before the bag moved the screen
    bool placed_ = false, have_anchor_ = false;
    bag::V3 anchor_;
    int inv_logged_ = -1;
    // Bag flash (user 2026-12-03: the inventory showed for a split second in front of the face before it was on the bag):
    // when the bag asks the game to open the inventory, gamemode.ui_FLI_inventory (the one widget, mainGamemode ABC7..ABDA)
    // gets render opacity 0 first, so the game's own begin() shows it invisible; it gets its opacity back once it is on the
    // world panel, or after 1.5 s / when the bag is put away if it never got there.
    API::UObject* hid_w_ = nullptr;
    float hid_op_ = 1;
    double hid_t_ = 0;
    void pre_hide(API::UObject* pawn, double t) {
        if (world == nullptr || !world->s.on || !ss.place || hid_w_ != nullptr) return;
        auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
        auto* w = gm ? grabgame::GrabGlue::obj_prop_pub(gm, L"ui_FLI_inventory") : nullptr;
        auto* op = alive(w) ? w->get_property_data<float>(L"RenderOpacity") : nullptr;
        if (op == nullptr) return;
        hid_w_ = w; hid_op_ = *op > 0.001f ? *op : 1.f; hid_t_ = t;
        Call c(w, L"SetRenderOpacity"); c.set(L"InOpacity", 0.f); c.run();
    }
    void unhide(const char* why) {
        if (hid_w_ == nullptr) return;
        if (alive(hid_w_)) { Call c(hid_w_, L"SetRenderOpacity"); c.set(L"InOpacity", hid_op_); c.run(); }
        char b[160];
        if (why == nullptr) snprintf(b, sizeof b, "inventory: hidden until it was on the bag (%.0f ms)", t_ - hid_t_);
        else snprintf(b, sizeof b, "inventory: shown again after %.0f ms, %s", t_ - hid_t_, why);
        if (event) event(b);
        hid_w_ = nullptr;
    }
    bool have_y_ = false;
    worldui::Frame y_f_;
    API::UClass* inv_cls_ = nullptr;
    double inv_t_ = -1e9;
    bool inv_open_ = false;
    API::UObject* inv_w_ = nullptr;   // the open inventory widget (inventory_active)
    worldui::V3 anchor_w_;            // bag top the screen follows (world cm)
    double mesh_t_ = 0;
    int mesh_tries_ = 0;
    bool mesh_done_ = false;

    // The bag and backpack meshes aren't referenced by any Blueprint (props take their mesh by name from list_props),
    // so they may not be in memory, and UEVR Lua can't load assets (flashlight lens, 2026-11-29). Loaded here with
    // KismetSystemLibrary::LoadAsset_Blocking and a hand-built TSoftObjectPtr (as load_lit_lens); votv_bag.lua finds
    // them by name and keeps them referenced from its mesh components.
    void load_meshes() {
        static const wchar_t* kFind[2] = {L"StaticMesh /Game/meshes/chipsPile/garbageBag.garbageBag", L"StaticMesh /Game/meshes/backpack2/backpack2.backpack2"};
        static const wchar_t* kPath[2] = {L"/Game/meshes/chipsPile/garbageBag.garbageBag", L"/Game/meshes/backpack2/backpack2.backpack2"};
        if (mesh_done_) return;
        bool all = true;
        for (int i = 0; i < 2; ++i) {
            if (API::get()->find_uobject(kFind[i]) != nullptr) continue;
            all = false;
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetSystemLibrary");
            auto* cdo = cls ? cls->get_class_default_object() : nullptr;
            auto* fn = cls ? cls->find_function(L"LoadAsset_Blocking") : nullptr;
            auto* pa = fn ? fn->find_property(L"Asset") : nullptr;
            auto* pr = fn ? fn->find_property(L"ReturnValue") : nullptr;
            if (cdo == nullptr || pa == nullptr || pr == nullptr) { mesh_done_ = true; if (event) event("bag: LoadAsset_Blocking not found, bag model can't load"); return; }
            std::vector<uint8_t> buf(std::max(128, fn->get_properties_size()), 0);
            struct SoftPtr { int32_t idx, serial, tag, pad; API::FName name; void* sub_data; int32_t sub_num, sub_max; };
            static_assert(sizeof(SoftPtr) == 40, "TSoftObjectPtr layout");
            SoftPtr sp{-1, 0, 0, 0, API::FName(kPath[i]), nullptr, 0, 0};
            std::memcpy(buf.data() + pa->get_offset(), &sp, sizeof(sp));
            cdo->process_event(fn, buf.data());
            API::UObject* got = nullptr;
            std::memcpy(&got, buf.data() + pr->get_offset(), sizeof(got));
            if (event) event(std::string("bag: ") + (i ? "backpack" : "trash bag") + " mesh load " + (got != nullptr ? "ok" : "returned nothing"));
        }
        if (all) { mesh_done_ = true; if (event) event("bag: trash bag and backpack meshes in memory"); }
        else if (++mesh_tries_ > 10) { mesh_done_ = true; if (event) event("bag: meshes still missing after 10 tries"); }
    }

    bool is_player(API::UObject* pawn) {
        if (player_cls_ == nullptr) player_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/main/mainPlayer.mainPlayer_C");
        return player_cls_ != nullptr && pawn->is_a(player_cls_);
    }
    static API::UObject* prop(API::UObject* o, const wchar_t* n) { return o ? grabgame::GrabGlue::obj_prop_pub(o, n) : nullptr; }
    // Inventory open = a ui_FreeLayoutInventory_C instance that is Visible (begin(): SetVisibility(0); end(): Collapsed)
    // and in the viewport. v1 read gamemode.ui_FLI_inventory.inventoryActive and got "closed" the whole time while the
    // inventory was open (run 2026-12-02_01-10-26: no "placed" or "closed" line, while votv_pointer saw
    // ui_FreeLayoutInventory_C visible at 01:11:12.793). This is votv_pointer's own test, proven in that run.
    API::UObject* open_inventory_widget() {
        if (inv_cls_ == nullptr) inv_cls_ = API::get()->find_uobject<API::UClass>(L"WidgetBlueprintGeneratedClass /Game/umg/test/ui_FreeLayoutInventory.ui_FreeLayoutInventory_C");
        if (inv_cls_ == nullptr) return nullptr;
        if (world != nullptr) if (auto* h = world->hosted()) {   // on the world panel (not in the viewport): visible there = open
            auto* vis = h->get_property_data<uint8_t>(L"Visibility");
            if (h->is_a(inv_cls_) && vis != nullptr && (*vis == 0 || *vis == 3 || *vis == 4)) return h;
        }
        for (auto* w : inv_cls_->get_objects_matching(false)) {
            if (w == nullptr || w->get_full_name().find(L"Default__") != std::wstring::npos) continue;
            auto* vis = w->get_property_data<uint8_t>(L"Visibility");
            if (vis == nullptr || !(*vis == 0 || *vis == 3 || *vis == 4)) continue;
            struct { bool ReturnValue; } inv{false};
            w->call_function(L"IsInViewport", &inv);
            if (inv.ReturnValue) return w;
        }
        return nullptr;
    }
    // checked at most every 100 ms (a class scan); `fresh` forces a scan
    bool inventory_active(API::UObject* pawn, bool fresh = false) {
        if (pawn == nullptr) return false;
        if (fresh || t_ - inv_t_ >= 100) { inv_t_ = t_; inv_w_ = open_inventory_widget(); inv_open_ = inv_w_ != nullptr; }
        return inv_open_;
    }
    void close_inventory(API::UObject* pawn) {
        API::UObject* w = pawn ? open_inventory_widget() : nullptr;
        if (w == nullptr) { if (event) event("bag: inventory already closed, nothing to close"); return; }
        Call c(w, L"end");
        const bool ok = c.run();
        inv_open_ = open_inventory_widget() != nullptr;
        if (event) event(std::string("bag: inventory closed the game's way (ui_FreeLayoutInventory end) ") + (ok ? "ok" : "FAILED: end() not found")
                         + (inv_open_ ? ", but it is still visible" : ", now hidden"));
    }
    void set_side(int side, double t, bool log) {
        g_side = side;
        sent_t_ = t;
        char b[32];
        if (side >= 0) snprintf(b, sizeof b, "out %d", side); else snprintf(b, sizeof b, "in");
        API::get()->dispatch_lua_event("votv_bag", b);
        (void)log;
    }
    void buzz(int side, float amp) {
        auto src = side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
        API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.05f, 120.f, std::clamp(amp, 0.f, 1.f), src);
    }

    // Inventory screen over the bag: the game's inventory widget itself on a world panel above the bag's opening, turned
    // to face the eyes (world_ui_game.hpp). Placement: bag_screen_up (world up from the bag top), _right / _away (the
    // player's right / straight away from the eyes, flat), bag_screen_size = panel width (the whole inventory layout).
    void place_screen(API::UObject* pawn, double t, float dt, handmesh::HandMeshes& hands) {
        restore();   // only does something if an older build left UEVR HUD values saved
        (void)t;
        const int side = m.out_side();
        API::UObject* inv = inventory_active(pawn) ? inv_w_ : nullptr;
        const bool on = world != nullptr && world->s.on && inv != nullptr;
        const bool want = on && ss.place && side >= 0;
        const bool y_want = on && ss.y_world && side < 0 && !(world->showing() && world->what() != "inventory");   // Y / Tab, no bag in hand
        const char* why = inv == nullptr ? "inventory closed" : world == nullptr || !world->s.on ? "3D HUD is off" : side < 0 ? "bag put away" : !ss.place ? "Screen over bag is off" : "";
        if ((want ? 1 : y_want ? 2 : 0) != inv_logged_) {
            inv_logged_ = want ? 1 : y_want ? 2 : 0;
            if (event && !y_want) event(want ? "bag: inventory screen goes over the bag (only the inventory; the rest of the HUD stays where it is)"
                                             : std::string("bag: inventory screen not over the bag (") + why + ")");
        }
        if (!want) {
            if (side < 0) unhide("bag put away");
            have_anchor_ = false;
            if (y_want) { place_y(pawn, inv); return; }
            have_y_ = false;
            if (world != nullptr && world->showing() && world->what() == "inventory") world->hide(why);   // not another screen's panel
            return;
        }
        have_y_ = false;
        handmesh::V3 pw, fx, fy, fz, ax, ay, az, eye;
        if (!hands.palm_world(side, pw, fx, fy, fz)) return;   // hand not drawn this tick: the panel keeps its last spot
        if (!hands.frame_axes(side, ax, ay, az)) { ax = fx; ay = fy; az = fz; }
        float yaw = 0, pitch = 0;
        if (!head_rot || !head_rot(eye, yaw, pitch)) return;
        const handmesh::V3 top = pw + ax * ss.grip_fwd + ay * ss.grip_right + az * ss.grip_up;
        const worldui::V3 a{top.x, top.y, top.z}, e{eye.x, eye.y, eye.z};
        if (!have_anchor_) { anchor_w_ = a; have_anchor_ = true; }
        else if (ss.follow) anchor_w_ = worldui::follow(anchor_w_, a, dt, ss.smooth);
        worldui::V3 fwd{anchor_w_.x - e.x, anchor_w_.y - e.y, 0};
        const float fl = fwd.len();
        if (fl < 1.f) { const float y = yaw * worldui::kPi / 180.f; fwd = {std::cos(y), std::sin(y), 0}; }
        else fwd = fwd * (1.f / fl);
        const worldui::V3 right{-fwd.y, fwd.x, 0};
        const worldui::V3 c = anchor_w_ + worldui::V3{0, 0, ss.up} + right * ss.right + fwd * ss.away;
        const float w = ss.size * 100.f, h = w * (float)world->s.px_h / (float)std::max(1, world->s.px_w);
        if (world->showing() && world->what() != "inventory") return;   // another screen (a mini game) has the panel
        const bool first = !world->showing();
        world->show(pawn, inv, 1, worldui::facing(c, e, w, h, ss.tilt), "inventory");   // z-order 1: mainGamemode ABDA AddToViewport(1)
        if (hid_w_ != nullptr && world->hosted() == hid_w_) unhide(nullptr);
        if (first && world->showing() && event) {
            char b[200];
            snprintf(b, sizeof b, "bag: inventory panel %.0f cm wide, %.0f cm above the bag top, %.0f cm from the eyes (%s hand bag, laser on the %s hand)",
                     w, ss.up, (c - e).len(), side ? "right" : "left", side ? "left" : "right");
            event(b);
        }
    }
    // Inventory opened by Y / Tab (no bag in hand): the same widget on the same world panel and laser, placed once where
    // the head looks (hud3d_inv_y_cm ahead, flat, hud3d_inv_y_down below the eyes), facing the eyes, fixed while open.
    // Before (user 2026-12-03, b10 log): it stayed on the flat HUD = UEVR's fixed quad ~3.2 m away, and votv_pointer's
    // cursor didn't move ("real mouse moved (cursor 1280,705...)": the game re-centres the mouse in its window).
    void place_y(API::UObject* pawn, API::UObject* inv) {
        if (!have_y_) {
            handmesh::V3 eye; float yaw = 0, pitch = 0;
            if (!head_rot || !head_rot(eye, yaw, pitch)) return;
            const float y = yaw * worldui::kPi / 180.f;
            const worldui::V3 e{eye.x, eye.y, eye.z}, c = e + worldui::V3{std::cos(y), std::sin(y), 0} * ss.y_cm + worldui::V3{0, 0, -ss.y_down};
            const float w = ss.size * 100.f, h = w * (float)world->s.px_h / (float)std::max(1, world->s.px_w);
            y_f_ = worldui::facing(c, e, w, h, true);
            have_y_ = true;
        }
        const bool first = !world->showing();
        world->show(pawn, inv, 1, y_f_, "inventory");
        if (first && world->showing() && event) {
            char b[160];
            snprintf(b, sizeof b, "inventory: opened with Y, on a panel in front (%.0f cm, %.0f cm below the eyes, %.0f cm wide)", ss.y_cm, ss.y_down, y_f_.w);
            event(b);
        }
    }
    void restore() {
        placed_ = false;
        if (saved_.empty()) return;
        std::string parts;
        for (auto& [k, v] : saved_) { API::get()->param()->vr->set_mod_value(k.c_str(), v.c_str()); parts += " " + k + "=" + v; }
        saved_.clear();
        if (event) event("bag: HUD screen values back:" + parts);
        if (after_restore) after_restore();
    }
};

}  // namespace baggame
