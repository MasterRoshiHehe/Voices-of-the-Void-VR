// VOTV VR controls: UEVR C++ plugin (built against UEVR's MIT-licensed plugin headers only).
//
// Reads the Touch controllers through UEVR's emulated XInput state, maps them to the game's own key
// bindings (mapper.hpp, CONTROLS.md section 2) and sends those keys with SendInput, only while the game
// window has focus. The emulated pad itself is hidden from the game (it has no gamepad bindings; the pad
// would only move UMG focus). Also sets UEVR's aim method (right controller by default) and snap turn.
//
// Files in UEVR's profile folder (persistent dir):
//   scripts\votv_controls.txt   live settings, re-read when changed (key=value, see load_settings)
//   votv_controls_user.txt      the in-headset menu's values (left grip + B); win over the shipped file, survive runs
//   votv_controls_defaults.txt  every current value, written by the menu's Developer > Save as defaults
//   votv_controls_trace.txt     every sent key/wheel/recentre/release with ms timestamps
//   votv_driver.txt             test driver mailbox (scripted controller states; see run_driver_file)
#include <set>
#include <windows.h>

#include <algorithm>
#include <vector>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

#include "uevr/Plugin.hpp"
#include "mapper.hpp"
#include "hand_mesh.hpp"
#include "typing.hpp"
#include "menu_panel.hpp"
#include "flat_menu.hpp"
#include "head_pose.hpp"
#include "settings_rows.hpp"
#include "haunt_link.hpp"
#include "terminals.hpp"
#include "grab_game.hpp"
#include "door_game.hpp"
#include "slide_game.hpp"
#include "collide_game.hpp"
#include "climb_game.hpp"
#include "switch_game.hpp"
#include "notes_game.hpp"
#include "eat_game.hpp"
#include "drone_game.hpp"
#include "tear_game.hpp"
#include "lid_game.hpp"
#include "broom_game.hpp"
#include "bag_game.hpp"
#include "world_ui_game.hpp"
#include "pc_laser_game.hpp"
#include "view_overlay_game.hpp"
#include "look_card_game.hpp"
#include "watch_game.hpp"
#include "compass_game.hpp"
#include "minigame_game.hpp"
#include "popup_game.hpp"
#include "escape_game.hpp"
#include "claude_screen_game.hpp"
#include "physmod.hpp"

using namespace uevr;
namespace fs = std::filesystem;

// Inventory bag hand for votv_pointer.dll (laser on the other hand): 0 left, 1 right, -1 put away (bag_game.hpp).
extern "C" __declspec(dllexport) int votv_bag_side() { return baggame::g_side.load(); }

namespace {

double now_ms() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    std::stringstream ss; ss << f.rdbuf();
    std::string s = ss.str();
    // Input.ini may be UTF-16; keep only the low bytes if so.
    if (s.size() >= 2 && (unsigned char)s[0] == 0xFF && (unsigned char)s[1] == 0xFE) {
        std::string out; for (size_t i = 2; i + 1 < s.size(); i += 2) out.push_back(s[i]); return out;
    }
    return s;
}

// UE key name -> Windows virtual key (0 = unsupported). Mouse buttons handled separately.
WORD vk_for(const std::string& k) {
    if (k.size() == 1 && k[0] >= 'A' && k[0] <= 'Z') return (WORD)k[0];
    static const std::map<std::string, WORD> m = {
        {"Zero", '0'}, {"One", '1'}, {"Two", '2'}, {"Three", '3'}, {"Four", '4'}, {"Five", '5'}, {"Six", '6'},
        {"Seven", '7'}, {"Eight", '8'}, {"Nine", '9'}, {"SpaceBar", VK_SPACE}, {"LeftShift", VK_LSHIFT},
        {"RightShift", VK_RSHIFT}, {"LeftControl", VK_LCONTROL}, {"RightControl", VK_RCONTROL}, {"LeftAlt", VK_LMENU},
        {"RightAlt", VK_RMENU}, {"Tab", VK_TAB}, {"Escape", VK_ESCAPE}, {"Enter", VK_RETURN}, {"BackSpace", VK_BACK},
        {"F1", VK_F1}, {"F2", VK_F2}, {"F3", VK_F3}, {"F4", VK_F4}, {"F5", VK_F5}, {"F6", VK_F6}, {"F7", VK_F7},
        {"F8", VK_F8}, {"F9", VK_F9}, {"F10", VK_F10}, {"F11", VK_F11}, {"F12", VK_F12}, {"Up", VK_UP}, {"Down", VK_DOWN},
        {"Left", VK_LEFT}, {"Right", VK_RIGHT}, {"NumPadZero", VK_NUMPAD0}, {"Decimal", VK_DECIMAL},
    };
    auto it = m.find(k);
    return it == m.end() ? 0 : it->second;
}

class VotvControls : public Plugin {
public:
    void on_initialize() override {
        dir_ = API::get()->get_persistent_dir();
        trace_.open(dir_ / "votv_controls_trace.txt", std::ios::app);
        log("start: plugin votv_controls v1, build %s %s, profile dir %s", __DATE__, __TIME__, dir_.string().c_str());
        load_bindings();
        vmenu::build_rows(menu_);
        load_settings(true);
        {   // VR hand mesh (PolyOne hands, hand_mesh.hpp); spawned by votv_hands.lua with hands_style=4
            std::string mesh = read_file(dir_ / "scripts" / "votv_hand_mesh.txt");
            if (mesh.empty()) log("hand mesh: scripts\\votv_hand_mesh.txt missing");
            else { hands_.load(mesh); log("hand mesh: %s", hands_.status.c_str()); }
        }

        mapper_.sink.key = [this](const std::string& key, bool down, const std::string& why) {
            // A game screen on a world panel (world_ui_game.hpp) can't get keyboard keys, so the inventory key and Escape
            // close it the game's way here, as they do on the flat HUD (ui_FreeLayoutInventory.OnKeyUp -> end()). Only a
            // key whose press was kept here has its release kept too (nothing stays held in the game).
            if (!down && world_keys_.erase(key)) { if (mg_.hosting(world_) || pop_.hosting(world_)) world_.key_event(key, false); return; }
            if (down && world_.showing() && (mg_.hosting(world_) || pop_.hosting(world_))) {   // mini game / pop-up: Escape quits it, other keys go to it
                world_keys_.insert(key);
                if (key == "Escape") world_close(key); else world_.key_event(key, true);
                return;
            }
            if (down && world_.showing()) {
                auto it = mapper_.bindings.find("inventory");
                const std::string inv = it == mapper_.bindings.end() ? std::string("Tab") : it->second;
                if (key == inv || key == "Escape") { world_keys_.insert(key); world_close(key); return; }
            }
            send_key(key, down, why);
        };
        mapper_.sink.wheel = [this](int n, const std::string& why) { send_wheel(n, why); };
        mapper_.sink.mouse_move = [this](float dx, float dy) { send_mouse_move(dx, dy); };
        mapper_.sink.recenter = [this]() { API::VR::recenter_view(); event("recenter"); };
        // Flashlight beam mode on a held button (ctl_flash_mode_ms; user 2026-12-02). Same steps as the game's F hold in
        // mainPlayer_C (timerHoldFlashlight -> ubergraph 5F5D: flashlightTypeChanged = true, flashlightMode += 1,
        // "Flashlight Update", which wraps the mode % 2). Skipped like the game's F while a screen/panel has the controls
        // (activeInterface valid).
        mapper_.sink.light_on = [this]() {
            auto* pl = API::get()->get_local_pawn(0);
            bool* on = pl ? pl->get_property_data<bool>(L"flashlight") : nullptr;
            return on != nullptr && *on;
        };
        mapper_.sink.flash_mode = [this](const std::string& why) {
            auto* pl = API::get()->get_local_pawn(0);
            uint8_t* mode = pl ? pl->get_property_data<uint8_t>(L"flashlightMode") : nullptr;
            if (mode == nullptr) { event("flashlight mode: not switched (" + why + "): no player / flashlightMode"); return; }
            if (grabgame::GrabGlue::obj_prop_pub(pl, L"activeInterface") != nullptr) { event("flashlight mode: not switched (" + why + "): a screen or panel has the controls"); return; }
            const int before = *mode;
            *mode = (uint8_t)(*mode + 1);
            grabgame::Call c(pl, L"Flashlight Update");
            const bool ran = c.run();
            event("flashlight mode: " + why + ", mode " + std::to_string(before) + " -> " + std::to_string(*mode) + (ran ? " (game's Flashlight Update)" : " (Flashlight Update NOT found)"));
        };
        grab_.event = [this](const std::string& e) { event(e); };
        grab_.use_key = [this](bool down) {   // hand pickup's E taps: the key bound to the game's "use"
            auto it = mapper_.bindings.find("use");
            send_key(it == mapper_.bindings.end() ? std::string("E") : it->second, down, "hand pickup");
        };
        grab_.head = [this](handmesh::V3& h) { float yaw = 0; return head_pose(h, yaw); };
        grab_.head_rot = [this](handmesh::V3& h, float& yaw, float& pitch) {   // shoulder backpack: pitch for the body yaw settle
            headpose::Pose hp;
            if (head_.get(hp)) { h = {hp.x, hp.y, hp.z}; yaw = hp.yaw; pitch = hp.pitch; return true; }
            pitch = 0;
            return head_pose(h, yaw);
        };
        doors_.event = [this](const std::string& e) { event(e); };
        notes_.event = [this](const std::string& e) { event(e); };
        eat_.event = [this](const std::string& e) { event(e); };
        drone_.event = [this](const std::string& e) { event(e); };
        eat_.head_rot = grab_.head_rot;   // eye midpoint + yaw/pitch for the mouth point
        tear_.event = [this](const std::string& e) { event(e); };
        lid_.event = [this](const std::string& e) { event(e); };
        broom_.event = [this](const std::string& e) { event(e); };
        bag_.event = [this](const std::string& e) { event(e); };
        bag_.head_rot = grab_.head_rot;
        bag_.key = [this](const std::string&, bool down) {   // the key bound to the game's "inventory" (Tab)
            auto it = mapper_.bindings.find("inventory");
            send_key(it == mapper_.bindings.end() ? std::string("Tab") : it->second, down, "inventory bag");
        };
        bag_.after_restore = [this]() { apply_uevr_keys(""); };   // HUD values set in the VR menu win
        world_.event = [this](const std::string& e) { event(e); };
        pclaser_.event = [this](const std::string& e) { event(e); };
        eyes_.event = [this](const std::string& e) { event(e); };
        claude_.event = [this](const std::string& e) { event(e); };
        eyes_.parts = &hud_parts_;
        hud_parts_.event = [this](const std::string& e) { event(e); };
        look_.event = [this](const std::string& e) { event(e); };
        watch_.event = [this](const std::string& e) { event(e); };
        compass_.event = [this](const std::string& e) { event(e); };
        mg_.event = [this](const std::string& e) { event(e); };
        pop_.event = [this](const std::string& e) { event(e); };
        escape_.event = [this](const std::string& e) { event(e); };
        bag_.world = &world_;   // the inventory over the bag is a world screen (world_ui_game.hpp)
        tear_.mouth = [this](handmesh::V3& m) {   // bite and pull: eating's mouth point
            handmesh::V3 h; float yaw = 0, pitch = 0;
            if (!grab_.head_rot || !grab_.head_rot(h, yaw, pitch)) return false;
            const eat::V v = eat::mouth({h.x, h.y, h.z}, yaw, pitch, eat_.s);
            m = {v.x, v.y, v.z};
            return true;
        };
        tear_.in_shoulder = [this]() { return grab_.zones.current() >= 0; };
        tear_.wav_path = dir_ / "scripts" / "sounds" / "tear_stretch.wav";
        doors_.head = [this](handmesh::V3& h) { float yaw = 0; return head_pose(h, yaw); };
        slides_.event = [this](const std::string& e) { event(e); };
        slides_.head = doors_.head;
        coll_.event = [this](const std::string& e) { event(e); };
        climb_.event = [this](const std::string& e) { event(e); };
        switches_.event = [this](const std::string& e) { event(e); };
        coll_.head = [this](handmesh::V3& h, double& age) {
            headpose::Pose hp;
            if (!head_.get(hp, 100)) return false;
            h = {hp.x, hp.y, hp.z}; age = hp.age_ms; return true;
        };
        grab_.handle_only = [this](API::UObject* a, std::string& n) { return slides_.handle_only(a, n); };
        mapper_.sink.layer_changed = [this](bool on) {
            layer_on_ = on;
            if (snap_turn_) API::VR::set_mod_value("VR_SnapTurn", !on);
            event(on ? "layer on" : "layer off");
        };
    }

    // Render thread: the Claude window's newest picture into the screen's texture (claude_screen_game.hpp).
    void on_present() override { claude_.on_present(); }

    void on_xinput_get_state(uint32_t* retval, uint32_t user_index, XINPUT_STATE* state) override {
        if (retval == nullptr || state == nullptr || *retval != ERROR_SUCCESS) return;
        {
            std::scoped_lock lk(pad_mtx_);
            const auto& g = state->Gamepad;
            pad_.buttons = g.wButtons;
            pad_.lt = g.bLeftTrigger / 255.f; pad_.rt = g.bRightTrigger / 255.f;
            auto ax = [](SHORT v) { return std::clamp(v / 32767.f, -1.f, 1.f); };
            pad_.lx = ax(g.sThumbLX); pad_.ly = ax(g.sThumbLY); pad_.rx = ax(g.sThumbRX); pad_.ry = ax(g.sThumbRY);
            pad_t_ = now_ms();
        }
        if (!seen_pad_) { seen_pad_ = true; log("xinput: first controller state (user %u)", user_index); }
        if (zero_pad_) { auto pkt = state->dwPacketNumber; ZeroMemory(&state->Gamepad, sizeof(state->Gamepad)); state->dwPacketNumber = pkt; }
    }

    void on_pre_engine_tick(API::UGameEngine*, float) override {
        const double t = now_ms();
        perf_frame(t);
        struct ModTime { VotvControls* p; double t0; ~ModTime() { p->perf_mod_ms(now_ms() - t0); } } mod_time{this, t};
        if (t - settings_check_t_ > 1000) { settings_check_t_ = t; load_settings(false); poll_driver_file(); if (trace_) trace_.flush(); }

        if (t - computer_check_t_ > 200) { computer_check_t_ = t; check_computer_view(); check_cursor_screen(); check_main_menu_screen(); }
        if (t - uevr_check_t_ > 1000) { uevr_check_t_ = t; enforce_uevr_values(); }
        if (start_t_win_ == 0) start_t_win_ = t;
        if (!window_done_ && t - start_t_win_ > 5000) { window_done_ = true; window_apply("start"); }
        window_maximize_tick(t);
        // Optimization pass 2026-12-01: the full settings text goes to Lua at once when it changes (parse_settings zeroes
        // cfg_sent_t_), otherwise every 10 s (was 2 s) so a reloaded Lua state still gets it; ~8 scripts parse all of it.
        if (t - cfg_sent_t_ > 10000) { cfg_sent_t_ = t; API::get()->dispatch_lua_event("votv_cfg", settings_text_.c_str()); }
        eyes_.tick(API::get()->get_local_pawn(0));   // view overlays on the eyes (view_overlay_game.hpp)
        climb_.block_vanilla();   // VR climbing: the game's double-jump climb never fires (climb_game.hpp; before the world ticks)

        votv::PadState p;
        double pad_t;
        { std::scoped_lock lk(pad_mtx_); p = pad_; pad_t = pad_t_; }
        trace_right_stick(p);
        {   // Left menu button (/user/hand/left/input/menu/click, UEVR action "systembutton") as PAD_START even if
            // UEVR's XInput emulation doesn't report it: no menu press reached the mapper in any run before 2026-11-29.
            if (sys_action_ == 0) sys_action_ = API::VR::get_action_handle("/actions/default/in/SystemButton");
            const bool sys = sys_action_ != 0 && API::VR::is_action_active(sys_action_, API::VR::get_left_joystick_source());
            if (sys != sys_last_) { sys_last_ = sys; if (sys) event(std::string("menu button down (xinput Start ") + ((p.buttons & votv::PAD_START) ? "also set)" : "not set)")); }
            if (sys) p.buttons |= votv::PAD_START;
        }
        {   // hand mesh: bind, curl from the controllers, skin (runs whatever blocks the key mapping below)
            const float dt = hand_t_ > 0 ? (float)std::clamp((t - hand_t_) / 1000.0, 0.0, 0.1) : 0.f;
            hand_t_ = t;
            typing_tick(t, p);
            notes_.tick(t);   // held note: its page printed on the paper (notes_game.hpp)
            auto msg = hands_.tick(t, dt, p.buttons, p.lt, p.rt);
            if (!msg.empty()) event("hands: " + msg);
            send_tips(t);
            if (t - lit_t_ > 3000) { lit_t_ = t; load_lit_lens(); }
        }
        // Claude on a computer screen (claude_screen_game.hpp): before the focus check, because while Claude has the front
        // the game gets no controller keys (they would type into Claude) but the laser still has to work.
        claude_.tick(p, t, menu_.is_open());
        const bool driving = driver_active(t, p);
        if (driving) pad_t = t;
        const uint16_t raw_buttons = p.buttons;   // physical buttons, before any mod keeps one from the game
        const int use_side = mapper_.s.left_handed ? 0 : 1;

        std::string block;
        if (!mapper_.s.enabled) block = "disabled";
        else if (!game_has_focus()) block = "focus";
        else if (!driving && !API::VR::is_hmd_active()) block = "hmd";
        else if (t - pad_t > 500) block = "no_pad";
        if (!block.empty()) {
            if (block != blocked_) { mapper_.release_all(block); event("blocked: " + block); blocked_ = block; }
            grab_.tick(p, raw_buttons, t, use_side, true, true, hands_);   // finishes a tap, gives the grip back
            doors_.release_all();
            slides_.release_all();
            climb_.release_all();
            coll_.release();
            tear_.release(hands_, grab_.active_side(use_side));
            phys_.reset();
            return;
        }
        if (!blocked_.empty()) { event("unblocked (was " + blocked_ + ")"); blocked_.clear(); }
        menu_tick(p, t);
        mask_for_pointer(p);
        // Control scheme (physmod.hpp): in New, from here to the end of the hand modules only grip+trigger grips exist
        // (raw and p); plain grips are put back for the game after them (phys_restore).
        uint16_t mod_raw = raw_buttons;
        if (phys_.s.on) mod_raw = phys_split(p, raw_buttons, t, use_side);
        // inventory bag on the body (bag_game.hpp): before the holster and everything else that reads the grips, so the
        // bag hand's grip (and the press that takes or stows it) reaches nothing else
        const uint16_t bag_raw = bag_.tick(p, mod_raw, t, use_side, menu_.is_open() || hands_.typing || computer_view_ || seated_view_ || sleep_view_, hands_, grab_);
        if (escape_.tick(API::get()->get_local_pawn(0), (p.buttons & votv::PAD_B) != 0, t)) p.buttons &= ~votv::PAD_B;   // hold B: out of any stuck screen (escape_game.hpp)
        world_input(p, t, use_side);   // laser on a world screen (the inventory over the bag): right after the bag placed it
        // laser on the main computer's own screen while the hands are off its keyboard (pc_laser_game.hpp); its trigger and
        // stick stay with the mapper (left mouse button / wheel), which the game sends to the screen where the laser points
        pclaser_.tick(API::get()->get_local_pawn(0), computer_view_ && term_class_ == "ui_laptop_C" && !hands_.typing && !menu_.is_open() && !world_.showing(),
                      use_side, world_);
        {   // look-at text on a card at the object (look_card_game.hpp), then the flat HUD parts hidden for it (HudParts)
            handmesh::V3 eye; float ey = 0, ep = 0;
            const bool have_eye = grab_.head_rot && grab_.head_rot(eye, ey, ep);
            API::UObject* lpawn = API::get()->get_local_pawn(0);
            look_.tick(lpawn, have_eye, eye, t, menu_.is_open() || hands_.typing || computer_view_ || seated_view_ || sleep_view_, hud_parts_);
            watch_.tick(lpawn, t, hands_, hud_parts_);   // wrist watch (watch_game.hpp)
            compass_.tick(lpawn, t, hands_, hud_parts_); // compass over the hand (compass_game.hpp)
            mg_.tick(lpawn, have_eye, eye, ey, world_);   // server mini games on a world panel (minigame_game.hpp)
            pop_.tick(lpawn, have_eye, eye, world_);      // safe / ATM / alarm clock at their object (popup_game.hpp)
            hud_parts_.set(L"txt_fps", hide_fps_, "FPS counter off (hud3d_fps)");   // ui_UI tick 0036..017E fills it every 0.05 s
            hud_parts_.tick(lpawn, t);
        }
        holster_input(p, t);
        if (!phys_.s.on) { mask_grip_near_keypad(p); mask_grip_on_switch(p); }
        uint16_t hand_raw = busy_hand_mask(p, bag_raw, use_side);   // the hand holding the flashlight can't grab
        // hand pickup / pull (grab_game.hpp): no new pick-ups while the menu, typing, the menu pointer or a
        // computer view has the hands
        // hand on a swing door (door_game.hpp): pushes it, grip holds it; runs first so a grip on a door never
        // reaches hand pickup or the game's E
        // red handle of a sliding base door + grip: the game opens it (slide_game.hpp); before hand pickup too
        // hands/head collision first: everything below reads the hand where the wall stopped it (collide_game.hpp)
        doors_.pass_through(coll_.pass_through);   // free swing-door leaves are moved by doors_, not stopped/shoved
        coll_.tick(t, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_ || seated_view_ || sleep_view_, hands_, grab_.pull_target());
        {   // switches and buttons pressed by hands, the carried item or pushed objects (switch_game.hpp); after collision
            handmesh::V3 hd; double age = 1e9;
            if (coll_.head && coll_.head(hd, age))
                switches_.tick(t, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_ || seated_view_ || sleep_view_, hd, hands_, coll_.s.hand_r, grab_.active_side(use_side));
        }
        // climbing (climb_game.hpp): a grip with the palm on a ledge holds the body. After collision (reads the tracked
        // palm), before doors and hand pickup, so a grip it takes reaches nothing else (not the game's E either)
        hand_raw = climb_.tick(p, hand_raw, t, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_ || seated_view_ || sleep_view_, use_side, hands_, coll_, grab_);
        slides_.tick(p, hand_raw, t, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_, hands_);
        doors_.tick(p, hand_raw, t, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_, hands_);
        // drive box lid: a grip on a closed box's top takes the lid off into that hand (lid_game.hpp); before hand pickup
        hand_raw = lid_.pre(p, hand_raw, t, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_, hands_, grab_);
        grab_.tick(p, hand_raw, t, use_side, menu_.is_open() || hands_.typing || pointer_on_ || computer_view_, false, hands_);
        lid_.post(t, hands_, grab_);   // a lid let go over an open box goes back on
        eat_.tick(t, grab_.active_side(use_side), menu_.is_open() || hands_.typing);   // food held at the mouth: the game's Use = a bite (eat_game.hpp)
        // packet in one hand, other hand grips it and pulls: the game's Use = torn open (tear_game.hpp)
        tear_.tick(p, hand_raw, t, grab_.active_side(use_side), menu_.is_open() || hands_.typing || pointer_on_ || computer_view_, hands_);   // the hand that carries it (either hand)
        // carried broom: its head moved along the floor = the game's sweep there (broom_game.hpp)
        broom_.tick(p, t, grab_.active_side(use_side), menu_.is_open() || hands_.typing || pointer_on_ || computer_view_);
        {   // hands holding the broom -> votv_hands.lua (grab_broom_hand_* placement); resent every second in case Lua reloaded
            const int bh = grab_.broom_hands();
            if (bh != broom_hands_ || t - broom_hands_t_ > 1000) {
                if (bh != broom_hands_) event(std::string("broom: hand placement for ") + (bh == 0 ? "no hand" : bh == 1 ? "the left hand" : bh == 2 ? "the right hand" : "both hands"));
                broom_hands_ = bh; broom_hands_t_ = t;
                char b[16]; snprintf(b, sizeof b, "%d %d", bh & 1, (bh >> 1) & 1);
                API::get()->dispatch_lua_event("votv_broom_hand", b);
            }
        }
        if (phys_.s.on) phys_restore(p, use_side);
        update_term_keys();
        // trigger aimed at the delivery drone with empty hands: the game's Open action, not the left click that gives
        // the game's "error no interface" hint (drone_game.hpp)
        drone_.tick(p, mapper_.s.left_handed, mapper_.s.trigger_press, mapper_.s.trigger_release, !mapper_.trigger_action[1].empty(),
                    menu_.is_open() || hands_.typing || pointer_on_ || computer_view_ || seated_view_ || sleep_view_);
        mapper_.update(p, t);
        smooth_turn(p, t);
    }

    // Finger touch: index fingertips (world cm) to votv_touch.lua every tick, "<side> <pointing> x y z" per hand
    // separated by ';' (side 0 left, 1 right). Only while touch_on. Also notes which fingertip is within
    // touch_block_cm of a keypad (passwordLock_C actor), for mask_grip_near_keypad.
    void send_tips(double t) {
        tip_near_[0] = tip_near_[1] = false;
        if (!touch_on_) return;
        if (t - lock_scan_t_ > 2000) {
            lock_scan_t_ = t;
            if (lock_cls_ == nullptr) lock_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/passwordLock.passwordLock_C");
            auto* cls = lock_cls_;
            locks_.clear();
            if (cls != nullptr) for (auto* o : cls->get_objects_matching(false)) locks_.push_back(o);
            if (locks_.size() != locks_logged_) { locks_logged_ = locks_.size(); event("touch: keypads in level " + std::to_string(locks_.size())); }
        }
        std::string out;
        for (int side = 0; side < 2; ++side) {
            handmesh::V3 w, lp; bool pointing = false;
            if (!hands_.tip_world(side, w, pointing, &lp)) { if (!tip_fail_logged_[side]) { tip_fail_logged_[side] = true; event(std::string("touch: no fingertip for the ") + (side ? "right" : "left") + " hand yet"); } continue; }
            // world tip, then the same tip in the hand mesh component's own space (votv_touch.lua re-places it with
            // the component's transform at its own tick, so player movement/turning in between doesn't leave it behind)
            char b[160]; snprintf(b, sizeof b, "%d %d %.2f %.2f %.2f %.3f %.3f %.3f;", side, pointing ? 1 : 0, w.x, w.y, w.z, lp.x, lp.y, lp.z);
            out += b;
            for (auto* o : locks_) {
                if (!API::UObjectHook::exists(o)) continue;
                handmesh::V3 l;
                if (!handmesh::HandMeshes::vec_call(o, L"K2_GetActorLocation", l)) continue;
                const handmesh::V3 d = l - w;
                if (d.dot(d) < touch_block_cm_ * touch_block_cm_) { tip_near_[side] = true; break; }
            }
        }
        if (!out.empty()) API::get()->dispatch_lua_event("votv_tip", out.c_str());
    }

    // New control scheme: decide each grip at its press (physmod.hpp). Returns raw with only the grip+trigger grips; p
    // keeps only those too (and loses the trigger of a hand that just started one), until phys_restore.
    uint16_t phys_split(votv::PadState& p, uint16_t raw, double t, int use_side) {
        const uint16_t G = votv::PAD_LSHOULDER | votv::PAD_RSHOULDER;
        const float trig[2] = {p.lt, p.rt};
        const physmod::Out o = phys_.step(raw & G, trig, t);
        if (!o.event.empty()) event("controls: " + o.event);
        if (o.interact_start == use_side) {   // plain grip on the Use hand = the game's E: same rules as before, see interact_veto
            const bool layer = (raw & (use_side ? votv::PAD_LSHOULDER : votv::PAD_RSHOULDER)) != 0;
            const bool blocked = menu_.is_open() || hands_.typing || pointer_on_ || computer_view_ || seated_view_ || sleep_view_;
            const std::string why = blocked ? std::string() : grab_.interact_veto(use_side, layer, hands_);
            if (!why.empty()) { phys_.veto(use_side); event("controls: plain grip kept from the game: " + why); }
        }
        uint16_t inter = 0, phys = 0;
        for (int side = 0; side < 2; ++side) {
            const uint16_t bit = physmod::Mod::kBits[side];
            if (phys_.state(side) == physmod::St::Interact) inter |= bit;
            if (phys_.state(side) == physmod::St::Phys) phys |= bit;
            if (phys_.trig_masked(side)) (side ? p.rt : p.lt) = 0;   // the trigger of grip+trigger never reaches the game
        }
        phys_interact_ = inter & p.buttons;   // a grip the menu or pointer already took stays taken
        p.buttons = (p.buttons & ~G) | (p.buttons & phys);
        return (raw & ~G) | phys;
    }
    // After the hand modules: grip+trigger grips never reach the game (not as E, not as the layer); plain grips do,
    // except the Use grip of a hand busy with the flashlight. Keypad and switch rules apply to plain grips only.
    void phys_restore(votv::PadState& p, int use_side) {
        const uint16_t G = votv::PAD_LSHOULDER | votv::PAD_RSHOULDER;
        uint16_t inter = phys_interact_;
        const uint16_t use_bit = use_side ? votv::PAD_RSHOULDER : votv::PAD_LSHOULDER;
        if (busy_[use_side]) inter &= ~use_bit;
        p.buttons = (p.buttons & ~G) | inter;
        mask_grip_near_keypad(p);
        mask_grip_on_switch(p);
    }

    // Flashlight holster (flash_holster=1; user 2026-11-29: "physical holster placement on the body, so I can pull it
    // out and then ... turn it on and off with the press of a button on the matching controller"). votv_hands.lua owns
    // the holster and flags each hand through BoundsScale: 21/23 = holding the flashlight, 22/23 = hand at the holster.
    // A grip press at the holster is kept from the game (left grip is the layer) and sent to Lua as "grab <side>"
    // (Lua draws or stows). While a hand holds it, that hand's trigger sends the game's flashlight key (tap = on/off,
    // hold = beam mode, exactly as the keyboard F in mainPlayer_C), instead of its normal action.
    // Busy hand (flash_busy=1; user 2026-12-01: "If I am wielding a tool like it in my hand, I want that hand to register
    // as unavailable for grabbing things"): while a hand holds the flashlight (flag 21/23) its grip is hidden from
    // sliding doors, swing doors, hand pickup / pull and tearing, and when it is the Use hand also from the game's E
    // (the game's own pickup). Stays busy until that grip is let go, so the grip that stows it doesn't grab next.
    uint16_t busy_hand_mask(votv::PadState& p, uint16_t raw, int use_side) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        for (int side = 0; side < 2; ++side) {
            const int f = hands_.flag(side);
            const bool holding = flash_busy_ && (f == 21 || f == 23);
            const bool busy = holding || (busy_[side] && (raw & bits[side]) != 0);
            if (busy != busy_[side]) {
                busy_[side] = busy;
                event(std::string("busy hand: ") + (side ? "right" : "left") + (busy ? " hand holds the flashlight: its grip won't grab, pull, open or use" : " hand is free again"));
            }
            if (!busy) continue;
            raw &= ~bits[side];
            if (side == use_side) p.buttons &= ~bits[side];
        }
        return raw;
    }

    void holster_input(votv::PadState& p, double t) {
        mapper_.stick_flash[0] = mapper_.stick_flash[1] = false;
        if (!flash_holster_) { holster_masked_[0] = holster_masked_[1] = false; return; }
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        for (int side = 0; side < 2; ++side) {
            const int f = hands_.flag(side);
            const bool holding = f == 21 || f == 23, at_holster = f == 22 || f == 23;
            const int logical = mapper_.s.left_handed ? 1 - side : side;
            if (holding) mapper_.stick_flash[logical] = true;   // was the trigger (user 2026-11-29 18:36: stick click instead)
            if (holding != holster_holding_[side]) { holster_holding_[side] = holding; event(std::string("flashlight: ") + (side ? "right" : "left") + (holding ? " hand holds it, its stick click = flashlight" : " hand let go")); }
            const bool down = (p.buttons & bits[side]) != 0;
            if (down && !holster_grip_was_[side]) {
                holster_masked_[side] = at_holster;
                // every grip press goes to Lua (run 18:08: no grab ever fired; Lua logs the hand-to-holster distance and
                // also decides itself, so a flag that arrived a tick late doesn't lose the grab). Kept from the game only
                // when the flag said "at the holster" at press time.
                event(std::string("flashlight: ") + (side ? "right" : "left") + " grip, flag " + std::to_string(f) + (at_holster ? " (at the holster, kept from the game)" : "")
                      + (!holding && draw_ms_ > 0 ? ", draw needs the grip held " + std::to_string((int)draw_ms_) + " ms" : ""));
                if (!holding && draw_ms_ > 0) { draw_pend_[side] = t; draw_flag_[side] = at_holster; }
                else API::get()->dispatch_lua_event("votv_flash", (std::string("grip ") + (side ? "1 " : "0 ") + (at_holster ? "1" : "0")).c_str());
            }
            // Draw hold (flash_draw_ms): drawing waits until the grip has been held this long, so a quick grip near the
            // hip (reaching for something) doesn't pull the flashlight out. Stowing stays instant.
            if (draw_pend_[side] > 0) {
                if (down && t - draw_pend_[side] >= draw_ms_) {
                    event(std::string("flashlight: ") + (side ? "right" : "left") + " grip held " + std::to_string((int)(t - draw_pend_[side])) + " ms, sent as a draw");
                    API::get()->dispatch_lua_event("votv_flash", (std::string("grip ") + (side ? "1 " : "0 ") + (draw_flag_[side] ? "1" : "0")).c_str());
                    draw_pend_[side] = 0;
                } else if (!down) {
                    event(std::string("flashlight: ") + (side ? "right" : "left") + " grip let go after " + std::to_string((int)(t - draw_pend_[side])) + " ms (draw hold " + std::to_string((int)draw_ms_) + " ms): not drawn");
                    draw_pend_[side] = 0;
                }
            }
            if (!down) holster_masked_[side] = false;
            holster_grip_was_[side] = down;
            if (holster_masked_[side]) p.buttons &= ~bits[side];
        }
    }

    // The game's lit flashlight material (inst_flashlight_lit: mat_object with static switch useEmissive and
    // tex_fleshlight_glow) isn't referenced by any Blueprint, so it's not in memory and UEVR Lua's soft-object load
    // returns nothing (runs 18:16, 18:28). Loaded here with KismetSystemLibrary::LoadAsset_Blocking and a hand-built
    // TSoftObjectPtr (FWeakObjectPtr 8, tag 4 + pad, FSoftObjectPath{FName, FString}); votv_hands.lua finds it by
    // name and keeps it referenced from the flashlight model's material slot 1.
    void load_lit_lens() {
        static const wchar_t* kPath = L"/Game/meshes/flashlight/inst_flashlight_lit.inst_flashlight_lit";
        if (lit_done_ || !flash_lit_) return;
        if (API::get()->find_uobject(L"MaterialInstanceConstant /Game/meshes/flashlight/inst_flashlight_lit.inst_flashlight_lit") != nullptr) {
            lit_done_ = true; event("flashlight: lit lens material in memory"); return;
        }
        if (++lit_tries_ > 5) { lit_done_ = true; event("flashlight: lit lens material could not be loaded"); return; }
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetSystemLibrary");
        if (cls == nullptr) return;
        auto* cdo = cls->get_class_default_object();
        auto* fn = cls->find_function(L"LoadAsset_Blocking");
        if (cdo == nullptr || fn == nullptr) { lit_done_ = true; event("flashlight: LoadAsset_Blocking not found"); return; }
        auto* pa = fn->find_property(L"Asset");
        auto* pr = fn->find_property(L"ReturnValue");
        if (pa == nullptr || pr == nullptr) { lit_done_ = true; event("flashlight: LoadAsset_Blocking params not found"); return; }
        std::vector<uint8_t> buf(std::max(128, fn->get_properties_size()), 0);
        struct SoftPtr { int32_t idx, serial, tag, pad; API::FName name; void* sub_data; int32_t sub_num, sub_max; };
        static_assert(sizeof(SoftPtr) == 40, "TSoftObjectPtr layout");
        SoftPtr sp{-1, 0, 0, 0, API::FName(kPath), nullptr, 0, 0};
        std::memcpy(buf.data() + pa->get_offset(), &sp, sizeof(sp));
        cdo->process_event(fn, buf.data());
        API::UObject* got = nullptr;
        std::memcpy(&got, buf.data() + pr->get_offset(), sizeof(got));
        event(std::string("flashlight: lit lens load ") + (got != nullptr ? "ok" : "returned nothing") + " (try " + std::to_string(lit_tries_) + ")");
        if (got != nullptr) lit_done_ = true;
    }

    // The game's look target (mainPlayer_C.lookAtActor, set by LookAtFunction from the aim ray) is a keypad.
    bool looking_at_keypad() {
        if (lock_cls_ == nullptr) return false;
        auto* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr) return false;
        for (auto* name : {L"lookAtActor", L"LookAtActor"}) {
            auto* pp = pawn->get_property_data<API::UObject*>(name);
            if (pp == nullptr) continue;
            API::UObject* a = *pp;
            return a != nullptr && API::UObjectHook::exists(a) && a->is_a(lock_cls_);
        }
        if (!lookat_missing_logged_) { lookat_missing_logged_ = true; event("touch: mainPlayer lookAtActor property not found"); }
        return false;
    }

    // Grip = E (right) / layer (left). A grip press that starts with that hand's fingertip near a keypad is the
    // pointing pose for pressing keys with the finger, so it is kept from the mapper until released (otherwise E
    // would also press the key under the look ray). touch_block_use=0 turns this off.
    // A grip pressed on a switch this hand just pressed by touch is kept from the game, else the game's E would
    // toggle it straight back (switch_game.hpp; menu Switches > Grip on a pressed switch).
    void mask_grip_on_switch(votv::PadState& p) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        for (int side = 0; side < 2; ++side) {
            const bool down = (p.buttons & bits[side]) != 0;
            if (down && !sw_grip_was_[side]) {
                sw_grip_masked_[side] = switches_.hand_on_switch(side);
                if (sw_grip_masked_[side]) event(std::string("switches: ") + (side ? "right" : "left") + " grip kept from the game (that hand just pressed a switch; E would toggle it back)");
            }
            if (!down) sw_grip_masked_[side] = false;
            sw_grip_was_[side] = down;
            if (sw_grip_masked_[side]) p.buttons &= ~bits[side];
        }
    }
    bool sw_grip_was_[2] = {false, false}, sw_grip_masked_[2] = {false, false};

    void mask_grip_near_keypad(votv::PadState& p) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        for (int side = 0; side < 2; ++side) {
            const int hand = side;   // pad bits here are physical (the mapper swaps for left-handed itself)
            const bool down = (p.buttons & bits[side]) != 0;
            if (down && !grip_was_[side]) {
                const bool tip_close = tip_near_[hand];
                // user 17:30: keys must only be pressed by the finger, not by aiming at them and pressing grip (E)
                const bool use_grip = side == (mapper_.s.left_handed ? 0 : 1);   // the grip that sends E
                const bool aimed = !tip_close && use_grip && touch_block_aim_ && looking_at_keypad();
                grip_masked_[side] = touch_on_ && touch_block_use_ && (tip_close || aimed);
                if (grip_masked_[side]) event(std::string("touch: ") + (hand ? "right" : "left") + " grip kept from the game (" + (tip_close ? "fingertip at a keypad" : "aimed at a keypad") + ")");
            }
            if (!down) grip_masked_[side] = false;
            grip_was_[side] = down;
            if (grip_masked_[side]) p.buttons &= ~bits[side];
        }
    }

    // Menu laser pointer (main-menu thread's votv_pointer.dll) owns the pointing hand's trigger, stick and A
    // while a flat menu is shown. Those inputs stay masked here until physically released after it lets go.
    bool pointer_active() {
        HMODULE m = GetModuleHandleW(L"votv_pointer.dll");
        if (m == nullptr) return false;
        using Fn = bool (*)();
        auto fn = (Fn)GetProcAddress(m, "votv_pointer_active");
        return fn != nullptr && fn();
    }
    // World screens (world_ui_game.hpp, docs/HUD-INVENTORY.md): the laser is the hand without the bag (else the Use hand).
    // Its trigger = left click, its lower face button (A / X) = right click, its stick up/down = wheel. While a world
    // screen is up those stay away from the game (the game is in its UI-only input mode then anyway).
    void world_input(votv::PadState& p, double t, int use_side) {
        const int bs = baggame::g_side.load();
        const int ls = bs >= 0 ? 1 - bs : use_side;
        float& trig = ls ? p.rt : p.lt;
        float& sx = ls ? p.rx : p.lx;
        float& sy = ls ? p.ry : p.ly;
        const uint16_t btn = ls ? votv::PAD_A : votv::PAD_X;
        if (trig >= mapper_.s.trigger_press) world_trig_ = true;
        else if (trig < mapper_.s.trigger_release) world_trig_ = false;
        world_.laser(ls, world_trig_, (p.buttons & btn) != 0, sy, t);
        if (!world_.showing()) return;
        trig = 0; sx = 0; sy = 0;
        p.buttons &= ~btn;
    }
    // Inventory key / Escape while a world screen is up: the screen's own end() (ui_FreeLayoutInventory.end: Collapsed,
    // game input back); the bag then puts the widget back on the flat HUD, closed.
    void world_close(const std::string& key) {
        API::UObject* w = world_.hosted();
        if (w == nullptr) return;
        if (mg_.hosting(world_)) {   // ui_serverMinigame OnKeyDown 084D: quitServer (end(false))
            grabgame::Call q(w, L"quitServer");
            const bool ok = q.run();
            event("mini game: " + key + " quits it the game's way (quitServer) " + (ok ? "ok" : "FAILED"));
            return;
        }
        if (pop_.hosting(world_)) {   // ui_safe / ui_atm / ui_alarmClock OnKeyUp: Escape -> quit(); other screens: their own close
            const wchar_t* used = nullptr;
            for (const wchar_t* fn : {L"quit", L"quitServer", L"exit", L"end", L"close"}) { grabgame::Call q(w, fn); if (q.ok()) { q.run(); used = fn; break; } }
            if (used == nullptr) { grabgame::Call v(w, L"SetVisibility"); v.set(L"InVisibility", (uint8_t)1); v.run(); world_.hide("closed by key, no close function: hidden"); }
            event("pop-up: " + key + " closes the " + world_.what() + (used ? " with its own " + worldui::HudParts::narrow(used) + "()" : " by hiding it (no close function)"));
            return;
        }
        grabgame::Call c(w, L"end");
        const bool ok = c.run();
        event("world screen: " + key + " closes it the game's way (end()) " + (ok ? "ok" : "FAILED: it has no end(), put back on the flat HUD instead"));
        if (!ok) world_.hide("closed by key, no end()");
    }

    void mask_for_pointer(votv::PadState& p) {
        const int bag_side = baggame::g_side.load();   // bag in one hand: the laser is the other hand (votv_pointer.dll)
        const bool lh = bag_side >= 0 ? bag_side == 1 : mapper_.s.left_handed;
        float& trig = lh ? p.lt : p.rt;
        float& sx = lh ? p.lx : p.rx;
        float& sy = lh ? p.ly : p.ry;
        const uint16_t btn = lh ? votv::PAD_X : votv::PAD_A;
        const bool on = pointer_active();
        if (on != pointer_on_) { pointer_on_ = on; event(on ? "pointer active: trigger/stick/A masked" : "pointer inactive"); }
        if (on) { mask_trig_ = mask_stick_ = mask_btn_ = true; }
        else {
            if (mask_trig_ && trig < mapper_.s.trigger_release) mask_trig_ = false;
            if (mask_stick_ && std::fabs(sx) < turn_deadzone_ && std::fabs(sy) < turn_deadzone_) mask_stick_ = false;
            if (mask_btn_ && !(p.buttons & btn)) mask_btn_ = false;
        }
        if (mask_trig_) trig = 0;
        if (mask_stick_) { sx = 0; sy = 0; }
        if (mask_btn_) p.buttons &= ~btn;
    }

    // Smooth turn (default; user 2026-11-27: "I hate snap turning"): right stick X outside the grip layer turns
    // the player at up to ctl_turn_speed deg/s. Method 0: the game's own AddControllerYawInput on the pawn
    // (Val * InputYawScale degrees, scale assumed 2.5, setting ctl_yaw_scale); method 1: UEVR's VR rotation offset.
    void smooth_turn(const votv::PadState& p, double t) {
        const double dt = turn_t_ > 0 ? std::min(100.0, t - turn_t_) / 1000.0 : 0.0;
        turn_t_ = t;
        if (snap_turn_ || layer_on_ || dt <= 0) return;
        const float dz = turn_deadzone_, ax = std::fabs(p.rx);
        if (ax <= dz) { if (turning_) { turning_ = false; event("smooth turn stop"); } return; }
        const float k = (ax - dz) / (1.f - dz);
        const float deg = (p.rx > 0 ? 1.f : -1.f) * k * k * turn_speed_ * (float)dt;   // squared curve: fine control near centre
        if (!turning_) { turning_ = true; event("smooth turn start (method " + std::to_string(turn_method_) + ")"); }
        if (turn_method_ == 0) {
            auto pawn = API::get()->get_local_pawn(0);
            if (pawn == nullptr) return;
            struct { float Val; } params{deg / yaw_scale_};
            pawn->call_function(L"AddControllerYawInput", &params);
        } else {
            UEVR_Quaternionf q{};
            API::get()->param()->vr->get_rotation_offset(&q);
            const float h = -deg * 3.14159265f / 360.f;   // half angle, yaw about the up axis (Y in UEVR's space)
            const float c = std::cos(h), s = std::sin(h);
            UEVR_Quaternionf r{q.w * c - q.y * s, q.x * c - q.z * s, q.w * s + q.y * c, q.x * s + q.z * c};   // q * yaw(h)
            API::get()->param()->vr->set_rotation_offset(&r);
        }
    }

    // Head pose in the world: head_pose.hpp (UEVR's final eye views, indices 1/2).
    void on_post_calculate_stereo_view_offset(UEVR_StereoRenderingDeviceHandle, int view_index, float, UEVR_Vector3f* pos,
                                              UEVR_Rotatorf* rot, bool is_double) override {
        head_.on_view(view_index, pos, rot, is_double);
        if (view_index == 2) {   // both eyes of this frame known: move the eye overlay quad before the scene is drawn
            headpose::Pose hp;
            if (head_.get(hp, 100)) eyes_.on_views({hp.x, hp.y, hp.z}, {hp.pitch, hp.yaw, hp.roll});
        }
    }

    // ---- in-headset settings menu (settings_menu.hpp rows/logic, menu_panel.hpp drawing) ----
    // Left grip + B opens it (user 2026-11-29 18:32; replaces hold-B, which kept B's drop until release). Plain B is
    // the game's drop again at once; layer + B (was offhand) now only opens the menu. While open the menu owns the
    // right stick, A, B, Y and the right trigger (laser click); the left stick still walks.
    void menu_tick(votv::PadState& p, double t) {
        // Physical right B from UEVR's per-hand action as well as the pad bit: run 2026-11-29_18-34-17 had left grip
        // + "x" pressed 14 times and no "b" at all, so with the left grip held the pad may not report right B as B.
        if (!menu_act_tried_) {
            menu_act_tried_ = true;
            act_b_right_ = API::VR::get_action_handle("/actions/default/in/BButtonRight");
            act_a_right_ = API::VR::get_action_handle("/actions/default/in/AButtonRight");
        }
        const bool act_b = act_b_right_ && API::VR::is_action_active_any_joystick(act_b_right_);
        const bool act_a = act_a_right_ && API::VR::is_action_active_any_joystick(act_a_right_);
        const bool b = (p.buttons & votv::PAD_B) != 0 || act_b, y = (p.buttons & votv::PAD_Y) != 0, a = (p.buttons & votv::PAD_A) != 0;
        {   // diagnostics: what a face-button press looks like (pad bits vs UEVR right-hand actions), once per change
            const uint16_t face = p.buttons & (votv::PAD_A | votv::PAD_B | votv::PAD_X | votv::PAD_Y | votv::PAD_LSHOULDER);
            const int key = face | (act_a ? 0x10000 : 0) | (act_b ? 0x20000 : 0);
            if (key != face_log_ && (face & ~votv::PAD_LSHOULDER || act_a || act_b)) {
                char fb[128]; snprintf(fb, sizeof fb, "menu: buttons pad A%d B%d X%d Y%d Lgrip%d, uevr right A%d B%d",
                    !!(face & votv::PAD_A), !!(face & votv::PAD_B), !!(face & votv::PAD_X), !!(face & votv::PAD_Y), !!(face & votv::PAD_LSHOULDER), act_a, act_b);
                event(fb);
            }
            face_log_ = key;
        }
        if (!menu_.is_open()) {
            if (t - menu_prep_t_ > 2000) {   // panel parts made early (hidden): UEVR must have moved the head/beam before an open
                menu_prep_t_ = t;
                bool twod = false;
                try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
                auto* pawn = API::get()->get_local_pawn(0);
                if (pawn && !twod && !panel_.ready() && !panel_.ensure(pawn, mapper_.s.left_handed ? 0 : 1) && panel_.last_error != prep_err_) { prep_err_ = panel_.last_error; event("menu: panel not made: " + prep_err_); }
            }
            const bool grip = (p.buttons & votv::PAD_LSHOULDER) != 0;
            if (b && !b_was_ && grip) { b_used_ = true; menu_open(t); }
            if (!b) b_used_ = false;
            b_was_ = b;
            if (b_used_) p.buttons &= ~(act_b ? (votv::PAD_B | votv::PAD_X) : votv::PAD_B);   // the opening (or closing) B press never reaches the game
            if (!menu_.is_open()) { menu_save_if_due(t); return; }
        } else {
            if (b && !b_was_) b_used_ = false;
            b_was_ = b;
        }
        menu_.now_hint_ = t;
        int f = 0;
        if (flat_open_) {   // main menu: open while the 2D screen and the menu widget it sits on are shown
            bool twod = false;
            try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
            if (!twod || !flat_.host_ok()) { event(std::string("menu: main menu screen gone (") + (twod ? "menu widget hidden" : "2D screen off") + "), closed"); menu_close(t); return; }
        } else if (!panel_.ready()) { event("menu: panel gone (level change), closed"); menu_close(t); return; }
        if (b && !b_used_ && !b_back_) { b_back_ = true; f |= menu_.back(); }
        if (!b) b_back_ = false;
        if (y && !y_was_) f |= menu_.back();
        y_was_ = y;
        const bool lh = mapper_.s.left_handed;
        f |= menu_.update(lh ? p.lx : p.rx, lh ? p.ly : p.ry, a, t);
        float u = -1, v = -1, dist = 0;
        const float trig = lh ? p.lt : p.rt;
        bool hit = false;
        if (flat_open_) {   // the main-menu cursor (OS mouse moved by votv_pointer) points
            hit = flat_.mouse_uv(u, v) && u >= 0 && u <= 1 && v >= 0 && v <= 1;
            if (!hit) u = v = -1;
        } else {
            hit = panel_.hit(u, v, dist);
            if (hit) panel_.set_beam_length(dist); else { u = v = -1; panel_.set_beam_length(60); }
        }
        if (t - laser_log_t_ > 1000) {   // diagnostics while open: is the laser on the panel
            laser_log_t_ = t;
            char lb[96];
            if (hit) snprintf(lb, sizeof lb, "menu: laser on panel u %.2f v %.2f, %.0f cm", u, v, dist);
            else snprintf(lb, sizeof lb, "menu: laser off the panel");
            event(lb);
        }
        f |= menu_.point(u, v, trig > mapper_.s.trigger_press);
        menu_result(f, t);
        if (flat_open_ && flat_reflow_) {   // "Size on main menu" changed: placed again at the new size
            flat_reflow_ = false;
            if (!flat_.open(menu_num("vrmenu_flat_size", 80))) { event("menu: main menu screen: " + flat_.last_error + ", closed"); menu_close(t); return; }
            event("menu: " + flat_.last_place);
            flat_.draw(menu_.draw(t));
        }
        if (menu_.is_open() && menu_.dirty()) { if (flat_open_) flat_.draw(menu_.draw(t)); else panel_.draw(menu_.draw(t)); }
        // the menu owns these while open; released ones stay masked until let go (no stray drop/jump/fire after)
        p.buttons &= ~(votv::PAD_A | votv::PAD_B | votv::PAD_Y);
        if (lh) { p.lx = p.ly = 0; p.lt = 0; } else { p.rx = p.ry = 0; p.rt = 0; }
        menu_save_if_due(t);
    }

    float menu_num(const char* key, float def) const {
        const std::string v = menu_.store.get(key, "");
        if (!v.empty()) return (float)atof(v.c_str());
        if (auto* r = menu_.row_for_key(key)) return r->def;
        return def;
    }

    void menu_open(double t) {
        // Main menu (run 2026-12-01_00-34-54: six "not in the flat 2D menu screen" refusals): UEVR's 2D screen shows
        // the game's flat picture, where the 3D panel can't be seen, so the menu is drawn there as game UI (flat_menu.hpp).
        bool twod = false;
        try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
        flat_open_ = false;
        if (twod) {
            if (!flat_.open(menu_num("vrmenu_flat_size", 80))) { event("menu: can't open on the main menu screen: " + flat_.last_error); return; }
            flat_open_ = true;
            flat_reflow_ = false;
        } else {
            auto* pawn = API::get()->get_local_pawn(0);
            if (pawn == nullptr) { event("menu: can't open: no player pawn"); return; }
            if (!panel_.ensure(pawn, mapper_.s.left_handed ? 0 : 1)) { event("menu: can't open: " + panel_.last_error); return; }
            handmesh::V3 head; float yaw = 0;
            if (!head_pose(head, yaw)) { event("menu: can't open: no head pose from UEVR yet"); return; }
            if (!menu_logged_) {
                menu_logged_ = true;
                event("menu: panel ready (material " + panel_.material_name + ", font " + panel_.font_name + ")");
            }
        }
        // UEVR rows not set by the user show what UEVR has now
        for (auto& r : menu_.rows) {
            if (r.key.rfind("uevr.", 0) != 0 || menu_.store.user.count(r.key)) continue;
            try {
                const std::string v = API::VR::get_mod_value<std::string>(r.key.substr(5));
                r.def = v == "true" ? 1.f : (v == "false" ? 0.f : (float)atof(v.c_str()));
            } catch (...) {}
        }
        // Main menu screen rows not set by the user show the HUD's current value (the menu uses it until changed)
        for (auto& r : menu_.rows) {
            if (menu_.store.user.count(r.key)) continue;
            for (auto& m : kMainMenuScreen) {
                if (r.key != m.key) continue;
                try { r.def = (float)atof(API::VR::get_mod_value<std::string>(m.uevr).c_str()); } catch (...) {}
            }
        }
        menu_.show_dev = menu_num("vrmenu_dev", 0) != 0;
        {   // Haunt page shows the Haunt mod's current file (it may have been changed in its flat F7 menu)
            const int n = haunt::import_into(menu_.store);
            if (n > 0) event("menu: haunt settings read (" + std::to_string(n) + " keys) from " + haunt::settings_file().string());
        }
        menu_.open(t);
        laser_log_t_ = 0;
        if (flat_open_) {
            event("menu: " + flat_.last_place);
            flat_.draw(menu_.draw(t));
            event("menu: open on the main menu screen (page " + menu_.page() + "), pointer = the main-menu cursor");
            return;
        }
        menu_place();
        event("menu: " + panel_.last_place + " (head from the " + yaw_src_ + ")");
        panel_.set_visible(true, menu_num("vrmenu_beam", 1) != 0);
        panel_.draw(menu_.draw(t));
        event("menu: open (page " + menu_.page() + ", font " + std::to_string((int)panel_.font_px()) + " px)");
    }
    void menu_place() {
        if (flat_open_) return;   // the main-menu version is always centred on the flat screen
        handmesh::V3 head; float yaw = 0;
        if (!head_pose(head, yaw)) return;
        panel_.place(head, yaw, menu_num("vrmenu_dist", 75), menu_num("vrmenu_down", 8), menu_num("vrmenu_right", 0),
                     menu_num("vrmenu_width", 62), menu_num("vrmenu_tilt", 0));
    }
    void menu_close(double t) {
        menu_.close();
        if (flat_open_) { flat_.close(); flat_open_ = false; } else panel_.set_visible(false, false);
        b_used_ = true;   // a B still held after closing doesn't reopen it
        menu_save_due_ = t;   // remembers the page and row
        event("menu: closed");
    }
    void menu_result(int f, double t) {
        if (f & vmenu::kChanged) {
            const std::string k = menu_.changed_key;
            event("menu: " + k + "=" + menu_.store.get(k, "(default)"));
            menu_apply(k);
            menu_save_due_ = (f & vmenu::kSaveNow) ? t : t + 1000;
        }
        if (f & vmenu::kAction) {
            switch (menu_.action) {
                case vmenu::kActSaveDefaults: {
                    std::string out = "# VOTV VR: every current value (shipped file + your menu changes), written by the menu " + stamp() + ".\n" + menu_.store.merged();
                    out += "\n# Not part of votv_controls.txt (UEVR mod values, votv_marks.txt):\n";
                    for (auto& [k, v] : menu_.store.user) if (k.rfind("uevr.", 0) == 0 || k.rfind("marks.", 0) == 0) out += "# " + k + "=" + v + "\n";
                    write_file(dir_ / "votv_controls_defaults.txt", out);
                    event("menu: wrote votv_controls_defaults.txt");
                    break;
                }
                case vmenu::kActRecentre: API::VR::recenter_view(); event("menu: recentre"); break;
                case vmenu::kActReplace: menu_place(); event("menu: placed again"); break;
                case vmenu::kActReloadFiles: settings_mtime_ = {}; user_mtime_ = {}; load_settings(true); event("menu: files reloaded"); break;
                case vmenu::kActTearPreview: tear_.preview(false); break;
                case vmenu::kActTearRip: tear_.preview(true); break;
                case vmenu::kActMaxFood: cheat_fill(L"save_food", "hunger"); break;
                case vmenu::kActMaxSleep: cheat_fill(L"save_sleep", "energy"); break;
                case vmenu::kActFlashBattery: cheat_flash_battery(); break;
                case vmenu::kActHauntPanic: event(haunt::send("panic") ? "menu: haunt panic sent" : "menu: haunt inbox not writable"); break;
                default:
                    if (menu_.action >= vmenu::kActHauntTest && menu_.action < vmenu::kActHauntTest + haunt::kTestCount) {
                        const std::string cmd = std::string("test ") + haunt::kTests[menu_.action - vmenu::kActHauntTest];
                        event(haunt::send(cmd) ? "menu: haunt sent '" + cmd + "' (fires in 3 s if the Haunt mod is loaded)" : "menu: haunt inbox not writable");
                    }
                    break;
            }
            menu_.action = vmenu::kActNone;
        }
        if (f & vmenu::kCloseRequested) menu_close(t);
    }
    // One changed key ("*" = reset: everything). Controls/Lua keys: rebuild the settings text (sent to the Lua
    // scripts at once); uevr.* keys: UEVR mod values; marks.* keys: the deployed votv_marks.txt.
    void menu_apply(const std::string& k) {
        const bool all = k == "*";
        if (all || (k.rfind("uevr.", 0) != 0 && k.rfind("marks.", 0) != 0 && k.rfind("haunt.", 0) != 0)) parse_settings(false);
        if (all || k.rfind("haunt.", 0) == 0)
            event(haunt::export_from(menu_.store) ? "menu: haunt settings written to " + haunt::settings_file().string()
                                                  : "menu: could not write " + haunt::settings_file().string());
        if (all || k.rfind("uevr.", 0) == 0) apply_uevr_keys(all ? "" : k);
        if (all || k.rfind("marks.", 0) == 0) apply_marks_keys();
        if (k == "vrmenu_beam" && !flat_open_) panel_.set_visible(true, menu_num("vrmenu_beam", 1) != 0);
        if (k == "vrmenu_flat_size" && flat_open_) flat_reflow_ = true;
        if (mm_screen_ && (all || k.rfind("mm_ui_", 0) == 0)) mm_apply_live(all ? "" : k);   // main menu shown now: seen at once
        if (k == "vrmenu_dev") menu_.show_dev = menu_num("vrmenu_dev", 0) != 0;
        if (all || k.rfind("win_", 0) == 0) window_apply("menu");
    }
    // Game window on the desktop (menu > Game window). The game's lib.setSettings runs "r.setRes WxHf" (exclusive
    // fullscreen) whenever the window reports fullscreen, but skips the window when it is windowed. run-vr.ps1 starts
    // the game with -windowed -ResX -ResY from the same keys; this puts the window right at start and on a change.
    void window_apply(const char* why) {
        static const int kW[] = {1280, 1600, 1920, 960}, kH[] = {720, 900, 1080, 540};
        const bool on = menu_num("win_windowed", 1) != 0;
        const int i = std::clamp((int)menu_num("win_size", 0), 0, 3);
        if (!on) { event(std::string("window (") + why + "): windowed off, the game's own fullscreen comes back next start"); return; }
        wchar_t cmd[64]; swprintf(cmd, 64, L"r.setRes %dx%dw", kW[i], kH[i]);
        API::get()->execute_command(cmd);
        const bool mx = menu_num("win_max", 1) != 0;
        char m[200]; snprintf(m, sizeof m, "window (%s): windowed %dx%d (r.setRes %dx%dw), maximized %s, so alt-tab leaves the desktop alone", why, kW[i], kH[i], kW[i], kH[i], mx ? "on" : "off");
        event(m);
        win_max_due_ = now_ms() + 700;   // r.setRes resizes the window on a later frame; maximize after that
    }
    // Maximize (or restore) the game's own UnrealWindow, after r.setRes has resized it.
    void window_maximize_tick(double t) {
        if (win_max_due_ == 0 || t < win_max_due_) return;
        win_max_due_ = 0;
        struct F { DWORD pid; HWND h = nullptr; } f{GetCurrentProcessId()};
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            auto* c = (F*)lp; DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            if (pid != c->pid || !IsWindowVisible(h)) return TRUE;
            wchar_t cls[64] = {}; GetClassNameW(h, cls, 64);
            if (wcscmp(cls, L"UnrealWindow") == 0) { c->h = h; return FALSE; }
            return TRUE;
        }, (LPARAM)&f);
        if (!f.h) { event("window: game window not found, not maximized"); return; }
        const bool mx = menu_num("win_max", 1) != 0;
        if (mx && !IsZoomed(f.h)) { ShowWindow(f.h, SW_MAXIMIZE); event("window: maximized (desktop-sized normal window, not fullscreen)"); }
        else if (!mx && IsZoomed(f.h)) { ShowWindow(f.h, SW_RESTORE); event("window: restored to Window size"); }
    }
    void apply_uevr_keys(const std::string& only) {
        for (auto& r : menu_.rows) {
            if (r.key.rfind("uevr.", 0) != 0 || (!only.empty() && r.key != only)) continue;
            if (!menu_.store.user.count(r.key)) continue;
            const float v = menu_.number(r);
            const std::string val = r.kind == vmenu::Kind::Toggle ? (v != 0 ? "true" : "false") : vmenu::fmt_num(v);
            API::get()->param()->vr->set_mod_value(r.key.substr(5).c_str(), val.c_str());
            event("uevr: " + r.key.substr(5) + " set " + val + " (menu)");
        }
    }
    void apply_marks_keys() {
        fs::path p = dir_ / "scripts" / "votv_marks.txt";
        std::string text = read_file(p);
        if (text.empty()) return;
        bool any = false;
        for (auto& [k, v] : menu_.store.user) {
            if (k.rfind("marks.", 0) != 0) continue;
            const std::string key = k.substr(6);
            auto pos = text.find("\n" + key + "=");
            if (pos == std::string::npos && text.rfind(key + "=", 0) == 0) pos = 0; else if (pos != std::string::npos) ++pos;
            if (pos == std::string::npos) { text += "\n" + key + "=" + v + "\n"; any = true; continue; }
            auto end = text.find('\n', pos);
            text.replace(pos, (end == std::string::npos ? text.size() : end) - pos, key + "=" + v);
            any = true;
        }
        if (any) { write_file(p, text); event("menu: votv_marks.txt updated"); }
    }
    void menu_save_if_due(double t) {
        if (menu_save_due_ <= 0 || t < menu_save_due_) return;
        menu_save_due_ = 0;
        write_file(dir_ / "votv_controls_user.txt", menu_.store.user_text());
        std::error_code ec;
        user_mtime_ = fs::last_write_time(dir_ / "votv_controls_user.txt", ec);
        event("menu: saved votv_controls_user.txt (" + std::to_string(menu_.store.user.size()) + " values)");
    }
    struct V3h { float x, y, z; V3h operator+(const V3h& o) const { return {x + o.x, y + o.y, z + o.z}; } };
    bool head_pose(handmesh::V3& out, float& yaw) {
        V3h h; if (!head_pose(h, yaw)) return false;
        out = {h.x, h.y, h.z}; return true;
    }
    // Shared head pose: UEVR's rendered eye views (head_pose.hpp); falls back to the panel's HMD-driven component or
    // the game camera (menu_panel.hpp) when stereo isn't running.
    bool head_pose(V3h& out, float& yaw) {
        headpose::Pose h;
        if (head_.get(h)) {
            out = {h.x, h.y, h.z}; yaw = h.yaw;
            char b[64]; snprintf(b, sizeof b, "UEVR eye views, eyes %.1f cm apart", h.ipd_cm); yaw_src_ = b;
            return true;
        }
        handmesh::V3 l{};
        if (!panel_.head(l, yaw, yaw_src_)) return false;
        out = {l.x, l.y, l.z};
        return true;
    }
    std::string yaw_src_;
    static std::string stamp() { char b[32]; snprintf(b, sizeof b, "%s %s", __DATE__, __TIME__); return b; }
    static void write_file(const fs::path& p, const std::string& s) {
        fs::path tmp = p; tmp += ".tmp";
        { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f << s; }
        std::error_code ec;
        fs::rename(tmp, p, ec);
        if (ec) { fs::remove(p, ec); fs::rename(tmp, p, ec); }
    }

    // Typing hands (typing.hpp, votv_typing.lua): controllers lying still at a computer -> hands over the in-game
    // keyboard; each real key press dips the matching finger. Lua event "votv_type":
    //   "on <right comp> <left comp> <lcol> <lrow> <rcol> <rrow>"  (PolyOne hand components, index home keys)
    //   "off", "tip <side> x y z" (index fingertip, mesh cm), "key <side> <finger> <dcol> <drow>" (key - finger home)
    void typing_tick(double t, const votv::PadState& p) {
        const auto li = API::VR::get_left_controller_index(), ri = API::VR::get_right_controller_index();
        const bool ok = li != (UEVR_TrackedDeviceIndex)-1 && ri != (UEVR_TrackedDeviceIndex)-1 && API::VR::is_hmd_active();
        typing::P3 l{}, r{};
        if (ok) {
            auto pl = API::VR::get_pose(li), pr = API::VR::get_pose(ri);
            l = {pl.position.x, pl.position.y, pl.position.z};
            r = {pr.position.x, pr.position.y, pr.position.z};
        }
        const bool zero = l.x == 0 && l.y == 0 && l.z == 0;
        const bool input = p.buttons != 0 || p.lt > 0.15f || p.rt > 0.15f || std::fabs(p.lx) > 0.3f || std::fabs(p.ly) > 0.3f
                           || std::fabs(p.rx) > 0.3f || std::fabs(p.ry) > 0.3f || menu_.is_open() || pclaser_.on_screen();
        const int ch = idle_.update(t, l, r, ok && !zero, input, computer_view_);
        if (ch > 0) {
            float c0, r0, c1, r1;
            typing::home(0, 1, c0, r0); typing::home(1, 1, c1, r1);
            const std::string rn = hands_.comp_name(1), ln = hands_.comp_name(0);
            if (rn.empty() || ln.empty()) { idle_.force_off(t, l, r); return; }
            char b[256]; snprintf(b, sizeof b, "on %s %s %.2f %.2f %.2f %.2f", rn.c_str(), ln.c_str(), c0, r0, c1, r1);
            API::get()->dispatch_lua_event("votv_type", b);
            {   // tracking-space poses (m, OpenXR axes: x right, y up, z back) for the view-relative placement
                auto ph = API::VR::get_pose(API::VR::get_hmd_index());
                const auto& q = ph.rotation;
                const float fx = -2 * (q.x * q.z + q.w * q.y), fz = -(1 - 2 * (q.x * q.x + q.y * q.y));
                snprintf(b, sizeof b, "track %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", ph.position.x, ph.position.y,
                         ph.position.z, fx, fz, l.x, l.y, l.z, r.x, r.y, r.z);
                API::get()->dispatch_lua_event("votv_type", b);
            }
            hands_.typing = true;
            lay_l_ = l; lay_r_ = r;
            for (int vk = 0; vk < 256; ++vk) key_down_[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            tip_sent_t_ = 0;
            event(std::string("typing on (controllers still ") + std::to_string(idle_.s.idle_s) + " s at a computer)");
        } else if (ch < 0) {
            hands_.typing = false;
            API::get()->dispatch_lua_event("votv_type", "off");
            char b[200]; snprintf(b, sizeof b, "typing off: %s (moved L %.1f R %.1f cm, poses %d)", idle_.why,
                                  typing::dist(l, lay_l_) * 100, typing::dist(r, lay_r_) * 100, ok && !zero ? 1 : 0);
            event(b);
        }
        if (!idle_.typing) return;
        if (t - tip_sent_t_ > 300) {
            tip_sent_t_ = t;
            for (int side = 0; side < 2; ++side) {
                handmesh::V3 tip;
                if (hands_.pressing(side, t) || !hands_.tip_local(side, tip)) continue;
                char b[96]; snprintf(b, sizeof b, "tip %d %.2f %.2f %.2f", side, tip.x, tip.y, tip.z);
                API::get()->dispatch_lua_event("votv_type", b);
            }
        }
        if (!game_has_focus()) return;
        int n = 0;
        const typing::KeyInfo* keys = typing::key_table(n);
        for (int i = 0; i < n; ++i) {
            const auto& k = keys[i];
            const bool down = (GetAsyncKeyState(k.vk) & 0x8000) != 0;
            if (down == key_down_[k.vk]) continue;
            key_down_[k.vk] = down;
            if (!down) continue;
            // touch typing: the space bar goes to the thumb of the hand that did not type the previous key
            const int side = k.vk == 0x20 ? 1 - last_type_side_ : k.side;
            if (k.vk != 0x20) last_type_side_ = k.side;
            hands_.press(side, k.finger, t);
            float hc, hr; typing::home(side, k.finger, hc, hr);
            char b[96]; snprintf(b, sizeof b, "key %d %d %.2f %.2f", side, k.finger, k.col - hc, k.row - hr);
            API::get()->dispatch_lua_event("votv_type", b);
            if (typing_log_) event(std::string("typing key ") + std::to_string(k.vk) + " " + b);
        }
    }

private:
    typing::Idle idle_;
    typing::P3 lay_l_{}, lay_r_{};   // controller poses when typing started (for the "typing off" log)
    bool key_down_[256]{};
    double tip_sent_t_{0};
    bool typing_log_{false};
    int last_type_side_{0};
    vmenu::Menu menu_;
    vpanel::Panel panel_;
    vflat::Overlay flat_;          // the menu on the flat main-menu screen (flat_menu.hpp)
    bool flat_open_{false}, flat_reflow_{false};
    headpose::HeadPose head_;
    std::string stash_cfg_;   // last logged shoulder backpack settings (logged on change)
    double laser_log_t_{0};
    double menu_save_due_{0};
    bool menu_act_tried_{false};
    double menu_prep_t_{0};
    std::string prep_err_;
    UEVR_ActionHandle act_b_right_{}, act_a_right_{};
    int face_log_{0};
    bool b_was_{false}, b_used_{false}, b_back_{false}, y_was_{false}, menu_logged_{false}, uevr_applied_{false};
    fs::file_time_type user_mtime_{};
    handmesh::HandMeshes hands_;
    grabgame::GrabGlue grab_;
    physmod::Mod phys_;            // control scheme: grip = interact, grip+trigger = physics (physmod.hpp)
    uint16_t phys_interact_{0};    // this tick: grips the game gets (New scheme)
    std::string phys_cfg_;
    std::string catch_cfg_;   // last logged catch settings
    std::string hands_cfg_;   // last logged either-hand / both-hands settings
    doorgame::DoorGlue doors_;
    slidegame::SlideGlue slides_;
    climbgame::Glue climb_;   // climbing with the hands (climb_game.hpp)
    collide::Glue coll_;   // hands/head stop at walls, shove/punch loose objects (collide_game.hpp)
    swgame::Glue switches_;   // switches and buttons pressed by touch (switch_game.hpp)
    notesgame::NoteGlue notes_;
    std::string notes_cfg_;   // last logged notes settings (re-place + redraw only when they change)
    eatgame::EatGlue eat_;
    dronegame::DroneGlue drone_;
    int drone_cfg_ = -1;
    teargame::TearGlue tear_;
    lidgame::LidGlue lid_;
    broomgame::BroomGlue broom_;
    baggame::BagGlue bag_;
    viewov::EyeOverlays eyes_;          // damage red etc. on the eyes (view_overlay_game.hpp)
    std::string vov_cfg_;               // last logged view overlay settings
    worldui::Host world_;               // world screens / 3D HUD (world_ui_game.hpp)
    pclaser::Laser pclaser_;            // laser on the main computer's screen, hands off its keyboard (pc_laser_game.hpp)
    std::string pclaser_cfg_;
    worldui::HudParts hud_parts_;       // flat HUD parts made invisible one by one (world_ui_game.hpp)
    worldui::LookCard look_;            // look-at text on a card at the object (look_card_game.hpp)
    worldui::Watch watch_;              // wrist watch: time, day, food/sleep/health (watch_game.hpp)
    worldui::Compass compass_;          // compass needle over the hand (compass_game.hpp)
    worldui::MiniGames mg_;             // server mini games on a world panel (minigame_game.hpp)
    claudescr::Screen claude_;          // Claude app on an in-game computer screen (claude_screen_game.hpp)
    std::string claude_cfg_;            // last logged Claude screen settings
    worldui::Popups pop_;               // safe / ATM / alarm clock on a world panel at their object (popup_game.hpp)
    worldui::StuckEscape escape_;       // hold B: out of any game screen (escape_game.hpp)
    std::set<std::string> world_keys_;  // key presses kept from the game while a world screen was up
    bool world_trig_ = false;
    bool window_done_ = false;   // window_apply("start") ran
    double win_max_due_ = 0;     // when window_maximize_tick runs (0 = nothing due)
    double start_t_win_ = 0;
    std::string hud3d_cfg_;             // last logged 3D HUD settings
    std::string look_cfg_;              // last logged look-at card settings
    std::string watch_cfg_;             // last logged wrist watch settings
    std::string compass_cfg_;           // last logged compass settings
    bool hide_fps_ = true;              // hud3d_fps: the flat HUD's FPS counter made invisible
    std::string fps_cfg_;               // last logged FPS counter setting
    std::string dbl_cfg_;               // last logged double-click setting
    std::string mg_cfg_;                // last logged mini game settings
    std::string pop_cfg_;               // last logged pop-up settings
    std::string bg_cfg_;                // last logged screen background setting
    std::string esc_cfg_;               // last logged escape setting
    std::string bag_cfg_;   // last logged bag settings
    int broom_hands_ = 0;
    double broom_hands_t_ = -1e9;
    double hand_t_ = 0;
    fs::path dir_;
    std::ofstream trace_;
    std::string held_cfg_;   // last logged per-hand held-object placement
    std::mutex pad_mtx_;
    votv::PadState pad_{};
    double pad_t_{0}, settings_check_t_{0}, uevr_check_t_{0}, cfg_sent_t_{0};
    std::string settings_text_;   // forwarded to the Lua scripts (no file access in UEVR 1.05 Lua)
    bool layer_on_{false}, turning_{false};
    bool pointer_on_{false}, mask_trig_{false}, mask_stick_{false}, mask_btn_{false};
    double turn_t_{0};
    float turn_speed_{120}, turn_deadzone_{0.2f}, yaw_scale_{2.5f};
    int turn_method_{0};
    int rstick_x_state_{0};
    votv::Mapper mapper_;
    UEVR_ActionHandle sys_action_{};
    bool sys_last_{false};
    bool seen_pad_{false}, zero_pad_{true}, snap_turn_{true}, touch_on_{true}, touch_block_use_{true}, touch_block_aim_{true}, lookat_missing_logged_{false};
    API::UClass* lock_cls_{nullptr};
    float touch_block_cm_{30};
    bool flash_lit_{true}, lit_done_{false};
    int lit_tries_{0};
    double lit_t_{0};
    bool flash_holster_{true}, holster_masked_[2]{}, holster_grip_was_[2]{}, holster_holding_[2]{};
    bool flash_busy_{true}, busy_[2]{}, draw_flag_[2]{};
    float draw_ms_{0};
    double draw_pend_[2]{};
    bool tip_near_[2]{}, grip_was_[2]{}, grip_masked_[2]{}, tip_fail_logged_[2]{};
    std::vector<API::UObject*> locks_;
    size_t locks_logged_{(size_t)-1};
    double lock_scan_t_{-1e9};
    int aim_method_{-1};
    int computer_aim_{0};
    bool computer_view_{false}, seated_view_{false}, sleep_view_{false};
    // Terminal controls: the terminal sat at (index into votv::term::kTerminals, -1 none), its widget class, the key
    // tables from the menu, and which table the mapper has (-2 = re-apply).
    int term_idx_{-1}, term_applied_{-2};
    bool term_on_{true};
    std::string term_class_, term_log_;
    std::array<std::map<std::string, std::string>, votv::term::kTerminals.size()> term_tables_;
    void update_term_keys() {
        const int want = (term_on_ && computer_view_ && term_idx_ >= 0) ? term_idx_ : -1;
        if (want == term_applied_) return;
        term_applied_ = want;
        if (want < 0) { if (!mapper_.term_keys.empty()) { mapper_.term_keys.clear(); event("terminal controls: normal buttons (left the terminal or turned off)"); } return; }
        mapper_.term_keys = term_tables_[want];
        event(std::string("terminal controls: ") + votv::term::kTerminals[want].name + ": " + votv::term::describe(mapper_.term_keys));
    }
    bool cursor_screen_{false};   // votv_pointer active on UEVR's UI layer (pause menu, inventory) in stereo
    bool mm_screen_{false};       // UEVR 2D screen (main menu) on: main-menu screen placement applied
    std::map<std::string, std::string> mm_saved_;   // UEVR UI_* values (HUD placement) saved while the main-menu placement is on
    bool ui_still_{true};         // ctl_ui_still: game aim (0) while a cursor screen is open, so its UEVR screen stays put
    double computer_check_t_{0};
    std::string blocked_{"start"};
    fs::file_time_type settings_mtime_{};
    float mouse_acc_x_{0}, mouse_acc_y_{0};

    // Test driver: keyframes (ms from start -> full pad state), replacing the real controllers.
    struct Frame { double ms; votv::PadState p; };
    std::vector<Frame> drv_;
    double drv_start_{0};
    std::string drv_id_;

    // ---- performance log (2026-11-30, perf thread). Wall time between engine ticks = the game thread's frame
    // time (the headset may still reproject). Every perf_window_s: frames, mean, p99, max, stutters over
    // perf_hitch_ms, and this plugin's own tick cost; each stutter gets its own line (first 10 per window) so it
    // can be lined up with marks and other log lines. perf_log=0 turns all of it off.
    bool perf_log_{true};
    float perf_hitch_ms_{30};
    double perf_last_t_{0}, perf_win_t_{0}, perf_mod_sum_{0}, perf_mod_max_{0}, perf_last_mod_{0};
    std::vector<float> perf_dt_;
    int perf_hitches_{0}, perf_hitch_lines_{0};
    void perf_mod_ms(double ms) {
        perf_last_mod_ = ms; perf_mod_sum_ += ms; if (ms > perf_mod_max_) perf_mod_max_ = ms;
    }
    void perf_frame(double t) {
        const double dt = perf_last_t_ > 0 ? t - perf_last_t_ : 0;
        perf_last_t_ = t;
        if (!perf_log_ || dt <= 0 || dt > 10000) { perf_win_t_ = t; perf_dt_.clear(); perf_mod_sum_ = perf_mod_max_ = 0; perf_hitches_ = perf_hitch_lines_ = 0; return; }
        perf_dt_.push_back((float)dt);
        if (dt > perf_hitch_ms_) {
            ++perf_hitches_;
            if (++perf_hitch_lines_ <= 10)
                log("perf: stutter, frame took %.0f ms (threshold %.0f; previous frame's mod tick %.2f ms)", dt, perf_hitch_ms_, perf_last_mod_);
        }
        if (t - perf_win_t_ < 30000.0) return;
        std::vector<float> v = perf_dt_;
        std::sort(v.begin(), v.end());
        double sum = 0; for (float x : v) sum += x;
        const size_t n = v.size();
        log("perf: last %.0f s, %zu frames, mean %.1f ms (%.0f fps), p50 %.1f, p99 %.1f, max %.0f ms, %d stutter(s) over %.0f ms; mod tick mean %.2f ms, max %.1f ms",
            (t - perf_win_t_) / 1000.0, n, sum / n, 1000.0 * n / sum, v[n / 2], v[std::min(n - 1, n * 99 / 100)], v[n - 1],
            perf_hitches_, perf_hitch_ms_, perf_mod_sum_ / n, perf_mod_max_);
        perf_win_t_ = t; perf_dt_.clear(); perf_mod_sum_ = perf_mod_max_ = 0; perf_hitches_ = perf_hitch_lines_ = 0;
    }

    template <typename... A> void log(const char* fmt, A... a) {
        std::string f = std::string("[votv-ctl] ") + fmt;
        API::get()->log_info(f.c_str(), a...);
    }
    // Cheat buttons: the game's own cheat menu (ui_cheatMenu) sets gamemode.mainPlayer.save_food / save_sleep = 100
    // (both bars 0..100, 100 = full: drain lowers them, addFood clamps save_sleep to 0..100). While riding the ATV the
    // possessed pawn is the ATV, so fall back to the live mainPlayer_C instance.
    void cheat_fill(const wchar_t* prop, const char* what) {
        API::UObject* pl = API::get()->get_local_pawn(0);
        if (pl == nullptr || pl->get_property_data<float>(prop) == nullptr) {
            static API::UClass* cls = nullptr;
            if (cls == nullptr) cls = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/main/mainPlayer.mainPlayer_C");
            pl = cls ? cls->get_first_object_matching(false) : nullptr;
        }
        float* f = pl ? pl->get_property_data<float>(prop) : nullptr;
        if (f == nullptr) { event(std::string("cheat: max ") + what + " not done: no player found (not in a game?)"); return; }
        char b[128]; snprintf(b, sizeof(b), "cheat: max %s, bar %.1f -> 100", what, *f);
        *f = 100.0f;
        event(b);
    }
    // Flashlight battery: the charge lives in the flashlight item's saved data in the player's inventory ("battery",
    // 0..100, flashlight default 100, shown as %). The game's own setter is ticker_playerFlashlight_C.setFlashlightValue
    // (finds prop_equipment_flashlight_C in inventoryComponent_player, writes battery; out success = no flashlight).
    // The ticker is mainPlayer.ticker_flashlightController; fall back to the live ticker instance.
    void cheat_flash_battery() {
        API::UObject* tk = nullptr;
        if (auto* pl = API::get()->get_local_pawn(0)) if (auto** p = pl->get_property_data<API::UObject*>(L"ticker_flashlightController")) tk = *p;
        if (tk == nullptr) {
            static API::UClass* cls = nullptr;
            if (cls == nullptr) cls = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/tickers/ticker_playerFlashlight.ticker_playerFlashlight_C");
            tk = cls ? cls->get_first_object_matching(false) : nullptr;
        }
        grabgame::Call c(tk, L"setFlashlightValue");
        if (!c.ok()) { event("cheat: recharge flashlight not done: no flashlight ticker (not in a game?)"); return; }
        c.set(L"battery", 100.0f);
        c.run();
        bool ok = false; c.get(L"success", ok);
        event(ok ? "cheat: recharge flashlight, battery -> 100" : "cheat: recharge flashlight not done: no flashlight in the inventory");
    }
    void event(const std::string& what) {
        char buf[64]; snprintf(buf, sizeof(buf), "%.0f ", now_ms());
        if (trace_) trace_ << buf << what << "\n";   // flushed once a second in on_pre_engine_tick (was every event)
        log("%s", what.c_str());
        API::get()->dispatch_lua_event("votv_ctl", what.c_str());
    }

    bool game_has_focus() {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
        return fg != nullptr && pid == GetCurrentProcessId();
    }

    void load_bindings() {
        char* la = nullptr; size_t n = 0;
        _dupenv_s(&la, &n, "LOCALAPPDATA");
        fs::path ini = fs::path(la ? la : "") / "VotV" / "Saved" / "Config" / "WindowsNoEditor" / "Input.ini";
        free(la);
        auto b = votv::parse_input_ini(read_file(ini));
        // Only actions the layout uses; anything missing keeps the game's default key.
        int from_ini = 0;
        for (auto& [action, key] : mapper_.bindings) {
            auto it = b.find(action);
            if (it != b.end()) { key = it->second; ++from_ini; }
        }
        std::string list;
        for (auto& [a, k] : mapper_.bindings) list += a + "=" + k + " ";
        log("bindings: %d of %d from %s; %s", from_ini, (int)mapper_.bindings.size(), ini.string().c_str(), list.c_str());
    }

    // Shipped scripts\votv_controls.txt + the menu's votv_controls_user.txt (user values win), re-read when either
    // file changes (not while menu edits wait to be saved).
    void load_settings(bool first) {
        fs::path p = dir_ / "scripts" / "votv_controls.txt", pu = dir_ / "votv_controls_user.txt";
        std::error_code ec, ecu;
        auto mt = fs::last_write_time(p, ec);
        auto mu = fs::last_write_time(pu, ecu);
        if (ecu) mu = {};
        if (!first && (ec || (mt == settings_mtime_ && mu == user_mtime_) || menu_save_due_ > 0)) return;
        settings_mtime_ = mt; user_mtime_ = mu;
        menu_.store.load(read_file(p), read_file(pu));
        if (migrate_held_placement()) {   // write the moved values now, so the menu rows show them
            write_file(pu, menu_.store.user_text());
            user_mtime_ = fs::last_write_time(pu, ecu);
        }
        parse_settings(first);
        apply_marks_keys();
        if (!first) uevr_applied_ = false;
    }
    // 2026-12-02: the one global held-object placement (grab_ctl_x..roll) became one set per hand. Old menu values go
    // to the left hand as they were (the user: "alright in the left hand") and to the right hand mirrored (sideways,
    // rotation and spin negated), once, only when the user file has no per-hand value yet.
    bool migrate_held_placement() {
        auto& u = menu_.store.user;
        const char* ax[6] = {"x", "y", "z", "pitch", "yaw", "roll"};
        bool old = false;
        for (const char* a : ax) {
            if (u.count(std::string("grab_ctl_l_") + a) || u.count(std::string("grab_ctl_r_") + a)) return false;
            if (u.count(std::string("grab_ctl_") + a)) old = true;
        }
        if (!old) return false;
        for (int i = 0; i < 6; ++i) {
            const std::string k = std::string("grab_ctl_") + ax[i];
            auto it = u.find(k);
            const float f = it == u.end() ? 0.f : (float)atof(it->second.c_str());
            u[std::string("grab_ctl_l_") + ax[i]] = vmenu::fmt_num(f);
            u[std::string("grab_ctl_r_") + ax[i]] = vmenu::fmt_num((i == 1 || i == 4 || i == 5) ? -f : f);
            if (it != u.end()) u.erase(it);
        }
        event("menu: held object placement moved to per-hand values (left as before, right mirrored)");
        return true;
    }
    void parse_settings(bool first) {
        std::string text = menu_.store.merged();
        settings_text_ = text;
        cfg_sent_t_ = 0;
        auto num = [&](const char* key, float def) {
            auto pos = text.find(std::string(key) + "=");
            return pos == std::string::npos ? def : (float)atof(text.c_str() + pos + strlen(key) + 1);
        };
        auto& s = mapper_.s;
        bool was_enabled = s.enabled;
        s.enabled = num("ctl_enabled", 1) != 0;
        s.left_handed = num("ctl_left_handed", 0) != 0;
        s.y_inventory = num("ctl_y_inventory", 1) != 0;
        s.trigger_press = num("ctl_trigger_press", s.trigger_press);
        s.trigger_release = num("ctl_trigger_release", s.trigger_release);
        s.move_threshold = num("ctl_move_threshold", s.move_threshold);
        s.stick_centre = num("ctl_stick_centre", s.stick_centre);
        s.wheel_threshold = num("ctl_wheel_threshold", s.wheel_threshold);
        s.wheel_repeat_ms = num("ctl_wheel_repeat_ms", s.wheel_repeat_ms);
        s.rotate_threshold = num("ctl_rotate_threshold", s.rotate_threshold);
        s.rotate_speed = num("ctl_rotate_speed", s.rotate_speed);
        s.menu_hold_ms = num("ctl_menu_hold_ms", s.menu_hold_ms);
        s.run_latch = num("ctl_run_latch", 1) != 0;
        {   // control scheme (physmod.hpp; user 2026-12-03: grip = interact, grip+trigger = physics)
            phys_.s.on = num("ctl_scheme", 1) != 0;
            phys_.s.window_ms = std::clamp(num("ctl_phys_window_ms", 150), 0.f, 500.f);
            phys_.s.press = s.trigger_press; phys_.s.release = s.trigger_release;
            char b[200]; snprintf(b, sizeof b, "control scheme (effective): %s, trigger window %.0f ms", phys_.s.on ? "New (grip = interact, grip+trigger = physics)" : "Old (grip does both)", phys_.s.window_ms);
            if (phys_cfg_ != b) { phys_cfg_ = b; event(b); if (!phys_.s.on) phys_.reset(); }
        }
        {   // terminal controls (terminals.hpp): one key table per terminal, from the menu choices
            term_on_ = num("term_on", 1) != 0;
            pclaser_.s.on = num("pc_laser", 1) != 0;
            pclaser_.s.reach = std::clamp(num("pc_laser_reach", 200), 50.f, 400.f);
            {
                char b[160]; snprintf(b, sizeof b, "main computer laser (effective): %s, reach %.0f cm", pclaser_.s.on ? "on" : "off", pclaser_.s.reach);
                if (pclaser_cfg_ != b) { pclaser_cfg_ = b; event(b); }
            }
            std::string line = term_on_ ? "on" : "off";
            for (int i = 0; i < (int)votv::term::kTerminals.size(); ++i) {
                term_tables_[i] = votv::term::keys_for(i, [&](const std::string& k, int d) { return (int)num(k.c_str(), (float)d); });
                line += std::string(" | ") + votv::term::kTerminals[i].id + ": " + votv::term::describe(term_tables_[i]);
            }
            if (line != term_log_) { term_log_ = line; event("terminal controls " + line); }
            term_applied_ = -2;   // re-apply on the next tick
        }
        {   // inventory bag on the body (bag.hpp / bag_game.hpp, votv_bag.lua)
            auto& b = bag_.m.s;
            b.on = num("bag_on", 1) != 0;
            const char* sk[4] = {"bslot_lsh", "bslot_rsh", "bslot_lhip", "bslot_rhip"};
            const float sd[4] = {1, 0, 0, 0};
            for (int i = 0; i < 4; ++i) b.item[i] = std::clamp((int)std::lround(num(sk[i], sd[i])), 0, 1);
            b.sh_x = std::clamp(num("stash_x", -10), -40.f, 40.f);
            b.sh_y = std::clamp(num("stash_y", 18), 0.f, 50.f);
            b.sh_z = std::clamp(num("stash_z", -15), -60.f, 20.f);
            b.sh_r = std::clamp(num("stash_r_cm", 18), 5.f, 40.f);
            b.hip_x = std::clamp(num("bslot_hip_x", 5), -40.f, 40.f);
            b.hip_y = std::clamp(num("bslot_hip_y", 22), 0.f, 50.f);
            b.hip_z = std::clamp(num("bslot_hip_z", -65), -100.f, 0.f);
            b.hip_r = std::clamp(num("bslot_hip_r", 15), 5.f, 40.f);
            auto& sc = bag_.ss;
            sc.open = num("bag_open_inv", 1) != 0;
            sc.place = num("bag_screen_on", 1) != 0;
            sc.follow = num("bag_screen_follow", 1) != 0;
            sc.up = std::clamp(num("bag_screen_up", 20), -60.f, 100.f);
            sc.right = std::clamp(num("bag_screen_right", 0), -100.f, 100.f);
            sc.away = std::clamp(num("bag_screen_away", 0), -50.f, 100.f);
            sc.size = std::clamp(num("bag_screen_size", 0.6f), 0.2f, 4.f);
            sc.smooth = std::clamp(num("bag_screen_smooth", 0.1f), 0.f, 1.f);
            sc.tilt = num("bag_screen_tilt", 1) != 0;
            sc.y_world = num("hud3d_inv_y", 1) != 0;
            sc.y_cm = std::clamp(num("hud3d_inv_y_cm", 60), 25.f, 200.f);
            sc.y_down = std::clamp(num("hud3d_inv_y_down", 15), -40.f, 80.f);
            sc.grip_fwd = std::clamp(num("bag_x", -5), -40.f, 40.f);
            sc.grip_right = std::clamp(num("bag_y", 0), -40.f, 40.f);
            sc.grip_up = std::clamp(num("bag_z", 0), -40.f, 40.f);
            bag_.haptic = num("grab_haptic", 1) != 0;
            bag_.haptic_amp = std::clamp(num("grab_haptic_amp", 0.35f), 0.f, 1.f);
            bag_.settings_changed();
            const char* it[2] = {"nothing", "bag"};
            char bb[420];
            snprintf(bb, sizeof bb, "bag (effective): on=%d, left shoulder %s, right shoulder %s, left hip %s, right hip %s; shoulder spot %.0f/%.0f/%.0f cm r %.0f, hip spot %.0f/%.0f/%.0f cm r %.0f; "
                     "open inventory %d, screen over bag %d, follow %d, screen up %.0f right %.0f away %.0f cm, size %.2f m, smoothing %.2f s, grip point %.1f/%.1f/%.1f cm",
                     b.on, it[b.item[0]], it[b.item[1]], it[b.item[2]], it[b.item[3]], b.sh_x, b.sh_y, b.sh_z, b.sh_r, b.hip_x, b.hip_y, b.hip_z, b.hip_r,
                     sc.open, sc.place, sc.follow, sc.up, sc.right, sc.away, sc.size, sc.smooth, sc.grip_fwd, sc.grip_right, sc.grip_up);
            if (bag_cfg_ != bb) { bag_cfg_ = bb; event(bb); }
        }
        {   // world screens / 3D HUD (world_ui.hpp, world_ui_game.hpp)
            auto& w = world_.s;
            w.on = num("hud3d_on", 1) != 0;
            w.px_w = (int)std::clamp(num("hud3d_px_w", 1920), 640.f, 3840.f);
            w.px_h = (int)std::clamp(num("hud3d_px_h", 1080), 360.f, 2160.f);
            w.blend = (int)std::clamp(num("hud3d_blend", 2), 0.f, 2.f);
            w.beam = num("hud3d_beam", 1) != 0;
            w.reach_cm = std::clamp(num("hud3d_reach", 300), 50.f, 500.f);
            w.click.wheel_threshold = std::clamp(num("hud3d_wheel_push", 0.6f), 0.2f, 1.f);
            w.click.wheel_repeat_ms = std::clamp(num("hud3d_wheel_ms", 200), 80.f, 600.f);
            w.click.dbl_ms = std::clamp(num("hud3d_dbl_ms", 400), 0.f, 500.f);
            w.strip_bg = num("hud3d_bg", 1) != 0;
            {
                const std::string bl = std::string("3D HUD screen background (effective): ") + (w.strip_bg ? "full-screen background images hidden while a screen is in the world" : "kept");
                if (bg_cfg_ != bl) { bg_cfg_ = bl; event(bl); }
            }
            {
                escape_.s.on = num("hud3d_escape", 1) != 0;
                escape_.s.hold_ms = std::clamp(num("hud3d_escape_ms", 1500), 500.f, 5000.f);
                char eb[160];
                snprintf(eb, sizeof eb, "escape (effective): on=%d, hold B %.0f ms closes the open game screen and unpauses", escape_.s.on, escape_.s.hold_ms);
                if (esc_cfg_ != eb) { esc_cfg_ = eb; event(eb); }
            }
            {
                char db[120];
                snprintf(db, sizeof db, "3D HUD double-click (effective): second trigger press within %.0f ms (0 = off; the game's window is 500 ms)", w.click.dbl_ms);
                if (dbl_cfg_ != db) { dbl_cfg_ = db; event(db); }
            }
            {
                auto& m = mg_.s;
                m.on = w.on && num("hud3d_mg", 1) != 0;
                m.mouse = num("hud3d_mg_mouse", 1) != 0;
                m.width_cm = std::clamp(num("hud3d_mg_size", 80), 30.f, 200.f);
                m.dist_cm = std::clamp(num("hud3d_mg_dist", 70), 30.f, 200.f);
                m.down_cm = std::clamp(num("hud3d_mg_down", 15), -50.f, 80.f);
                char mb[200];
                snprintf(mb, sizeof mb, "3D HUD mini games (effective): on=%d, mouse follows laser %d, %.0f cm wide, %.0f cm away, %.0f cm below the eyes",
                         m.on, m.mouse, m.width_cm, m.dist_cm, m.down_cm);
                if (mg_cfg_ != mb) { mg_cfg_ = mb; event(mb); }
            }
            {
                auto& q = pop_.s;
                q.on = w.on && num("hud3d_pop", 1) != 0;
                q.width_cm = std::clamp(num("hud3d_pop_size", 50), 20.f, 150.f);
                q.toward_cm = std::clamp(num("hud3d_pop_toward", 35), 0.f, 150.f);
                q.any = num("hud3d_pop_any", 1) != 0;
                char pb[200];
                snprintf(pb, sizeof pb, "3D HUD pop-ups at objects (effective): on=%d, %.0f cm wide, %.0f cm from the object towards the eyes (safe, ATM, alarm clock), every other game screen too: %d",
                         q.on, q.width_cm, q.toward_cm, q.any);
                if (pop_cfg_ != pb) { pop_cfg_ = pb; event(pb); }
            }
            auto& lk = look_.s;
            lk.on = w.on && num("hud3d_look", 1) != 0;
            lk.hide_box = num("hud3d_look_box", 1) != 0;
            lk.size = std::clamp(num("hud3d_look_size", 0.2f), 0.05f, 0.6f);
            lk.up_cm = std::clamp(num("hud3d_look_up", 10), -30.f, 60.f);
            lk.toward_cm = std::clamp(num("hud3d_look_toward", 10), 0.f, 100.f);
            lk.clock = num("hud3d_look_clock", 1) != 0;
            lk.mode = std::clamp((int)num("hud3d_look_mode", 0), 0, 2);
            lk.sq_pad = std::clamp(num("hud3d_look_sq_pad", 1), 0.f, 20.f);
            lk.sq_min = std::clamp(num("hud3d_look_sq_min", 4), 0.5f, 50.f);
            lk.sq_thick = std::clamp(num("hud3d_look_sq_thick", 0.004f), 0.0005f, 0.03f);
            {
                char lb[320];
                snprintf(lb, sizeof lb, "3D HUD look-at card (effective): on=%d, hide square %d, size %.2f cm per cm, %.0f cm up, %.0f cm towards you, wall clock day %d; highlight %s (square pad %.1f cm, min %.1f cm, bars %.4f per cm)",
                         lk.on, lk.hide_box, lk.size, lk.up_cm, lk.toward_cm, lk.clock, lk.mode == 0 ? "glow" : lk.mode == 1 ? "vanilla squares (glow off)" : "glow + vanilla squares", lk.sq_pad, lk.sq_min, lk.sq_thick);
                if (look_cfg_ != lb) { look_cfg_ = lb; event(lb); }
            }
            auto& wt = watch_.s;
            wt.mode = w.on ? (int)std::clamp(num("hud3d_watch", 1), 0.f, 2.f) : 0;
            wt.stats = num("hud3d_watch_stats", 1) != 0;
            wt.hand = num("hud3d_watch_hand", 0) != 0 ? 1 : 0;
            wt.size = std::clamp(num("hud3d_watch_size", 7), 3.f, 20.f);
            wt.back_cm = std::clamp(num("hud3d_watch_back", 4), -5.f, 20.f);
            wt.lift_cm = std::clamp(num("hud3d_watch_lift", 2.5f), 0.f, 10.f);
            wt.turn_deg = std::clamp(num("hud3d_watch_turn", 0), -180.f, 180.f);
            {
                char wb[240];
                snprintf(wb, sizeof wb, "3D HUD wrist watch (effective): mode %d (0 off, 1 time with the game's watch, 2 time always), food/sleep/health %d, %s wrist, %.1f cm wide, %.1f cm towards the elbow, %.1f cm up, turned %.0f deg",
                         wt.mode, wt.stats, wt.hand ? "right" : "left", wt.size, wt.back_cm, wt.lift_cm, wt.turn_deg);
                if (watch_cfg_ != wb) { watch_cfg_ = wb; event(wb); }
            }
            auto& cp = compass_.s;
            cp.mode = w.on ? (int)std::clamp(num("hud3d_compass", 1), 0.f, 2.f) : 0;
            cp.hand = wt.hand;
            cp.size = std::clamp(num("hud3d_compass_size", 5), 2.f, 15.f);
            cp.fwd_cm = std::clamp(num("hud3d_compass_fwd", 3), -15.f, 15.f);
            cp.lift_cm = std::clamp(num("hud3d_compass_lift", 4), 0.f, 15.f);
            {
                char cb[200];
                snprintf(cb, sizeof cb, "3D HUD compass (effective): mode %d (0 off, 1 with the game's compass, 2 always), %s hand, %.1f cm wide, %.1f cm towards the fingers, %.1f cm up",
                         cp.mode, cp.hand ? "right" : "left", cp.size, cp.fwd_cm, cp.lift_cm);
                if (compass_cfg_ != cb) { compass_cfg_ = cb; event(cb); }
            }
            {
                hide_fps_ = num("hud3d_fps", 1) != 0;
                const std::string fl = std::string("3D HUD FPS counter (effective): ") + (hide_fps_ ? "hidden" : "shown as the game sets it");
                if (fps_cfg_ != fl) { fps_cfg_ = fl; event(fl); }
            }
            char hb[420];
            snprintf(hb, sizeof hb, "3D HUD (effective): on=%d, layout %dx%d, look %s, laser beam %d, reach %.0f cm, wheel at stick %.2f every %.0f ms; "
                     "inventory over bag %d, tilt %d, width %.2f m, up %.0f cm; Y inventory in the world %d (%.0f cm ahead, %.0f cm down)",
                     w.on, w.px_w, w.px_h, w.blend == 0 ? "solid" : w.blend == 1 ? "cut-out" : "see-through", w.beam, w.reach_cm,
                     w.click.wheel_threshold, w.click.wheel_repeat_ms, bag_.ss.place, bag_.ss.tilt, bag_.ss.size, bag_.ss.up, bag_.ss.y_world, bag_.ss.y_cm, bag_.ss.y_down);
            if (hud3d_cfg_ != hb) { hud3d_cfg_ = hb; event(hb); }
        }
        {   // Claude on a computer screen (claude_screen_game.hpp, docs/CLAUDE-SCREEN.md)
            auto& c = claude_.s;
            c.on = num("claude_on", 1) != 0;
            c.px = (int)std::clamp(num("claude_px", 1280), 640.f, 2560.f);
            c.fps = (int)std::clamp(num("claude_fps", 15), 5.f, 30.f);
            c.reach = std::clamp(num("claude_reach", 300), 50.f, 1000.f);
            c.beam = num("claude_beam", 1) != 0;
            c.scroll = std::clamp(num("claude_scroll", 10), 1.f, 40.f);
            c.close_dist = std::clamp(num("claude_close_cm", 300), 100.f, 2000.f);
            c.any_surface = num("claude_any", 0) != 0;
            c.adj.fwd = num("claude_fwd", 0.4f); c.adj.right = num("claude_right", 0); c.adj.up = num("claude_up", 0);
            c.adj.tilt = num("claude_tilt", 0); c.adj.rot = num("claude_rot", 0); c.adj.spin = num("claude_spin", 0);
            c.adj.sw = std::clamp(num("claude_w", 1), 0.2f, 2.f); c.adj.sh = std::clamp(num("claude_h", 1), 0.2f, 2.f);
            char cb[400];
            snprintf(cb, sizeof cb, "Claude screen (effective): on=%d, %d px wide at %d pictures/s, laser reach %.0f cm, beam %d, scroll %.0f notches/s, "
                     "closes at %.0f cm, any surface %d; picture forward %.1f right %.1f up %.1f cm, tilt %.0f rotation %.0f spin %.0f deg, width %.0f %% height %.0f %%",
                     c.on, c.px, c.fps, c.reach, c.beam, c.scroll, c.close_dist, c.any_surface, c.adj.fwd, c.adj.right, c.adj.up, c.adj.tilt, c.adj.rot, c.adj.spin, c.adj.sw * 100, c.adj.sh * 100);
            if (claude_cfg_ != cb) { if (!claude_cfg_.empty()) claude_.settings_changed(); claude_cfg_ = cb; event(cb); }
        }
        {   // view overlays on the eyes (view_overlay.hpp, view_overlay_game.hpp, docs/VIEW-OVERLAYS.md)
            auto& v = eyes_.ds;
            v.on = num("vov_on", 1) != 0;
            v.hit = num("vov_dmg", 1) != 0;       v.hit_k = std::clamp(num("vov_dmg_k", 1), 0.f, 1.f);
            v.tunnel = num("vov_tunnel", 1) != 0; v.tunnel_k = std::clamp(num("vov_tunnel_k", 1), 0.f, 1.f);
            v.heal = num("vov_heal", 1) != 0;     v.heal_k = std::clamp(num("vov_heal_k", 1), 0.f, 1.f);
            eyes_.dist_cm = std::clamp(num("vov_dist", 20), 8.f, 100.f);
            eyes_.fov_w = std::clamp(num("vov_fov_w", 100), 40.f, 160.f);
            eyes_.fov_h = std::clamp(num("vov_fov_h", 90), 40.f, 160.f);
            char vb[300];
            snprintf(vb, sizeof vb, "view overlays (effective): on=%d; hit flash %d at %.0f%%, low-health edges %d at %.0f%%, heal flash %d at %.0f%%; quad at %.0f cm filling %.0f x %.0f degrees",
                     v.on, v.hit, v.hit_k * 100, v.tunnel, v.tunnel_k * 100, v.heal, v.heal_k * 100, eyes_.dist_cm, eyes_.fov_w, eyes_.fov_h);
            if (vov_cfg_ != vb) { vov_cfg_ = vb; event(vb); }
        }
        zero_pad_ = num("ctl_zero_pad", 1) != 0;
        flash_holster_ = num("flash_holster", 1) != 0 && num("flash_on", 1) != 0;
        flash_lit_ = num("flash_lit", 1) != 0 && num("flash_on", 1) != 0;
        flash_busy_ = num("flash_busy", 1) != 0;
        draw_ms_ = num("flash_draw_ms", 0);
        event("flashlight settings: busy hand " + std::string(flash_busy_ ? "on" : "off") + ", draw hold " + std::to_string((int)draw_ms_) + " ms");
        s.stick_flashlight = num("ctl_stick_flashlight", flash_holster_ ? 0.f : 1.f) != 0;
        s.flash_mode_ms = std::max(0.f, num("ctl_flash_mode_ms", 400));
        event("flashlight settings: beam mode hold " + std::to_string((int)s.flash_mode_ms) + (s.flash_mode_ms > 0 ? " ms (light on: tap = off, hold = next mode)" : " ms = off (F follows the button, game's own hold)"));
        auto& hs = hands_.s;
        hs.on = num("handsp_on", 1) != 0;
        hs.relax = num("handsp_relax", hs.relax);
        hs.trig_max = num("handsp_trigger", hs.trig_max);
        hs.grip_max = num("handsp_grip", hs.grip_max);
        hs.thumb_press = num("handsp_thumb_press", hs.thumb_press);
        hs.thumb_grip = num("handsp_thumb_grip", hs.thumb_grip);
        hs.speed = num("handsp_speed", hs.speed);
        auto nums = [&](const char* key, float* out, int n) {  // "key=a,b,c"
            auto pos = text.find(std::string(key) + "=");
            if (pos == std::string::npos) return;
            const char* c = text.c_str() + pos + strlen(key) + 1;
            for (int i = 0; i < n; ++i) {
                char* end = nullptr; float v = strtof(c, &end);
                if (end == c) return;
                out[i] = v; c = end;
                if (*c != ',') return;
                ++c;
            }
        };
        static const char* fingers[5] = {"thumb", "index", "middle", "ring", "pinky"};
        for (int f = 0; f < 5; ++f) nums(("handsp_hold_" + std::string(fingers[f])).c_str(), hs.hold_deg[f], 3);
        nums("handsp_hold_thumb_swing", hs.hold_thumb_swing, 2);
        hs.thumb_src = (int)num("handsp_thumb_src", (float)hs.thumb_src);
        hs.winding = (int)num("handsp_winding", (float)hs.winding);
        hs.skin = (int)num("handsp_skin", (float)hs.skin);
        hs.skin_seg = (int)num("handsp_skin_seg", (float)hs.skin_seg);
        nums("handsp_uv_glove", hs.uv_glove, 2);
        nums("handsp_uv_skin", hs.uv_skin, 2);
        hs.thumb_bits_r = (uint16_t)num("handsp_thumb_bits_r", (float)hs.thumb_bits_r);
        hs.thumb_bits_l = (uint16_t)num("handsp_thumb_bits_l", (float)hs.thumb_bits_l);
        hs.point = num("touch_point", 1) != 0;
        hs.point_trig = num("touch_point_trig", hs.point_trig);
        hs.point_curl = num("touch_point_curl", hs.point_curl);
        hs.point_thumb = num("touch_point_thumb", hs.point_thumb);
        idle_.s.on = num("typing_on", 1) != 0 && hs.on;
        idle_.s.need_computer = num("typing_need_computer", 1) != 0;
        idle_.s.hold = num("typing_hold", 0) != 0;
        idle_.s.idle_s = std::max(0.2f, num("typing_idle_s", idle_.s.idle_s));
        idle_.s.still_cm = std::max(0.2f, num("typing_still_cm", idle_.s.still_cm));
        idle_.s.wake_move = num("typing_wake_move", idle_.s.wake_move ? 1.f : 0.f) != 0;
        idle_.s.wake_cm = std::max(idle_.s.still_cm, num("typing_wake_cm", idle_.s.wake_cm));
        nums("typing_curl", hs.type_curl, 5);
        hs.type_press = num("typing_press", hs.type_press);
        hs.type_press_ms = num("typing_press_ms", hs.type_press_ms);
        hs.type_speed = num("typing_speed", hs.type_speed);
        typing_log_ = num("typing_log", 0) != 0;
        {   // hand pickup + pull (grab.hpp Settings)
            auto& g = grab_.m.s;
            g.on = num("grab_on", 1) != 0;
            g.reach_cm = std::clamp(num("grab_reach_cm", g.reach_cm), 1.f, 60.f);
            g.hold_cm = num("grab_hold_cm", g.hold_cm);
            g.size_k = num("grab_size_k", g.size_k);
            g.tap_ms = std::clamp(num("grab_tap_ms", g.tap_ms), 20.f, 500.f);
            g.aim_after_ms = std::clamp(num("grab_aim_ms", g.aim_after_ms), 0.f, 1000.f);
            g.wait_ms = std::clamp(num("grab_wait_ms", g.wait_ms), 50.f, 3000.f);
            g.curl_small = num("grab_curl_small", g.curl_small);
            g.curl_large = num("grab_curl_large", g.curl_large);
            g.size_small = num("grab_size_small", g.size_small);
            g.size_large = num("grab_size_large", g.size_large);
            g.far_carry = num("grab_far_carry", 0) != 0;
            g.haptic = num("grab_haptic", 1) != 0;
            g.haptic_amp = num("grab_haptic_amp", g.haptic_amp);
            g.pull = num("pull_on", 1) != 0;
            g.flick_dps = num("pull_flick_dps", g.flick_dps);
            g.flick_cms = num("pull_flick_cms", g.flick_cms);
            g.arm_ms = num("pull_arm_ms", g.arm_ms);
            g.pull_s = std::clamp(num("pull_time_s", g.pull_s), 0.05f, 3.f);
            g.pull_palm = num("pull_palm", 1) != 0;
            g.pull_cone_deg = std::clamp(num("pull_cone_deg", g.pull_cone_deg), 1.f, 45.f);
            g.pull_range_cm = std::clamp(num("pull_range_cm", g.pull_range_cm), 20.f, 1000.f);
            g.pull_hl = num("pull_highlight", 1) != 0 && (int)num("hud3d_look_mode", 0) != 1;   // Highlight: Vanilla squares = no glow
            g.hl_scale = std::clamp(num("pull_highlight_size", g.hl_scale), 0.1f, 5.f);
            g.adopt_cm = std::clamp(num("grab_adopt_cm", g.adopt_cm), 1.f, 100.f);
            g.catch_ms = std::clamp(num("pull_catch_ms", g.catch_ms), 0.f, 3000.f);
            g.pull_face_deg = std::clamp(num("pull_face_deg", g.pull_face_deg), 10.f, 90.f);
            g.far_use = num("grab_far_use", 0) != 0;
            g.note_pickup = num("notes_pickup", 1) != 0;
            g.use_reach_cm = std::clamp(num("grab_use_reach_cm", g.use_reach_cm), 5.f, 200.f);
            g.either_hand = num("grab_either_hand", 1) != 0;
            g.two_hand = num("grab_two_hand", 1) != 0;
            g.two_reach_cm = std::clamp(num("grab_two_reach_cm", g.two_reach_cm), 2.f, 40.f);
            g.catch_on = num("grab_catch", 1) != 0;   // catch flying objects (grab::St::Seek)
            g.catch_seek_ms = std::clamp(num("grab_catch_ms", g.catch_seek_ms), 50.f, 2000.f);
            g.catch_look_cm = std::clamp(num("grab_catch_look_cm", g.catch_look_cm), 20.f, 300.f);
            g.catch_speed_cms = std::clamp(num("grab_catch_speed", g.catch_speed_cms), 10.f, 1000.f);
            g.catch_ahead_ms = std::clamp(num("grab_catch_ahead_ms", g.catch_ahead_ms), 0.f, 200.f);
            {
                char b[200];
                snprintf(b, sizeof b, "grab: catch %s: wait %.0f ms, looks %.0f cm out, flying above %.0f cm/s, %.0f ms ahead", g.catch_on ? "on" : "off", g.catch_seek_ms, g.catch_look_cm, g.catch_speed_cms, g.catch_ahead_ms);
                if (catch_cfg_ != b) { catch_cfg_ = b; event(b); }
            }
            g.second = num("grab_second", 1) != 0;   // free hand takes a second object (the mod's own physics handle)
            {
                char b[160];
                snprintf(b, sizeof b, "grab: either hand %s, both hands %s (join within %.0f cm)", g.either_hand ? "on" : "off", g.two_hand ? "on" : "off", g.two_reach_cm);
                if (hands_cfg_ != b) { hands_cfg_ = b; event(b); }
            }
            grab_.log_probe = num("grab_log", 1) != 0;
            {   // shoulder backpack (shoulder.hpp): grip released over a shoulder = into the game's inventory
                auto& z = grab_.zones.s;
                g.stash = z.on = num("stash_on", 1) != 0;
                z.r_cm = std::clamp(num("stash_r_cm", z.r_cm), 5.f, 40.f);
                z.x_cm = std::clamp(num("stash_x", z.x_cm), -40.f, 40.f);
                z.y_cm = std::clamp(num("stash_y", z.y_cm), 0.f, 50.f);
                z.z_cm = std::clamp(num("stash_z", z.z_cm), -60.f, 20.f);
                char b[200];
                snprintf(b, sizeof b, "stash: %s, zones %.0f cm radius at %.0f cm forward, %.0f cm out, %.0f cm up from the eyes",
                         z.on ? "on" : "off", z.r_cm, z.x_cm, z.y_cm, z.z_cm);
                if (stash_cfg_ != b) { stash_cfg_ = b; event(b); }
            }
            g.grip_spot = num("grab_grip", 1) != 0;
            g.exact = num("grab_exact", 1) != 0;
            {   // held object adjust (live)
                // per hand (grab_ctl_l_* / grab_ctl_r_*); grab_ctl_mirror: right = left mirrored (sideways, rotation, spin negated)
                const char* ax[6] = {"x", "y", "z", "pitch", "yaw", "roll"};
                const bool mir = num("grab_ctl_mirror", 0) != 0;
                float v[2][6];
                for (int h = 0; h < 2; ++h)
                    for (int i = 0; i < 6; ++i) {
                        const std::string k = std::string(h ? "grab_ctl_r_" : "grab_ctl_l_") + ax[i];
                        v[h][i] = i < 3 ? std::clamp(num(k.c_str(), 0), -60.f, 60.f) : std::clamp(num(k.c_str(), 0), -180.f, 180.f);
                    }
                if (mir) for (int i = 0; i < 6; ++i) v[1][i] = (i == 1 || i == 4 || i == 5) ? -v[0][i] : v[0][i];
                for (int h = 0; h < 2; ++h) for (int i = 0; i < 3; ++i) { g.obj_off[h][i] = v[h][i]; g.obj_rot[h][i] = v[h][i + 3]; }
                char hb[240];
                snprintf(hb, sizeof hb, "grab: held object placement left %.1f/%.1f/%.1f cm %.0f/%.0f/%.0f deg, right %.1f/%.1f/%.1f cm %.0f/%.0f/%.0f deg (right mirrors left: %s)",
                         v[0][0], v[0][1], v[0][2], v[0][3], v[0][4], v[0][5], v[1][0], v[1][1], v[1][2], v[1][3], v[1][4], v[1][5], mir ? "on" : "off");
                if (held_cfg_ != hb) { held_cfg_ = hb; event(hb); }
                g.hand_pose = std::clamp((int)std::lround(num("grab_hand_pose", 0)), 0, 2);
                g.hand_curl = std::clamp(num("grab_hand_curl", g.hand_curl), 0.f, 1.f);
            }
            g.handle_depth = std::clamp(num("grab_handle_depth", g.handle_depth), 0.f, 20.f);
            {   // grab_handles=class,class (text, not a menu row)
                auto pos = text.find("grab_handles=");
                if (pos != std::string::npos) { pos += 13; g.handles = text.substr(pos, text.find('\n', pos) == std::string::npos ? std::string::npos : text.find('\n', pos) - pos); }
            }
            g.broom = num("grab_broom", 1) != 0;
            g.piles = num("grab_piles", 1) != 0;
            log("grab (effective): piles=%d (garbage balls and other non-prop physics things picked up; grip on a chip/trash pile = the game's E on it)", g.piles);
            g.broom_grip_cm = std::clamp(num("grab_broom_grip_cm", g.broom_grip_cm), 20.f, 160.f);
            g.broom_tilt_deg = std::clamp(num("grab_broom_tilt", g.broom_tilt_deg), 0.f, 90.f);
            {   // grab_brooms=class,class (text, not a menu row)
                auto pos = text.find("grab_brooms=");
                if (pos != std::string::npos) { pos += 12; auto end = text.find('\n', pos); g.brooms = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos); }
            }
            broom_.brooms = g.brooms;
            {   // heavy props + carts (Hand pickup > Heavy objects)
                g.heavy = num("grab_heavy", 1) != 0;
                // the game's heavy-drag line (ui_UI.pivot_objectDrag, shown on heavyObjectGrabbed): hands move heavy props
                hud_parts_.set(L"pivot_objectDrag", g.heavy, "heavy objects follow the hands");
                g.corner_cm = std::clamp(num("grab_heavy_corner_cm", g.corner_cm), 2.f, 60.f);
                g.cart_reach_cm = std::clamp(num("grab_cart_reach_cm", g.cart_reach_cm), 2.f, 40.f);
                g.cart_in_cm = std::clamp(num("grab_cart_handle_in", g.cart_in_cm), -20.f, 30.f);
                g.cart_down_cm = std::clamp(num("grab_cart_handle_down", g.cart_down_cm), -20.f, 40.f);
                g.cart_up_cm = std::clamp(num("grab_cart_handle_up", g.cart_up_cm), 0.f, 40.f);
                g.cart_steer = num("grab_cart_steer", 1) != 0;
                g.one_hand_pct = std::clamp(num("grab_heavy_one_pct", g.one_hand_pct), 10.f, 100.f);
                g.top_cm = std::clamp(num("grab_heavy_top_cm", g.top_cm), 2.f, 60.f);
                g.lift_stiff = std::clamp(num("grab_heavy_lift", g.lift_stiff), 500.f, 50000.f);
                g.cart_pin = num("grab_cart_pin", 1) != 0;
                const char* hk[3] = {"grab_cart_hand_x", "grab_cart_hand_y", "grab_cart_hand_z"};
                for (int i = 0; i < 3; ++i) g.cart_hand[i] = std::clamp(num(hk[i], 0), -40.f, 40.f);
                auto pos = text.find("grab_carts=");   // text, not a menu row
                if (pos != std::string::npos) { pos += 11; auto end = text.find('\n', pos); g.carts = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos); }
                static std::string heavy_cfg;
                char b[420];
                snprintf(b, sizeof b, "grab (effective): heavy objects %s, lift strength %.0f, top band %.0f cm; carts [%s] handle reach %.0f cm, in %.1f cm, down %.1f cm, zone up %.1f cm, steer %d, one-hand speed %.0f%%, hands stick %d (offset %.1f %.1f %.1f)",
                         g.heavy ? "on" : "off", g.lift_stiff, g.top_cm, g.carts.c_str(), g.cart_reach_cm, g.cart_in_cm, g.cart_down_cm, g.cart_up_cm, g.cart_steer ? 1 : 0, g.one_hand_pct, g.cart_pin ? 1 : 0, g.cart_hand[0], g.cart_hand[1], g.cart_hand[2]);
                if (heavy_cfg != b) { heavy_cfg = b; log("%s", b); }
            }
            {   // broom placement + hand pose (live)
                const char* ok[3] = {"grab_broom_x", "grab_broom_y", "grab_broom_z"};
                const char* rk[3] = {"grab_broom_pitch", "grab_broom_yaw", "grab_broom_roll"};
                for (int i = 0; i < 3; ++i) { g.broom_off[i] = std::clamp(num(ok[i], 0), -40.f, 40.f); g.broom_rot[i] = std::clamp(num(rk[i], 0), -180.f, 180.f); }
                g.broom_flip = num("grab_broom_flip", 0) != 0;
                g.broom_fingers = num("grab_broom_fingers", 1) != 0;
                for (int i = 0; i < 3; ++i) g.mesh_rot[i] = num(i == 0 ? "handsp_pitch" : i == 1 ? "handsp_yaw" : "handsp_roll", i == 2 ? 90.f : 0.f);
                const char* fk[5] = {"thumb", "index", "middle", "ring", "pinky"};
                for (int s2 = 0; s2 < 2; ++s2) for (int f = 0; f < 5; ++f)
                    g.broom_curl[s2][f] = std::clamp(num((std::string("grab_broom_curl_") + (s2 ? "r_" : "l_") + fk[f]).c_str(), f == 0 ? 0.7f : 0.85f), 0.f, 1.f);
            }
            log("grab (effective): on=%d reach=%.0fcm floating_carry=%d adopt=%.0fcm pull=%d palm=%d cone=%.0f range=%.0f flick=%.0fdeg/s|%.0fcm/s flight=%.2fs catch=%.0fms glow=%d size=%.1f far_use=%d touch_reach=%.0fcm notes_pickup=%d",
                g.on, g.reach_cm, g.far_carry, g.adopt_cm, g.pull, g.pull_palm, g.pull_cone_deg, g.pull_range_cm, g.flick_dps, g.flick_cms, g.pull_s, g.catch_ms, g.pull_hl, g.hl_scale, g.far_use, g.use_reach_cm, g.note_pickup);
        }
        {   // swing doors pushed by hand (door.hpp Settings)
            auto& d = doors_.s;
            d.on = num("door_on", 1) != 0;
            d.touch_cm = std::clamp(num("door_touch_cm", d.touch_cm), 0.5f, 20.f);
            d.push_k = std::clamp(num("door_push_k", d.push_k), 0.05f, 2.f);
            d.min_speed = std::clamp(num("door_min_speed", d.min_speed), 0.f, 100.f);
            d.max_speed = std::clamp(num("door_max_speed", d.max_speed), 50.f, 2000.f);
            d.grip_pull = num("door_grip_pull", 1) != 0;
            d.grab_trigger = num("door_grab_trigger", 1) != 0;
            d.grab_cm = std::clamp(num("door_grab_cm", d.grab_cm), 1.f, 25.f);
            d.touch_unlatch = num("door_touch_unlatch", 0) != 0;
            d.drag_gain = std::clamp(num("door_drag_gain", d.drag_gain), 1.f, 40.f);
            d.drag_break_cm = std::clamp(num("door_break_cm", d.drag_break_cm), 5.f, 100.f);
            d.open_locked_feedback = num("door_locked_sound", 1) != 0;
            d.haptic = num("door_haptic", 0) != 0;
            d.haptic_amp = std::clamp(num("door_haptic_amp", d.haptic_amp), 0.f, 1.f);
            d.heavy = num("door_heavy", 1) != 0;
            d.log = num("door_log", 1) != 0;
            if (!d.on) doors_.release_all();
            log("doors (effective): on=%d touch=%.1fcm push=%.2f min=%.0f max=%.0fcm/s grip_pull=%d grab_trigger=%d grab=%.1fcm touch_unlatch=%d drag=%.1f/s break=%.0fcm locked_sound=%d haptic=%d heavy=%d log=%d",
                d.on, d.touch_cm, d.push_k, d.min_speed, d.max_speed, d.grip_pull, d.grab_trigger, d.grab_cm, d.touch_unlatch, d.drag_gain, d.drag_break_cm, d.open_locked_feedback, d.haptic, d.heavy, d.log);
        }
        {   // hands/head collision, shove/punch (collide_game.hpp Settings)
            auto& c = coll_.s;
            c.hands = num("coll_on", 1) != 0;
            c.hand_r = std::clamp(num("coll_r_cm", c.hand_r), 1.f, 10.f);
            c.drop = std::clamp(num("coll_anchor_cm", c.drop), 0.f, 50.f);
            c.push = num("coll_push", 1) != 0;
            c.props_block = num("coll_props_block", 1) != 0;
            c.strength = std::clamp(num("coll_strength", c.strength), 0.1f, 5.f);
            c.hand_kg = std::clamp(num("coll_hand_kg", c.hand_kg), 0.5f, 30.f);
            c.min_speed = std::clamp(num("coll_min_speed", c.min_speed), 0.f, 300.f);
            c.punch_speed = std::clamp(num("coll_punch_speed", c.punch_speed), 30.f, 800.f);
            c.sound = num("coll_sound", 1) != 0;
            c.damage = num("coll_damage", 0) != 0;
            c.haptic = num("coll_haptic", 0) != 0;
            c.haptic_amp = std::clamp(num("coll_haptic_amp", c.haptic_amp), 0.f, 1.f);
            c.head = std::clamp((int)num("head_coll", 1), 0, 2);
            c.head_r = std::clamp(num("head_r_cm", c.head_r), 3.f, 25.f);
            c.fade_cm = std::clamp(num("head_fade_cm", c.fade_cm), 1.f, 40.f);
            c.log = num("coll_log", 1) != 0;
            if (!c.hands) coll_.release();
            log("collision (effective): hands=%d r=%.1fcm anchor=%.0fcm push=%d strength=%.2f hand=%.1fkg min=%.0f punch=%.0fcm/s sound=%d damage=%d haptic=%d amp=%.2f head=%d head_r=%.0fcm fade=%.0fcm log=%d props_block=%d",
                c.hands, c.hand_r, c.drop, c.push, c.strength, c.hand_kg, c.min_speed, c.punch_speed, c.sound, c.damage, c.haptic, c.haptic_amp, c.head, c.head_r, c.fade_cm, c.log, c.props_block);
        }
        {   // climbing (climb.hpp Settings)
            auto& c = climb_.s;
            c.on = num("climb_style", 0) == 0;   // 0 VR climbing, 1 vanilla (the game's double-jump climb)
            c.reach = std::clamp(num("climb_reach_cm", c.reach), 1.f, 20.f);
            c.edge = std::clamp(num("climb_edge_cm", c.edge), 0.f, 60.f);
            c.thin = std::clamp(num("climb_thin_cm", c.thin), 0.f, 30.f);
            c.top_z = std::cos(std::clamp(num("climb_slope_deg", 60), 10.f, 85.f) * 0.0174533f);
            c.mantle = num("climb_mantle", 1) != 0;
            c.over_ms = std::clamp(num("climb_over_ms", c.over_ms), 100.f, 2000.f);
            c.over_cost = std::clamp(num("climb_over_cost", c.over_cost), 0.f, 5.f);
            c.cost_one = std::clamp(num("climb_cost_one", c.cost_one), 0.f, 2.f);
            c.cost_two = std::clamp(num("climb_cost_two", c.cost_two), 0.f, 2.f);
            c.fling = std::clamp(num("climb_fling", c.fling), 0.f, 2.f);
            c.fling_max = std::clamp(num("climb_fling_max", c.fling_max), 0.f, 1000.f);
            c.let_go = std::clamp(num("climb_let_go_cm", c.let_go), 20.f, 150.f);
            c.log = num("climb_log", 1) != 0;
            if (!c.on) climb_.release_all();
            log("climbing (effective): style=%s (vanilla double-jump climb %s) reach=%.1fcm edge=%.0fcm thin=%.0fcm ledge_slope<=%.0fdeg climb_over=%d over_ms=%.0f over_cost=%.2f cost_one=%.2f/s cost_two=%.2f/s min_energy>%.0f fling=%.2f max=%.0fcm/s let_go=%.0fcm log=%d",
                c.on ? "VR" : "vanilla", c.on ? "blocked" : "allowed", c.reach, c.edge, c.thin, std::acos(c.top_z) * 57.2958f, c.mantle, c.over_ms, c.over_cost, c.cost_one, c.cost_two, climb::kMinEnergy, c.fling, c.fling_max, c.let_go, c.log);
        }
        {   // switches and buttons pressed by touch (switches.hpp Settings)
            auto& w = switches_.s;
            w.on = num("switch_on", 1) != 0;
            w.touch_cm = std::clamp(num("switch_touch_cm", w.touch_cm), 0.5f, 10.f);
            w.rearm_cm = std::clamp(num("switch_rearm_cm", w.rearm_cm), 1.f, 20.f);
            w.cool_ms = std::clamp(num("switch_cool_ms", w.cool_ms), 100.f, 3000.f);
            w.items = num("switch_items", 1) != 0;
            w.props = num("switch_props", 1) != 0;
            w.prop_speed = std::clamp(num("switch_prop_speed", w.prop_speed), 0.f, 500.f);
            w.grip_block = num("switch_grip_block", 1) != 0;
            w.haptic = num("switch_haptic", 0) != 0;
            w.haptic_amp = std::clamp(num("switch_haptic_amp", w.haptic_amp), 0.f, 1.f);
            w.log = num("switch_log", 1) != 0;
            log("switches (effective): on=%d touch=%.1fcm rearm=%.1fcm cool=%.0fms items=%d props=%d prop_speed=%.0fcm/s grip_block=%d haptic=%d amp=%.2f log=%d",
                w.on, w.touch_cm, w.rearm_cm, w.cool_ms, w.items, w.props, w.prop_speed, w.grip_block, w.haptic, w.haptic_amp, w.log);
        }
        {   // sliding base doors: red handle + grip (slide.hpp Settings)
            auto& d = slides_.s;
            d.on = num("slide_on", 1) != 0;
            d.reach_cm = std::clamp(num("slide_reach_cm", d.reach_cm), 1.f, 30.f);
            d.half_w_cm = std::clamp(num("slide_half_w_cm", d.half_w_cm), 2.f, 100.f);
            d.low_cm = std::clamp(num("slide_low_cm", d.low_cm), 0.f, 250.f);
            d.high_cm = std::clamp(num("slide_high_cm", d.high_cm), 0.f, 250.f);
            d.haptic = num("slide_haptic", 0) != 0;
            d.haptic_amp = std::clamp(num("slide_haptic_amp", d.haptic_amp), 0.f, 1.f);
            d.log = num("slide_log", 1) != 0;
            if (!d.on) slides_.release_all();
            log("sliding doors (effective): on=%d reach=%.0fcm handle half width=%.0fcm height=%.0f..%.0fcm haptic=%d amp=%.2f log=%d",
                d.on, d.reach_cm, d.half_w_cm, d.low_cm, d.high_cm, d.haptic, d.haptic_amp, d.log);
        }
        {   // world notes: note text printed on the paper (notes.hpp Settings)
            auto& n = notes_.s;
            n.on = num("notes_on", 1) != 0;
            n.text_cm = std::clamp(num("notes_text_cm", 0.95f), 0.2f, 3.f);
            n.min_text_cm = std::clamp(num("notes_min_cm", 0.3f), 0.1f, n.text_cm);
            n.fit = num("notes_fit", 1) != 0;
            n.margin = std::clamp(num("notes_margin", 0.08f), 0.f, 0.3f);
            n.top = std::clamp(num("notes_top", 0.1f), 0.f, 0.5f);
            n.turn = (int)num("notes_turn", 2) & 3;
            n.mirror = num("notes_mirrored", 0) != 0;   // build 2 fixed the reading side; build 1's notes_mirror is ignored
            n.flip = num("notes_other_side", 0) != 0;
            n.both_faces = num("notes_both_faces", 0) != 0;
            n.upright = num("notes_upright", 1) != 0;   // notes_flip (set while build 2 showed nothing) is ignored
            n.lift_cm = std::clamp(num("notes_lift_cm", 0.05f), 0.f, 2.f);
            n.ink = std::clamp(num("notes_ink", 0.18f), 0.f, 1.f);
            n.range_cm = std::clamp(num("notes_range_cm", 200), 0.f, 1000.f);
            n.max_shown = (int)std::clamp(num("notes_max", 6), 1.f, 16.f);
            n.log = num("notes_log", 1) != 0;
            char nb[300];
            snprintf(nb, sizeof nb, "on=%d text=%.2fcm min=%.2fcm fit=%d margin=%.2f top=%.2f turn=%d mirrored=%d other_side=%d both_faces=%d upright=%d lift=%.2fcm ink=%.2f range=%.0fcm max=%d log=%d",
                     n.on, n.text_cm, n.min_text_cm, n.fit, n.margin, n.top, n.turn * 90, n.mirror, n.flip, n.both_faces, n.upright, n.lift_cm, n.ink, n.range_cm, n.max_shown, n.log);
            if (notes_cfg_ != nb) { notes_cfg_ = nb; ++notes_.settings_stamp; log("notes (effective): %s", nb); }
            if (!n.on) notes_.release();
        }
        {   // delivery drone on the trigger (drone_game.hpp)
            drone_.s.on = num("drone_trigger_open", 1) != 0;
            if (drone_cfg_ != (int)drone_.s.on) { drone_cfg_ = (int)drone_.s.on; log("drone (effective): trigger on the drone with empty hands opens it = %d", drone_cfg_); }
        }
        {   // eating: food held at the mouth (eat.hpp Settings)
            auto& e = eat_.s;
            e.on = num("eat_on", 1) != 0;
            e.mouth_cm = std::clamp(num("eat_mouth_cm", 10), 2.f, 40.f);
            e.fwd_cm = std::clamp(num("eat_fwd_cm", 6), -20.f, 30.f);
            e.down_cm = std::clamp(num("eat_down_cm", 9), -10.f, 30.f);
            e.hold_ms = std::clamp(num("eat_hold_ms", 300), 0.f, 3000.f);
            e.bite_ms = std::clamp(num("eat_bite_ms", 1000), 200.f, 5000.f);
            e.haptic = num("eat_haptic", 0) != 0;
            e.haptic_amp = std::clamp(num("eat_haptic_amp", 0.3f), 0.f, 1.f);
            e.log = num("eat_log", 1) != 0;
            {   // eat_foods=class,class (text, not a menu row)
                auto pos = text.find("eat_foods=");
                if (pos != std::string::npos) { pos += 10; auto end = text.find('\n', pos); e.foods = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos); }
            }
            log("eat (effective): on=%d mouth=%.0fcm point=%.0fcm forward %.0fcm down hold=%.0fms bite=%.0fms haptic=%d log=%d foods=%s",
                e.on, e.mouth_cm, e.fwd_cm, e.down_cm, e.hold_ms, e.bite_ms, e.haptic, e.log, e.foods.c_str());
        }
        {   // drive box lids by hand (lid.hpp Settings)
            auto& e = lid_.s;
            e.on = num("lid_on", 1) != 0;
            e.reach_cm = std::clamp(num("lid_reach_cm", 13), 0.f, 30.f);
            e.band_cm = std::clamp(num("lid_band_cm", 4), 0.f, 20.f);
            e.put_cm = std::clamp(num("lid_put_cm", 10), 0.f, 40.f);
            e.log = num("lid_log", 1) != 0;
            log("lid (effective): on=%d reach=%.0fcm band=%.0fcm put_back=%.0fcm log=%d", e.on, e.reach_cm, e.band_cm, e.put_cm, e.log);
        }
        {   // tearing packets open with both hands (tear.hpp Settings)
            auto& e = tear_.s;
            e.on = num("tear_on", 1) != 0;
            e.reach_cm = std::clamp(num("tear_reach_cm", 10), 2.f, 40.f);
            e.pull_cm = std::clamp(num("tear_pull_cm", 12), 2.f, 60.f);
            e.hold_ms = std::clamp(num("tear_hold_ms", 900), 0.f, 5000.f);
            e.stretch = std::clamp(num("tear_stretch", 0.25f), 0.f, 1.f);
            e.haptic = num("tear_haptic", 1) != 0;
            e.haptic_amp = std::clamp(num("tear_haptic_amp", 0.4f), 0.f, 1.f);
            e.sound = (int)std::clamp(num("tear_sound", 2), 0.f, 5.f);
            e.mouth = num("tear_mouth", 1) != 0;
            e.mouth_cm = std::clamp(num("tear_mouth_cm", 10), 2.f, 40.f);
            e.mouth_ms = std::clamp(num("tear_mouth_ms", 500), 0.f, 3000.f);
            e.sound_vol = std::clamp(num("tear_sound_vol", 0.8f), 0.f, 1.f);
            e.log = num("tear_log", 1) != 0;
            {   // tear_items=class,class (text, not a menu row)
                auto pos = text.find("tear_items=");
                if (pos != std::string::npos) { pos += 11; auto end = text.find('\n', pos); e.items = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos); }
            }
            log("tear (effective): on=%d reach=%.0fcm pull=%.0fcm hold=%.0fms stretch=%.2f haptic=%d amp=%.2f sound=%d vol=%.2f mouth=%d mouth_reach=%.0fcm mouth_wait=%.0fms log=%d items=%s",
                e.on, e.reach_cm, e.pull_cm, e.hold_ms, e.stretch, e.haptic, e.haptic_amp, e.sound, e.sound_vol, e.mouth, e.mouth_cm, e.mouth_ms, e.log, e.items.c_str());
        }
        {   // broom sweeping by motion (broom.hpp Settings) + held pose (grab_broom_*)
            auto& b = broom_.st.s;
            b.on = num("broom_on", 1) != 0;
            b.near_cm = std::clamp(num("broom_near_cm", 8), 1.f, 40.f);
            b.speed_cm_s = std::clamp(num("broom_speed", 40), 5.f, 300.f);
            b.stroke_cm = std::clamp(num("broom_stroke_cm", 15), 2.f, 100.f);
            b.gap_ms = std::clamp(num("broom_gap_ms", 250), 0.f, 2000.f);
            b.click = num("broom_click", 0) != 0;
            b.click_ms = std::clamp(num("broom_click_ms", 400), 100.f, 2000.f);
            b.log = num("broom_log", 1) != 0;
            broom_.world_sound = num("broom_world_sound", 0) != 0;
            const auto& g = grab_.m.s;
            log("broom (effective): sweep_by_motion=%d near_floor=%.0fcm speed=%.0fcm/s stroke=%.0fcm gap=%.0fms trigger_sweeps=%d trigger_every=%.0fms log=%d | held_as_broom=%d grip=%.0fcm_from_head tilt=%.0fdeg flip=%d offset=%.1f/%.1f/%.1fcm turn=%.0f/%.0f/%.0fdeg brooms=%s",
                b.on, b.near_cm, b.speed_cm_s, b.stroke_cm, b.gap_ms, b.click, b.click_ms, b.log, g.broom, g.broom_grip_cm, g.broom_tilt_deg, g.broom_flip,
                g.broom_off[0], g.broom_off[1], g.broom_off[2], g.broom_rot[0], g.broom_rot[1], g.broom_rot[2], g.brooms.c_str());
            log("broom (effective): world_hit_sounds=%d hand_offset=%.1f/%.1f/%.1fcm hand_turn=%.0f/%.0f/%.0fdeg (mirrored on the left hand) mesh_turn(handsp)=%.0f/%.0f/%.0f",
                broom_.world_sound, num("grab_broom_hand_x", 0), num("grab_broom_hand_y", 0), num("grab_broom_hand_z", 0),
                num("grab_broom_hand_pitch", 0), num("grab_broom_hand_yaw", 0), num("grab_broom_hand_roll", 0), g.mesh_rot[0], g.mesh_rot[1], g.mesh_rot[2]);
            log("broom (effective): own_finger_curl=%d left=%.2f/%.2f/%.2f/%.2f/%.2f right=%.2f/%.2f/%.2f/%.2f/%.2f (thumb..pinky)", g.broom_fingers,
                g.broom_curl[0][0], g.broom_curl[0][1], g.broom_curl[0][2], g.broom_curl[0][3], g.broom_curl[0][4],
                g.broom_curl[1][0], g.broom_curl[1][1], g.broom_curl[1][2], g.broom_curl[1][3], g.broom_curl[1][4]);
        }
        touch_on_ = num("touch_on", 1) != 0;
        {   // performance log: effective values (gated settings are logged, user file can override the defaults)
            const bool pl = num("perf_log", 1) != 0; const float ph = std::clamp(num("perf_hitch_ms", 30), 15.f, 200.f);
            if (first || pl != perf_log_ || ph != perf_hitch_ms_)
                log("perf: frame-time log %s, stutter threshold %.0f ms; hand_gpcm_cache=%.0f diag_probes=%.0f (Developer > Performance)",
                    pl ? "on" : "off", ph, num("hand_gpcm_cache", 1), num("diag_probes", 0));
            perf_log_ = pl; perf_hitch_ms_ = ph;
        }
        touch_block_use_ = num("touch_block_use", 1) != 0;
        touch_block_aim_ = num("touch_block_aim", 1) != 0;
        touch_block_cm_ = num("touch_block_cm", touch_block_cm_);
        snap_turn_ = num("ctl_snap_turn", 0) != 0;     // 0 = smooth turn (default), 1 = UEVR snap turn
        turn_speed_ = num("ctl_turn_speed", turn_speed_);
        turn_deadzone_ = std::clamp(num("ctl_turn_deadzone", turn_deadzone_), 0.f, 0.9f);
        yaw_scale_ = std::max(0.01f, num("ctl_yaw_scale", yaw_scale_));
        turn_method_ = (int)num("ctl_turn_method", 0);
        int aim = (int)num("ctl_aim_method", 1);   // UEVR enum: 0 game, 1 head, 2 right controller, 3 left; hand ray: votv_hand_aim.lua
        if (s.left_handed && aim == 2) aim = 3;
        if (aim >= 0 && aim <= 5) aim_method_ = aim;
        ui_still_ = num("ctl_ui_still", 1) != 0;  // Game HUD and pause menu > Pause menu stays put
        computer_aim_ = (int)num("ctl_computer_aim", 0);  // UEVR aim while the game holds the view on a computer; -1 = no change
        // Applied (and re-applied) by enforce_uevr_values: UEVR loads the profile config *after* plugins
        // initialise, which overwrote these on the 01:40 run (aim stayed 0, snap turn off).
        uevr_check_t_ = 0;
        if (was_enabled && !s.enabled) mapper_.release_all("disabled");
        log("settings %s (%s): enabled=%d left_handed=%d aim=%d computer_aim=%d ui_still=%d snap=%d zero_pad=%d trig=%.2f/%.2f move=%.2f",
            first ? "loaded" : "reloaded", menu_.store.lines.empty() ? "file missing, defaults" : (menu_.store.user.empty() ? "file" : "file + user"), s.enabled, s.left_handed,
            aim_method_, computer_aim_, ui_still_, snap_turn_, zero_pad_, s.trigger_press, s.trigger_release, s.move_threshold);
    }

    // UEVR mod values this plugin owns. Checked every second; re-set and logged when they differ (profile
    // config load, UEVR menu). The settings file is the source of truth.
    // Computer / screen view (mainPlayer_C tick: activeInterface valid && isLookAt -> makeLookAt, which every tick
    // RInterpTo's the control rotation toward the screen; mainPlayer.txt 132AB/6372). UEVR's head aim also writes
    // the control rotation every frame, so the two fight (user 2026-11-29: head yaw mirrored at a computer).
    // While it holds, enforce_uevr_values uses ctl_computer_aim (default 0 = game aim: the game owns the rotation,
    // the HMD only adds the view offset). Swallows all errors: a missing property means "not in the view".
    void check_computer_view() {
        bool now = false;
        try {
            if (auto* pawn = API::get()->get_local_pawn(0)) {
                auto* ai = pawn->get_property_data<API::UObject*>(L"activeInterface");
                now = ai != nullptr && *ai != nullptr && API::UObjectHook::exists(*ai) && pawn->get_bool_property(L"isLookAt");
                if (now && (*ai)->get_class() != nullptr) {
                    std::wstring w = (*ai)->get_class()->get_fname()->to_string();
                    const std::string cls(w.begin(), w.end());
                    if (cls != term_class_) {
                        term_class_ = cls;
                        term_idx_ = votv::term::find(cls);
                        event("terminal: " + std::string(votv::term::kTerminals[term_idx_].name) + " (screen widget " + cls + ")");
                    }
                }
            }
        } catch (...) { now = false; }
        if (!now && term_idx_ >= 0) { term_idx_ = -1; term_class_.clear(); }
        // UEVR head aim (IXRTrackingSystemHook::update_view_rotation, aim 1) moves the HMD yaw into the control rotation
        // and recenter_view()s it out of the image every frame, so the head shows only if the camera follows the control
        // rotation. mainPlayer's camera arm `lag` stops following it (bUsePawnControlRotation false) when seated
        // (sit, mainPlayer.txt 260D/29DD), ragdolled and in first-person-body animations (re-enabled 676E/E044): head
        // yaw then vanishes from the view and the world turns with the head. Same aim switch as the screens; kept
        // separate from computer_view_, which also blocks grab/doors/typing.
        bool free_cam = false; std::string why;
        try {
            if (auto* pawn = API::get()->get_local_pawn(0)) {
                auto* lag = pawn->get_property_data<API::UObject*>(L"lag");
                free_cam = lag != nullptr && *lag != nullptr && API::UObjectHook::exists(*lag) && !(*lag)->get_bool_property(L"bUsePawnControlRotation");
                auto* so = pawn->get_property_data<API::UObject*>(L"sittingOn");
                if (free_cam && so != nullptr && *so != nullptr && API::UObjectHook::exists(*so) && (*so)->get_class() != nullptr) {
                    std::wstring w = (*so)->get_class()->get_fname()->to_string();
                    why = "seated on " + std::string(w.begin(), w.end());
                } else if (free_cam) why = pawn->get_bool_property(L"isRagdoll") ? "ragdoll" : "body animation";
            }
        } catch (...) { free_cam = false; }
        // Sleep (mainGamemode.txt 3AC9..3CD5): the controller possesses a playerSleepingPawn_C (no camera, no control
        // rotation use) and SetViewTargetWithBlend(sleepCam), a fixed CameraActor outside the base, at time dilation 20;
        // wake (421A..4289) goes back to mainPlayer. Head aim (1) moves the HMD yaw into the control rotation, which
        // nothing there follows, and recenters it out of the image: pitch stayed, yaw was lost (user 2026-12-01).
        // Game aim (0) while asleep, always: the HMD only adds the view offset to sleepCam.
        bool asleep = false;
        try {
            if (auto* pawn = API::get()->get_local_pawn(0); pawn != nullptr && pawn->get_class() != nullptr)
                asleep = pawn->get_class()->get_fname()->to_string().find(L"playerSleepingPawn") != std::wstring::npos;
        } catch (...) { asleep = false; }
        if (asleep != sleep_view_) {
            sleep_view_ = asleep;
            uevr_check_t_ = 0;
            event(asleep ? "sleep view on (playerSleepingPawn possessed, the game shows its fixed sleep camera), aim " + std::to_string(view_aim()) + ": head turns the view freely, collision off"
                         : "sleep view off (back in the player), aim " + std::to_string(view_aim()));
        }
        if (free_cam != seated_view_) {
            seated_view_ = free_cam;
            uevr_check_t_ = 0;
            event(free_cam ? "seated view on (" + why + ": the game's camera arm stops following the control rotation, so head aim would erase head yaw), aim " + std::to_string(view_aim())
                           : "seated view off (camera follows the control rotation again), aim " + std::to_string(view_aim()));
        }
        if (now == computer_view_) return;
        computer_view_ = now;
        uevr_check_t_ = 0;  // apply the aim change on this tick
        event(std::string("computer view ") + (now ? "on (activeInterface + isLookAt)" : "off") + ", aim " + std::to_string(view_aim()));
    }

    // ctl_computer_aim (VR menu "Aim at screens/seat"): 0 Game, 1 Head, 2 Off (leave ctl_aim_method); -1 = Off (old files).
    int view_aim() const {
        if (sleep_view_) return 0;   // asleep: game aim, not a setting (head aim loses yaw on the fixed sleep camera)
        const bool held = computer_view_ || seated_view_;
        return (held && (computer_aim_ == 0 || computer_aim_ == 1)) ? computer_aim_ : aim_method_;
    }

    // Pause menu / inventory (votv_pointer active outside the 2D main menu). Cause of "the pause menu moves with my head"
    // (run 2026-11-30_23-48-45, Esc at 23:53:17): gameplay runs UEVR head aim (VR_AimMethod 1), which turns the game's
    // control rotation with the head, and UEVR's UI screen sits on that rotation (aim 2 moved the whole HUD with the hand,
    // user 2026-11-27 02:56). The pause menu pauses the game, so game aim (0) leaves nothing turning the screen: it stays
    // where it opened, as at a computer (ctl_computer_aim) and in the main menu (menu pin).
    void check_cursor_screen() {
        bool twod = false;
        try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
        const bool now = !twod && pointer_active();
        if (now == cursor_screen_) return;
        cursor_screen_ = now;
        uevr_check_t_ = 0;  // apply the aim change on this tick
        event(std::string("cursor screen ") + (now ? "open (pause menu / inventory)" : "closed") + ", aim " +
              std::to_string(now && ui_still_ ? 0 : aim_method_) + (now && !ui_still_ ? " (ctl_ui_still=0: screen follows the aim)" : ""));
    }

    // Main menu screen placement (user 2026-11-30: "the main menu is offset differently than the HUD"). The main menu
    // runs in UEVR's 2D screen mode (votv_menu_camera.lua), which shows the game on the same UEVR UI quad as the HUD
    // (UI_Distance/UI_Size/UI_X_Offset/UI_Y_Offset). While the 2D screen is on, the main-menu values the user set
    // (Game HUD and pause menu > Main menu screen) replace the HUD's; the HUD's values come back when it goes off.
    // Unset main-menu values leave that UEVR value alone. votv_pointer reads UI_* live, so its ray follows.
    struct MmKey { const char* key; const char* uevr; };
    static constexpr MmKey kMainMenuScreen[] = {
        {"mm_ui_distance", "UI_Distance"}, {"mm_ui_size", "UI_Size"}, {"mm_ui_x", "UI_X_Offset"}, {"mm_ui_y", "UI_Y_Offset"}};
    void check_main_menu_screen() {
        bool twod = false;
        try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
        if (twod == mm_screen_) return;
        mm_screen_ = twod;
        std::string parts;
        if (twod) {
            mm_saved_.clear();
            for (auto& m : kMainMenuScreen) {
                std::string old;
                try { old = API::VR::get_mod_value<std::string>(m.uevr); } catch (...) { continue; }
                const std::string v = menu_.store.user.count(m.key) ? menu_.store.get(m.key, "") : std::string();
                if (v.empty()) { parts += std::string(" ") + m.uevr + " " + old + " (HUD value, main-menu value not set)"; continue; }
                mm_saved_[m.uevr] = old;
                const std::string val = vmenu::fmt_num((float)atof(v.c_str()));
                API::get()->param()->vr->set_mod_value(m.uevr, val.c_str());
                parts += std::string(" ") + m.uevr + " " + old + "->" + val;
            }
            event("main menu screen: 2D screen on, placement" + parts);
        } else {
            for (auto& [k, v] : mm_saved_) {
                API::get()->param()->vr->set_mod_value(k.c_str(), v.c_str());
                parts += " " + k + "=" + v;
            }
            mm_saved_.clear();
            event("main menu screen: 2D screen off, HUD placement back:" + (parts.empty() ? std::string(" (nothing changed)") : parts));
            apply_uevr_keys("");   // the HUD values set in this menu win over whatever was saved
        }
    }

    // A main-menu screen value changed while the main menu is shown (settings menu open on it): applied at once.
    // The HUD value is saved the first time (put back when the 2D screen goes off); a reset value gets the HUD's back.
    void mm_apply_live(const std::string& only) {
        for (auto& m : kMainMenuScreen) {
            if (!only.empty() && only != m.key) continue;
            const std::string v = menu_.store.user.count(m.key) ? menu_.store.get(m.key, "") : std::string();
            if (v.empty()) {
                auto it = mm_saved_.find(m.uevr);
                if (it == mm_saved_.end()) continue;
                API::get()->param()->vr->set_mod_value(m.uevr, it->second.c_str());
                event(std::string("main menu screen: ") + m.uevr + " back to the HUD value " + it->second + " (reset)");
                mm_saved_.erase(it);
                continue;
            }
            if (!mm_saved_.count(m.uevr)) { try { mm_saved_[m.uevr] = API::VR::get_mod_value<std::string>(m.uevr); } catch (...) { continue; } }
            const std::string val = vmenu::fmt_num((float)atof(v.c_str()));
            API::get()->param()->vr->set_mod_value(m.uevr, val.c_str());
            event(std::string("main menu screen: ") + m.uevr + " set " + val + " (menu, live)");
        }
    }

    void enforce_uevr_values() {
        // Flat 2D main menu: votv_menu_camera.lua pins the screen (forces aim 0, snap off) and restores the
        // saved values when the menu is left, so don't fight it here (menu-laser thread, 2026-11-27).
        bool twod = false;
        try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
        if (twod) return;
        if (!uevr_applied_) { uevr_applied_ = true; apply_uevr_keys(""); }
        int aim = view_aim();
        if (cursor_screen_ && ui_still_) aim = 0;
        const std::string want_aim = std::to_string(aim);
        const bool want_snap = snap_turn_ && !layer_on_;
        const std::string aim_now = API::VR::get_mod_value<std::string>("VR_AimMethod");
        const bool snap_now = API::VR::get_mod_value<bool>("VR_SnapTurn");
        if (aim_now != want_aim || (int)API::VR::get_aim_method() != aim) {
            API::get()->param()->vr->set_mod_value("VR_AimMethod", want_aim.c_str());
            API::VR::set_aim_method((API::VR::AimMethod)aim);
            event("uevr: VR_AimMethod was " + aim_now + ", set " + want_aim + " (now " +
                  API::VR::get_mod_value<std::string>("VR_AimMethod") + ")");
        }
        if (snap_now != want_snap) {
            API::VR::set_mod_value("VR_SnapTurn", want_snap);
            event(std::string("uevr: VR_SnapTurn was ") + (snap_now ? "true" : "false") + ", set " +
                  (want_snap ? "true" : "false") + " (now " +
                  (API::VR::get_mod_value<bool>("VR_SnapTurn") ? "true" : "false") + ")");
        }
    }

    // Right stick X in the trace (pushed left/right/centre), to line turning reports up with the stick.
    void trace_right_stick(const votv::PadState& p) {
        int st = p.rx > 0.5f ? 1 : (p.rx < -0.5f ? -1 : 0);
        if (std::fabs(p.rx) < 0.3f) st = 0; else if (st == 0) return;   // hysteresis
        if (st != rstick_x_state_) {
            rstick_x_state_ = st;
            event(st == 0 ? "r_stick x centre" : (st > 0 ? "r_stick x right" : "r_stick x left"));
        }
    }

    // ---- output ----
    void send_key(const std::string& key, bool down, const std::string& why) {
        INPUT in{};
        if (key == "LeftMouseButton" || key == "RightMouseButton" || key == "MiddleMouseButton") {
            in.type = INPUT_MOUSE;
            in.mi.dwFlags = key[0] == 'L' ? (down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP)
                          : key[0] == 'R' ? (down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP)
                                          : (down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP);
        } else if (key == "MouseScrollUp" || key == "MouseScrollDown") {
            if (down) send_wheel(key == "MouseScrollUp" ? 1 : -1, why);
            return;
        } else {
            WORD vk = vk_for(key);
            if (vk == 0) { event("unsupported key " + key + " (" + why + ")"); return; }
            in.type = INPUT_KEYBOARD;
            in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
            in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
            if (vk == VK_RMENU || vk == VK_RCONTROL || (vk >= VK_LEFT && vk <= VK_DOWN)) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        }
        UINT sent = SendInput(1, &in, sizeof(in));
        event(std::string(down ? "down " : "up ") + key + " (" + why + ")" + (sent == 1 ? "" : " SENDINPUT FAILED"));
    }
    void send_wheel(int notches, const std::string& why) {
        INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_WHEEL; in.mi.mouseData = (DWORD)(notches * WHEEL_DELTA);
        UINT sent = SendInput(1, &in, sizeof(in));
        event(std::string("wheel ") + std::to_string(notches) + " (" + why + ")" + (sent == 1 ? "" : " SENDINPUT FAILED"));
    }
    void send_mouse_move(float dx, float dy) {
        mouse_acc_x_ += dx; mouse_acc_y_ += dy;
        LONG ix = (LONG)mouse_acc_x_, iy = (LONG)mouse_acc_y_;
        if (ix == 0 && iy == 0) return;
        mouse_acc_x_ -= ix; mouse_acc_y_ -= iy;
        INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_MOVE; in.mi.dx = ix; in.mi.dy = iy;
        SendInput(1, &in, sizeof(in));
    }

    // ---- test driver ----
    // votv_driver.txt: first line "id <name>", then one keyframe per line:
    //   <ms> [a b x y r_grip l_grip r_thumb l_thumb menu] [rt=0..1] [lt=] [lx=-1..1] [ly=] [rx=] [ry=]
    // Each keyframe holds until the next; the last should be neutral. The file is renamed to
    // votv_driver.<id>.done when picked up, so a request never replays.
    void poll_driver_file() {
        fs::path p = dir_ / "votv_driver.txt";
        std::error_code ec;
        if (!fs::exists(p, ec) || !drv_.empty()) return;
        std::istringstream in(read_file(p));
        std::string line, id = "unnamed";
        std::vector<Frame> frames;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string tok; if (!(ls >> tok)) continue;
            if (tok == "id") { ls >> id; continue; }
            if (tok[0] == '#') continue;
            Frame f{atof(tok.c_str()), {}};
            while (ls >> tok) {
                auto eq = tok.find('=');
                if (eq != std::string::npos) {
                    float v = (float)atof(tok.c_str() + eq + 1); auto k = tok.substr(0, eq);
                    if (k == "rt") f.p.rt = v; else if (k == "lt") f.p.lt = v; else if (k == "lx") f.p.lx = v;
                    else if (k == "ly") f.p.ly = v; else if (k == "rx") f.p.rx = v; else if (k == "ry") f.p.ry = v;
                    else { event("driver: rejected unknown axis " + k); return; }
                    continue;
                }
                static const std::map<std::string, uint16_t> bits = {
                    {"a", votv::PAD_A}, {"b", votv::PAD_B}, {"x", votv::PAD_X}, {"y", votv::PAD_Y},
                    {"r_grip", votv::PAD_RSHOULDER}, {"l_grip", votv::PAD_LSHOULDER}, {"r_thumb", votv::PAD_RTHUMB},
                    {"l_thumb", votv::PAD_LTHUMB}, {"menu", votv::PAD_START}};
                auto it = bits.find(tok);
                if (it == bits.end()) { event("driver: rejected unknown button " + tok); return; }
                f.p.buttons |= it->second;
            }
            frames.push_back(f);
        }
        fs::rename(p, dir_ / ("votv_driver." + id + ".done"), ec);
        if (frames.empty()) { event("driver: empty scenario " + id); return; }
        drv_ = frames; drv_id_ = id; drv_start_ = now_ms();
        mapper_.release_all("driver start");
        event("driver: start " + id + " (" + std::to_string(frames.size()) + " frames)");
    }
    bool driver_active(double t, votv::PadState& p) {
        if (drv_.empty()) return false;
        const double e = t - drv_start_;
        if (e > drv_.back().ms) {
            mapper_.release_all("driver end"); event("driver: end " + drv_id_); drv_.clear();
            return false;
        }
        for (auto& f : drv_) if (f.ms <= e) p = f.p;
        return true;
    }
};

VotvControls g_plugin{};

}  // namespace
