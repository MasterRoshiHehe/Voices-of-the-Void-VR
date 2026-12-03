// VOTV VR laser pointer for flat menus: UEVR C++ plugin (built against UEVR's MIT-licensed plugin headers only).
//
// Active only while UEVR's 2D screen mode is on (the menu script turns it on in the main menu), the headset
// is active and the game window has focus. Then it:
//   - casts a ray from the aiming hand (right; left with ctl_left_handed=1 in scripts\votv_controls.txt) onto
//     a model of UEVR's flat screen (pointer_math.hpp: follows head yaw, not pitch; live-calibrated),
//   - moves the OS cursor to the hit point inside the game window (plus a 1 px relative move so Slate sees
//     a hover), trigger = left click, stick up/down = mouse wheel. The recipe is the one proven on the menus
//     on 2026-11-27 02:13 (SendInput, 40-byte INPUT, move before click; PostMessage didn't work),
//   - draws a dot at the hit point into the game's backbuffer (D3D11 ClearView), which UEVR's 2D screen
//     shows: the dot is the visible cursor (the game shows none in the menu).
// Exports `extern "C" bool votv_pointer_active()` for votv_controls.dll, which then sends nothing for the
// right trigger, right stick and A (agreed with the controls thread, 2026-11-27).
//
// Files in UEVR's profile folder (persistent dir):
//   scripts\votv_pointer.txt   live settings (key=value, re-read every second; see Settings)
//   votv_pointer_trace.txt     activation, hits (rate-limited), clicks, wheel, errors, with ms timestamps
#include <windows.h>
#include <d3d11_1.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "uevr/Plugin.hpp"
#include "pointer_math.hpp"

using namespace uevr;
namespace fs = std::filesystem;

static std::atomic<bool> g_active{false};

extern "C" __declspec(dllexport) bool votv_pointer_active() { return g_active.load(); }

// Inventory bag (votv_controls.dll bag_game.hpp, 2026-12-02): while a hand holds the bag, the laser is the other hand,
// and the inventory screen moves with the bag, so UEVR's UI values are read every tick instead of once a second.
// Returns the bag hand (0 left, 1 right) or -1.
static int bag_side() {
    using Fn = int (*)();
    static Fn fn = nullptr;
    static double next_try = 0;
    if (fn == nullptr) {
        const double t = (double)GetTickCount64();
        if (t < next_try) return -1;
        next_try = t + 2000;
        HMODULE m = GetModuleHandleW(L"votv_controls.dll");
        if (m != nullptr) fn = (Fn)GetProcAddress(m, "votv_bag_side");
        if (fn == nullptr) return -1;
    }
    return fn();
}

namespace {

double now_ms() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

std::map<std::string, std::string> parse_kv(const fs::path& p) {
    std::map<std::string, std::string> kv;
    std::ifstream f(p);
    std::string line;
    while (std::getline(f, line)) {
        auto hash = line.find('#');
        if (hash != std::string::npos) line = line.substr(0, hash);
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string s) {
            s.erase(0, s.find_first_not_of(" \t\r\n"));
            s.erase(s.find_last_not_of(" \t\r\n") + 1);
            return s;
        };
        kv[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return kv;
}

UINT send_mouse(DWORD flags, LONG dx = 0, LONG dy = 0, DWORD data = 0) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.mouseData = data;
    in.mi.dwFlags = flags;
    return SendInput(1, &in, sizeof(INPUT));  // events inserted (1) or 0 (blocked, e.g. UIPI)
}

// Real mouse move to a screen point (physical pixels): SendInput MOUSEEVENTF_MOVE|ABSOLUTE|VIRTUALDESK, so the
// game sees a genuine mouse move and draws its own cursor (which reaches the headset through UEVR's 2D screen).
UINT send_abs_move(POINT pt) {
    const long ax = votv::abs_coord(pt.x, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN));
    const long ay = votv::abs_coord(pt.y, GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    return send_mouse(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK, ax, ay);
}

// Per-monitor DPI awareness for this thread while it maps client <-> screen pixels (2560x1440 at 125%).
struct DpiScope {
    DPI_AWARENESS_CONTEXT old = nullptr;
    DpiScope() { old = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); }
    ~DpiScope() { if (old) SetThreadDpiAwarenessContext(old); }
};

// One line of evidence per click (live session 2026-11-27: clicks counted in the trace weren't proven to reach
// the menu): SendInput result, last error, foreground window owner and title, OS cursor position.
std::string click_context(UINT sent) {
    DWORD err = sent ? 0 : GetLastError();
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    char title[128]{};
    GetWindowTextA(fg, title, sizeof(title));
    POINT cur{};
    GetCursorPos(&cur);
    char buf[400];
    snprintf(buf, sizeof(buf), "SendInput=%u err=%lu fg='%s' %s cursor %ld,%ld", sent, err, title,
             pid == GetCurrentProcessId() ? "(game)" : "(NOT the game)", cur.x, cur.y);
    return buf;
}

struct Settings {
    bool enabled = true;
    votv::ScreenModel screen;
    float trigger_on = 0.6f, trigger_off = 0.4f;
    float wheel_threshold = 0.6f;
    double wheel_repeat_ms = 150;
    int dot_px = 10;
    float dot_r = 1.0f, dot_g = 0.15f, dot_b = 0.15f;
    bool left_handed = false;
    bool trace_hits = true;
    bool dot_desktop = true;      // game backbuffer (PC monitor)
    bool dot_framework = false;   // UEVR framework texture: drawn there 02:39, not visible in the headset
    float dot_framework_scale = 1.0f;
    bool dot_ui = true;           // UEVR's UI render target (Slate / menus)
    bool dot_scene = true;        // UEVR's scene render target
    bool dot_umg = true;          // tell the menu Lua script to draw its green UMG dot at the mouse
    bool calibrate = false;       // ptr_calibrate=1: trigger records the 4 screen corners, no clicks
    bool click = true;            // ptr_click=0: never click (pointing only)
    bool uevr_screen = true;      // ptr_screen_uevr=1: quad = UEVR's own UI quad (UI_Distance/Size/X/Y_Offset, read live); 0 = ptr_screen_* model
    bool follow_yaw = false;      // ptr_screen_follow_yaw=1: screen model follows head yaw (old model); 0 = pinned at activation
    float off_x = 0, off_y = 0;   // ptr_offset_x/y: UV trim (fraction of the screen), fallback only
    // Cursor offsets set in the VR menu (user 2026-11-30: "cursor still extremely offset"), percent of the screen,
    // + = right / up. Main menu (2D screen) and in-game cursor screens (pause menu, inventory) are set separately.
    float menu_cur_x = 0, menu_cur_y = 0;   // ptr_menu_cursor_x/y
    float game_cur_x = 0, game_cur_y = 0;   // ptr_game_cursor_x/y
    float scale = 1;              // ptr_scale: UV scale about the centre, fallback only
    bool ui_screens = true;       // ptr_ui_screens: also active on gameplay cursor screens (inventory) on UEVR's UI layer
    bool ui_top_left = true;      // ptr_ui_top_left: game client drawn 1:1 into the UI target's top-left (0 = stretched)
    std::string ui_classes =      // ptr_ui_classes: comma list of widget class paths
        "/Game/umg/test/ui_FreeLayoutInventory.ui_FreeLayoutInventory_C,/Game/umg/interfaces/ui_playerInventory.ui_playerInventory_C,"
        "/Game/umg/interfaces/ui_menu.ui_menu_C";   // pause menu = mainGamemode.pause_mainMenu (a ui_menu_C), 2026-11-30
    float smooth = 0.35f;         // ptr_smooth: low-pass factor per tick (1 = no smoothing)
    int deadzone_px = 1;          // ptr_deadzone_px: don't move the cursor for smaller changes
    double mouse_pause_ms = 500;  // ptr_mouse_pause_ms: pause after the real mouse moved
    // Clicks (run 2026-12-01_03-19-51: the trigger pull moved the cursor 10-140 px between button down and up, and
    // repeated clicks on one item landed 10-30 px apart, so Windows never sent a double click (needs +-2 px)).
    float click_hold_pct = 2.0f;  // ptr_click_hold (VR menu): cursor stays put while a button is held until the hand moves this % of the screen width
    float click_snap_pct = 4.0f;  // ptr_click_snap (VR menu): a click within the double-click time this close to the last one lands exactly on it
    float edge_margin = 0.5f;     // ptr_edge_margin: pointing up to this far past the edge keeps the cursor on the edge (no clicks there)
    int guard_px = 12;            // ptr_guard_px: OS cursor moved by more than this = real mouse (was 2: a 3 px nudge paused the pointer)
};

class VotvPointer : public Plugin {
public:
    void on_initialize() override {
        dir_ = API::get()->get_persistent_dir();
        trace_.open(dir_ / "votv_pointer_trace.txt", std::ios::app);
        log("start: plugin votv_pointer v1, profile dir %s", dir_.string().c_str());
        load_settings(true);
        trigger_action_ = API::VR::get_action_handle("/actions/default/in/Trigger");
    }

    void on_pre_engine_tick(API::UGameEngine*, float) override {
        const double t = now_ms();
        if (t - settings_t_ > 1000) {
            settings_t_ = t;
            load_settings(false);
            API::get()->dispatch_lua_event("votv_ptr", s_.dot_umg ? "umg_dot=1" : "umg_dot=0");  // menu script's UMG dot switch
            read_uevr_screen();
        }
        // laser hand: the hand without the bag while the bag is out (logged on change)
        const int bag = bag_side();
        const bool lh = bag >= 0 ? bag == 1 : s_.left_handed;
        if (bag != bag_logged_) {
            log("bag %s: laser on the %s hand", bag < 0 ? "put away" : (bag ? "in the right hand" : "in the left hand"), lh ? "left" : "right");
            bag_logged_ = bag;
            if (lh != lh_) rclick_action_ = 0;   // A/X for the new hand
        }
        if (lh != lh_) { lh_ = lh; rclick_action_ = 0; release_all(); }
        if (bag >= 0) read_uevr_screen_quiet();

        std::string why;
        bool twod = false;
        try { twod = API::VR::get_mod_value<bool>("VR_2DScreenMode"); } catch (...) {}
        if (!twod && s_.ui_screens && t - ui_check_t_ > 250) { ui_check_t_ = t; ui_screen_ = find_ui_screen(); }
        if (twod) ui_screen_.clear();
        if (!s_.enabled) why = "disabled";
        else if (!twod && ui_screen_.empty()) why = ui_cursor_ ? "game cursor shown but no ptr_ui_classes widget visible" : "not in 2D screen mode or a cursor UI screen";
        else if (!API::VR::is_hmd_active()) why = "hmd inactive";
        else if (!game_hwnd()) why = "game not focused";
        const bool active = why.empty();
        // Log every change of the reason (not only active/inactive flips): a cursor screen that opens while the
        // game is unfocused, or a container UI the class list misses, used to leave no trace (drone sack, 2026-11-30).
        if (why != last_why_) {
            if (!active && g_active.load() == active) log("still inactive: %s", why.c_str());
            last_why_ = why;
        }
        if (active != g_active.load()) {
            if (!active) release_all();
            g_active = active;
            if (active) log("active (%s, %s hand)", twod ? "2D screen" : ("UI layer: " + ui_screen_).c_str(), lh_ ? "left" : "right");
            else log("inactive: %s", why.c_str());
            ui_mode_ = active && !twod;
            if (active) {
                auto hp = API::VR::get_pose(API::VR::get_hmd_index());
                pin_head_ = {hp.position.x, hp.position.y, hp.position.z};
                pin_rot_ = {hp.rotation.x, hp.rotation.y, hp.rotation.z, hp.rotation.w};
                smoother_.reset();
                guard_ = votv::MouseGuard{};
                log("  screen model %s", s_.follow_yaw ? "follows head yaw (ptr_screen_follow_yaw=1)" : "pinned at this head pose");
                votv::Quat hq{hp.rotation.x, hp.rotation.y, hp.rotation.z, hp.rotation.w};
                auto f = votv::forward_of(hq);
                log("  hmd pos (%.2f %.2f %.2f) forward (%.2f %.2f %.2f)", hp.position.x, hp.position.y, hp.position.z, f.x, f.y, f.z);
                auto so = API::VR::get_standing_origin();
                auto ro = API::VR::get_rotation_offset();
                log("  uevr standing origin (%.2f %.2f %.2f) rotation offset (%.3f %.3f %.3f %.3f); screen source %s", so.x, so.y, so.z,
                    ro.x, ro.y, ro.z, ro.w, s_.uevr_screen ? (uevr_follow_ ? "UEVR, UI_FollowView=true (yaw-follow model)" : "UEVR fixed quad") : "ptr_screen_* model");
            }
        }
        if (!active) { dot_visible_ = false; return; }
        if (active && twod == ui_mode_.load()) { ui_mode_ = !twod; smoother_.reset(); log("mode now %s", twod ? "2D screen" : "UI layer"); }

        // Ray from the aiming hand onto the screen model.
        auto hp = API::VR::get_pose(API::VR::get_hmd_index());
        auto idx = lh_ ? API::VR::get_left_controller_index() : API::VR::get_right_controller_index();
        auto ap = API::VR::get_aim_pose(idx);
        votv::Vec3 head{hp.position.x, hp.position.y, hp.position.z};
        votv::Quat hq{hp.rotation.x, hp.rotation.y, hp.rotation.z, hp.rotation.w};
        votv::Vec3 origin{ap.position.x, ap.position.y, ap.position.z};
        votv::Quat aq{ap.rotation.x, ap.rotation.y, ap.rotation.z, ap.rotation.w};
        // Pinned (default): the head pose captured at activation, matching the menu script's world-fixed quad.
        // Default: UEVR's own quad (world-fixed with UI_FollowView=false, which the menu script forces).
        std::optional<votv::Screen> screen;
        if (s_.uevr_screen && !uevr_follow_) {
            auto so = API::VR::get_standing_origin();
            auto ro = API::VR::get_rotation_offset();
            screen = votv::place_screen_fixed(uevr_m_, {so.x, so.y, so.z}, {ro.x, ro.y, ro.z, ro.w});
        }
        else if (s_.uevr_screen) screen = votv::place_screen(head, hq, uevr_m_);  // shortcut: follow-view modelled yaw-only, only if the menu pin is off
        else screen = votv::place_screen(s_.follow_yaw ? head : pin_head_, s_.follow_yaw ? hq : pin_rot_, s_.screen);
        std::optional<votv::Hit> hit;
        if (screen) hit = votv::hit_screen(*screen, origin, votv::forward_of(aq));
        if (hit) {
            votv::trim_uv(hit->u, hit->v, s_.off_x, s_.off_y, s_.scale);
            hit->u += (twod ? s_.menu_cur_x : s_.game_cur_x) / 100.f;
            hit->v -= (twod ? s_.menu_cur_y : s_.game_cur_y) / 100.f;
            hit->on_screen = hit->u >= 0 && hit->u <= 1 && hit->v >= 0 && hit->v <= 1;
            // Pointing just past the edge: keep the cursor on the edge, so it never vanishes (clicks stay off there).
            const float mg = s_.edge_margin;
            if (!hit->on_screen && hit->u > -mg && hit->u < 1 + mg && hit->v > -mg && hit->v < 1 + mg) {
                hit->u = std::clamp(hit->u, 0.f, 1.f); hit->v = std::clamp(hit->v, 0.f, 1.f);
                hit->on_screen = true; edge_ = true;
            } else edge_ = false;
        }
        if (!hit) edge_ = false;
        if (edge_ != edge_logged_) { edge_logged_ = edge_; log(edge_ ? "pointing past the screen edge: cursor held on the edge, clicks off" : "pointing back on the screen"); }

        HWND hwnd = game_hwnd();
        RECT rc{};
        GetClientRect(hwnd, &rc);
        const int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
        // UI layer: only the part of the UI target the game's client is drawn into counts as "on screen".
        votv::UiPixel upx;
        RECT prc{};
        if (hit && hit->on_screen && cw > 0 && ch > 0) {
            DpiScope dpi;
            GetClientRect(hwnd, &prc);
            if (!twod) {
                upx = votv::uv_to_ui_client(hit->u, hit->v, (int)ui_log_w_.load(), (int)ui_log_h_.load(), prc.right - prc.left, prc.bottom - prc.top, s_.ui_top_left);
                hit->on_screen = upx.inside;
            }
        }
        if (hit && hit->on_screen && cw > 0 && ch > 0) {
            smoother_.alpha = s_.smooth;
            smoother_.update(hit->u, hit->v);
            dot_u_ = smoother_.u; dot_v_ = smoother_.v; dot_visible_ = true;
            DpiScope dpi;
            auto px = votv::uv_to_pixel(smoother_.u, smoother_.v, prc.right - prc.left, prc.bottom - prc.top);
            if (!twod) {
                auto s = votv::uv_to_ui_client(smoother_.u, smoother_.v, (int)ui_log_w_.load(), (int)ui_log_h_.load(), prc.right - prc.left, prc.bottom - prc.top, s_.ui_top_left);
                px.x = s.x; px.y = s.y;
            }
            POINT pt{px.x, px.y};
            last_client_ = pt;
            ClientToScreen(hwnd, &pt);
            // Button held: the cursor stays where the click went down until the hand clearly moves (a drag), so the
            // trigger pull can't drag or miss the item.
            const bool held = button_down_ || rbutton_down_;
            if (held && !dragging_) {
                const double hold = s_.click_hold_pct / 100.0 * (prc.right - prc.left);
                const double dd = std::hypot((double)(pt.x - down_pt_.x), (double)(pt.y - down_pt_.y));
                if (dd > hold) { dragging_ = true; log("drag: hand moved %.0f px (more than %.0f) with the button held, cursor follows again", dd, hold); }
                else { pt = down_pt_; dot_u_ = down_u_; dot_v_ = down_v_; }
            }
            // Never fight the real mouse: if the OS cursor isn't where we last put it, someone moved the mouse.
            POINT cur{};
            GetCursorPos(&cur);
            const bool sent_before = last_pt_.x > -100000;
            if (!held && guard_.real_mouse_moved(sent_before, cur.x, cur.y, last_pt_.x, last_pt_.y, t, s_.mouse_pause_ms, s_.guard_px)) {
                if (t - mouse_log_t_ > 2000) { mouse_log_t_ = t; log("real mouse moved (cursor %ld,%ld, ours %ld,%ld): pausing %.0f ms", cur.x, cur.y, last_pt_.x, last_pt_.y, s_.mouse_pause_ms); }
            }
            if (!held && guard_.paused(t)) {
                last_pt_ = cur;
            } else if (votv::exceeds_deadzone(pt.x, pt.y, last_pt_.x, last_pt_.y, s_.deadzone_px)) {
                send_abs_move(pt);
                last_pt_ = pt;
            }
            if (s_.trace_hits && t - hit_log_t_ > 1000) {
                hit_log_t_ = t;
                auto gp = API::VR::get_grip_pose(idx);
                log("hit u %.3f v %.3f -> client %ld,%ld of %ldx%ld (dpi-aware; ui target %ux%u), screen %.2f x %.3f m at %.2f m (%s), %s, ray %.2f m, aim-grip (%.3f %.3f %.3f) m",
                    hit->u, hit->v, last_client_.x, last_client_.y, prc.right - prc.left, prc.bottom - prc.top, ui_log_w_.load(), ui_log_h_.load(),
                    screen->width, screen->height, -screen->center.z, s_.uevr_screen ? "uevr" : "model",
                    twod ? "2D screen" : ("UI layer " + ui_screen_).c_str(), hit->t,
                    ap.position.x - gp.position.x, ap.position.y - gp.position.y, ap.position.z - gp.position.z);
            }
        } else {
            dot_visible_ = false;
            if (s_.trace_hits && t - hit_log_t_ > 1000) {
                hit_log_t_ = t;
                const auto af = votv::forward_of(aq), hf = votv::forward_of(hq);
                const float dotp = std::clamp(af.x * hf.x + af.y * hf.y + af.z * hf.z, -1.f, 1.f);
                const double ang = std::acos(dotp) * 57.29578;
                if (hit) log("off screen: u %.3f v %.3f (hand aims %.0f deg from where the head looks, hand at %.2f %.2f %.2f m)", hit->u, hit->v, ang, origin.x, origin.y, origin.z);
                else log("no hit (pointing away; hand aims %.0f deg from where the head looks, hand at %.2f %.2f %.2f m)", ang, origin.x, origin.y, origin.z);
            }
        }

        // Trigger = left button (only starts a click while on the screen; a release always goes out).
        auto src = lh_ ? API::VR::get_left_joystick_source() : API::VR::get_right_joystick_source();
        float trig = API::VR::is_action_active(trigger_action_, src) ? 1.f : 0.f;
        trigger_.on = s_.trigger_on; trigger_.off = s_.trigger_off;
        int edge = trigger_.update(trig);
        if (s_.calibrate) {
            // Calibration (ptr_calibrate=1): no clicks; trigger records the screen corners in order
            // top-left, top-right, bottom-right, bottom-left, then the fitted screen is applied and saved.
            if (edge == 1) record_corner(head, hq, origin, votv::forward_of(aq));
            return;
        }
        if (edge == 1 && dot_visible_ && s_.click && !edge_) {
            begin_press(t, true, hwnd);
            UINT sent = send_mouse(MOUSEEVENTF_LEFTDOWN); button_down_ = true;
            log("click down at u %.3f v %.3f (target client %ld,%ld): %s", dot_u_.load(), dot_v_.load(),
                last_client_.x, last_client_.y, click_context(sent).c_str());
        } else if (edge == -1 && button_down_) {
            UINT sent = send_mouse(MOUSEEVENTF_LEFTUP); button_down_ = false;
            log("click up%s: %s", dragging_ ? " (after a drag)" : " (cursor held still)", click_context(sent).c_str());
        }

        // A (X when left-handed) = right button: the inventory uses RMB (ui_FreeLayoutInventory OnMouseButtonDown
        // dragRMB, clickOn/clickOff). votv_controls masks A while the pointer is active.
        if (rclick_action_ == 0) rclick_action_ = API::VR::get_action_handle(lh_ ? "/actions/default/in/AButtonLeft" : "/actions/default/in/AButtonRight");
        const bool a = rclick_action_ != 0 && API::VR::is_action_active(rclick_action_, src);
        if (a && !a_down_ && dot_visible_ && s_.click && !edge_) {
            begin_press(t, false, hwnd);
            UINT sent = send_mouse(MOUSEEVENTF_RIGHTDOWN); rbutton_down_ = true;
            log("right click down at client %ld,%ld: %s", last_client_.x, last_client_.y, click_context(sent).c_str());
        } else if (!a && rbutton_down_) {
            send_mouse(MOUSEEVENTF_RIGHTUP); rbutton_down_ = false;
            log("right click up");
        }
        a_down_ = a;

        // Stick up/down = wheel, repeating while held.
        auto axis = API::VR::get_joystick_axis(src);
        if (std::fabs(axis.y) >= s_.wheel_threshold) {
            if (t - wheel_t_ >= s_.wheel_repeat_ms) {
                wheel_t_ = t;
                send_mouse(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)(axis.y > 0 ? WHEEL_DELTA : -WHEEL_DELTA));
                log("wheel %s", axis.y > 0 ? "up" : "down");
            }
        } else {
            wheel_t_ = 0;
        }
    }

    // Dot into the game's backbuffer, which UEVR's 2D screen shows.
    void on_present() override {
        if (!g_active.load() || !dot_visible_) return;
        auto r = API::get()->param()->renderer;
        if (r == nullptr || r->renderer_type != UEVR_RENDERER_D3D11 || r->swapchain == nullptr) {
            if (!warned_renderer_) { warned_renderer_ = true; log("dot: not D3D11 or no swapchain, dot disabled"); }
            return;
        }
        auto sc = (IDXGISwapChain*)r->swapchain;
        ID3D11Texture2D* bb = nullptr;
        if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) || bb == nullptr) return;
        D3D11_TEXTURE2D_DESC desc{};
        bb->GetDesc(&desc);
        ID3D11Device* dev = nullptr;
        bb->GetDevice(&dev);
        if (dev != nullptr) {
            if (bb != rtv_tex_ || rtv_ == nullptr) {
                if (rtv_) { rtv_->Release(); rtv_ = nullptr; }
                if (FAILED(dev->CreateRenderTargetView(bb, nullptr, &rtv_))) rtv_ = nullptr;
                rtv_tex_ = bb;
                log("dot: backbuffer %ux%u fmt %d, rtv %s", desc.Width, desc.Height, (int)desc.Format, rtv_ ? "ok" : "FAILED");
            }
            ID3D11DeviceContext* ctx = nullptr;
            dev->GetImmediateContext(&ctx);
            if (ctx && rtv_ && s_.dot_desktop) draw_dot(ctx, rtv_, desc.Width, desc.Height, s_.dot_px);
            if (ctx) ctx->Release();
            dev->Release();
        }
        bb->Release();  // rtv_tex_ is only compared, never dereferenced
    }

    // Live session 2026-11-27 02:37: the backbuffer dot showed on the PC monitor only, not in the headset (UEVR's
    // 2D screen doesn't sample the final backbuffer). Second target: the texture UEVR hands plugins after it
    // renders its own framework layer, which is composited into the headset view. Which one reaches the headset
    // is logged once (sizes) and checked live; ptr_dot_desktop / ptr_dot_framework switch each target.
    void on_post_render_vr_framework_dx11(ID3D11DeviceContext* context, ID3D11Texture2D* texture, ID3D11RenderTargetView* rtv) override {
        if (!g_active.load() || !dot_visible_ || !s_.dot_framework || context == nullptr || texture == nullptr || rtv == nullptr) return;
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        if (!logged_framework_) {
            logged_framework_ = true;
            log("dot: framework texture %ux%u fmt %d (drawing there too)", desc.Width, desc.Height, (int)desc.Format);
        }
        draw_dot(context, rtv, desc.Width, desc.Height, std::max(4, (int)std::lround(s_.dot_px * desc.Width / 2560.0 * s_.dot_framework_scale)));
    }

    // Live 2026-11-27 02:39: neither the backbuffer dot (Present) nor the framework-texture dot reached the
    // headset; UEVR showed the framework texture as 2560x1440 BGRA but the 2D screen doesn't use it. UEVR's own
    // render targets are the next candidates: its UI target (where it redirects Slate, i.e. the game's menus)
    // and its scene target. Drawn right after Slate drew the window (render thread). Each is switchable
    // (ptr_dot_ui, ptr_dot_scene) and its size is logged once.
    void on_post_slate_draw_window(UEVR_FSlateRHIRendererHandle, UEVR_FViewportInfoHandle) override {
        log_ui_target();
        if (!g_active.load() || !dot_visible_) return;
        auto r = API::get()->param()->renderer;
        if (r == nullptr || r->renderer_type != UEVR_RENDERER_D3D11) return;
        if (s_.dot_ui) draw_into_uevr_rt(API::StereoHook::get_ui_render_target(), ui_rt_, "UI");
        if (s_.dot_scene && !ui_mode_) draw_into_uevr_rt(API::StereoHook::get_scene_render_target(), scene_rt_, "scene");
    }

    // HUD-shift evidence (2026-11-29): UEVR's UI target size vs the game window, logged whenever either changes,
    // also in stereo gameplay. Slate draws the window's size into the target's top-left.
    void log_ui_target() {
        auto rhi = API::StereoHook::get_ui_render_target();
        auto tex = rhi ? (ID3D11Texture2D*)rhi->get_native_resource() : nullptr;
        if (tex == nullptr) return;
        D3D11_TEXTURE2D_DESC d{};
        tex->GetDesc(&d);
        RECT rc{};
        if (HWND h = game_hwnd()) { DpiScope dpi; GetClientRect(h, &rc); }
        if (d.Width == ui_log_w_ && d.Height == ui_log_h_ && rc.right == ui_log_cw_ && rc.bottom == ui_log_ch_) return;
        ui_log_w_ = d.Width; ui_log_h_ = d.Height; ui_log_cw_ = rc.right; ui_log_ch_ = rc.bottom;
        log("ui target %ux%u, game client %ldx%ld%s", d.Width, d.Height, rc.right, rc.bottom,
            (rc.right > 0 && ((UINT)rc.right != d.Width || (UINT)rc.bottom != d.Height)) ? " (MISMATCH: UI drawn into the top-left part)" : "");
    }
    std::atomic<UINT> ui_log_w_{0}, ui_log_h_{0};
    LONG ui_log_cw_ = 0, ui_log_ch_ = 0;

    struct RtCache { void* tex = nullptr; ID3D11RenderTargetView* rtv = nullptr; bool logged = false; bool failed = false; };

    void draw_into_uevr_rt(API::FRHITexture2D* rhi, RtCache& c, const char* what) {
        if (rhi == nullptr) { if (!c.logged) { c.logged = true; log("dot: no UEVR %s render target", what); } return; }
        auto tex = (ID3D11Texture2D*)rhi->get_native_resource();
        if (tex == nullptr) return;
        if (tex != c.tex) {
            if (c.rtv) { c.rtv->Release(); c.rtv = nullptr; }
            c.tex = tex; c.failed = false;
            ID3D11Device* dev = nullptr;
            tex->GetDevice(&dev);
            if (dev) {
                // UEVR's targets are typeless (log: fmt 90 = B8G8R8A8_TYPELESS, "rtv FAILED"): give the view a typed format.
                D3D11_TEXTURE2D_DESC td{};
                tex->GetDesc(&td);
                D3D11_RENDER_TARGET_VIEW_DESC rd{};
                rd.ViewDimension = td.SampleDesc.Count > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
                rd.Format = td.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS ? DXGI_FORMAT_B8G8R8A8_UNORM
                          : td.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS ? DXGI_FORMAT_R8G8B8A8_UNORM
                          : td.Format == DXGI_FORMAT_R10G10B10A2_TYPELESS ? DXGI_FORMAT_R10G10B10A2_UNORM : td.Format;
                if (FAILED(dev->CreateRenderTargetView(tex, &rd, &c.rtv))) { c.rtv = nullptr; c.failed = true; }
                dev->Release();
            }
            D3D11_TEXTURE2D_DESC d{};
            tex->GetDesc(&d);
            log("dot: UEVR %s render target %ux%u fmt %d bind 0x%x, rtv %s", what, d.Width, d.Height, (int)d.Format, d.BindFlags,
                c.rtv ? "ok" : "FAILED");
        }
        if (c.rtv == nullptr) return;
        ID3D11Device* dev = nullptr;
        tex->GetDevice(&dev);
        if (!dev) return;
        ID3D11DeviceContext* ctx = nullptr;
        dev->GetImmediateContext(&ctx);
        if (ctx) {
            D3D11_TEXTURE2D_DESC d{};
            tex->GetDesc(&d);
            draw_dot(ctx, c.rtv, d.Width, d.Height, std::max(4, (int)std::lround(s_.dot_px * d.Width / 2560.0)));
            ctx->Release();
        }
        dev->Release();
    }

    void draw_dot(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, UINT w, UINT hgt, int px) {
        ID3D11DeviceContext1* ctx1 = nullptr;
        if (FAILED(ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&ctx1)) || ctx1 == nullptr) return;
        const LONG cx = (LONG)std::lround(dot_u_ * (w - 1)), cy = (LONG)std::lround(dot_v_ * (hgt - 1));
        const LONG h = std::max(2, px / 2);
        const float black[4] = {0, 0, 0, 1};
        const float col[4] = {s_.dot_r, s_.dot_g, s_.dot_b, 1};
        D3D11_RECT outer{cx - h - 2, cy - h - 2, cx + h + 2, cy + h + 2};
        D3D11_RECT inner{cx - h, cy - h, cx + h, cy + h};
        ctx1->ClearView(rtv, black, &outer, 1);
        ctx1->ClearView(rtv, col, &inner, 1);
        ctx1->Release();
    }

    void on_device_reset() override {
        if (rtv_) { rtv_->Release(); rtv_ = nullptr; }
        rtv_tex_ = nullptr;
        for (RtCache* c : {&ui_rt_, &scene_rt_}) { if (c->rtv) c->rtv->Release(); *c = RtCache{}; }
    }

private:
    HWND game_hwnd() {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        return pid == GetCurrentProcessId() ? fg : nullptr;
    }

    // Button press: remember where it went down (the cursor is held there). Left button: a press within the Windows
    // double-click time and ptr_click_snap of the previous left press goes down exactly on it, so Windows sends the
    // double click the inventory listens for (ui_FreeLayoutInventory / uicomp_FLI_itemSlot OnMouseButtonDoubleClick).
    void begin_press(double t, bool left, HWND hwnd) {
        POINT cur{};
        { DpiScope dpi; GetCursorPos(&cur); }
        dragging_ = false;
        down_u_ = dot_u_.load(); down_v_ = dot_v_.load();
        if (left) {
            RECT rc{};
            { DpiScope dpi; GetClientRect(hwnd, &rc); }
            const double snap = s_.click_snap_pct / 100.0 * (rc.right - rc.left);
            const double dd = std::hypot((double)(cur.x - last_down_pt_.x), (double)(cur.y - last_down_pt_.y));
            const double dt = t - last_down_t_;
            if (dt <= (double)GetDoubleClickTime() && dd <= snap) {
                cur = last_down_pt_;
                { DpiScope dpi; send_abs_move(cur); }
                last_pt_ = cur;
                down_u_ = last_down_u_; down_v_ = last_down_v_;
                dot_u_ = down_u_; dot_v_ = down_v_;
                log("double click: second press %.0f ms after the first, %.0f px away (limit %.0f): moved onto the first press", dt, dd, snap);
            }
            last_down_t_ = t; last_down_pt_ = cur; last_down_u_ = down_u_; last_down_v_ = down_v_;
        }
        down_pt_ = cur;
    }

    void release_all() {
        if (button_down_) { send_mouse(MOUSEEVENTF_LEFTUP); button_down_ = false; log("release: button up"); }
        if (rbutton_down_) { send_mouse(MOUSEEVENTF_RIGHTUP); rbutton_down_ = false; log("release: right button up"); }
        trigger_.down = false;
        dragging_ = false;
        dot_visible_ = false;
        last_pt_ = {-100000, -100000};
    }

    // Gameplay cursor screens (UEVR UI layer). Pause menu: ui_menu_C (mainGamemode.pause_mainMenu; ui_menu.txt shows it with
    // bShowMouseCursor = true + SetInputMode_UIOnlyEx, resume() hides it). ui_FreeLayoutInventory_C (player and container inventory) begin():
    // SetVisibility(Visible) + PlayerController.bShowMouseCursor = true + SetInputMode_UIOnlyEx; end(): Collapsed,
    // false, GameOnly. Active only when the cursor is shown AND one listed widget is Visible / (Self)HitTestInvisible,
    // so normal play (mouse drives the camera) never gets cursor moves. Returns the class short name or "".
    std::string find_ui_screen() {
        try {
            auto* pc = API::get()->get_player_controller(0);
            ui_cursor_ = pc != nullptr && pc->get_bool_property(L"bShowMouseCursor");
            if (!ui_cursor_) return "";
            std::wstringstream ss(std::wstring(s_.ui_classes.begin(), s_.ui_classes.end()));
            std::wstring path;
            while (std::getline(ss, path, L',')) {
                if (path.empty()) continue;
                auto* cls = API::get()->find_uobject<API::UClass>(L"WidgetBlueprintGeneratedClass " + path);
                if (cls == nullptr) continue;
                for (auto* w : cls->get_objects_matching(false)) {
                    if (w == nullptr || w->get_full_name().find(L"Default__") != std::wstring::npos) continue;
                    auto* vis = w->get_property_data<uint8_t>(L"Visibility");
                    if (vis != nullptr && (*vis == 0 || *vis == 3 || *vis == 4)) {
                        // In the viewport too: the main menu's ui_menu_C can outlive the menu world (still Visible, not
                        // on screen) and must not turn the pointer on at a computer (cursor shown there as well).
                        struct { bool ReturnValue; } inv{false};
                        w->call_function(L"IsInViewport", &inv);
                        if (!inv.ReturnValue) continue;
                        auto dot = path.rfind(L'.');
                        auto shortname = path.substr(dot == std::wstring::npos ? 0 : dot + 1);
                        return std::string(shortname.begin(), shortname.end());
                    }
                }
            }
        } catch (...) {}
        return "";
    }

    // While the bag moves the screen: re-read every tick without logging each change (bag_game.hpp logs its placement).
    void read_uevr_screen_quiet() {
        votv::ScreenModel m = uevr_m_;
        auto g = [](const char* k, float& v) { try { auto s = API::VR::get_mod_value<std::string>(k); if (!s.empty()) v = std::stof(s); } catch (...) {} };
        g("UI_Distance", m.distance);
        g("UI_Size", m.width);
        g("UI_X_Offset", m.offset_right);
        g("UI_Y_Offset", m.offset_up);
        bool follow = uevr_follow_;
        try { follow = API::VR::get_mod_value<bool>("UI_FollowView"); } catch (...) {}
        uevr_m_ = m;
        uevr_follow_ = follow;
    }

    // UEVR's UI quad parameters, re-read every second (changes in UEVR's menu apply live).
    void read_uevr_screen() {
        votv::ScreenModel m;
        auto g = [](const char* k, float& v) { try { auto s = API::VR::get_mod_value<std::string>(k); if (!s.empty()) v = std::stof(s); } catch (...) {} };
        g("UI_Distance", m.distance);
        g("UI_Size", m.width);
        g("UI_X_Offset", m.offset_right);
        g("UI_Y_Offset", m.offset_up);
        const auto uw = API::VR::get_ui_width(), uh = API::VR::get_ui_height();
        if (uw > 0 && uh > 0) m.aspect = (float)uw / (float)uh;
        bool follow = false;
        try { follow = API::VR::get_mod_value<bool>("UI_FollowView"); } catch (...) {}
        if (m.distance != uevr_m_.distance || m.width != uevr_m_.width || m.aspect != uevr_m_.aspect ||
            m.offset_right != uevr_m_.offset_right || m.offset_up != uevr_m_.offset_up || follow != uevr_follow_ || !uevr_logged_)
            log("uevr screen: UI_Distance %.2f UI_Size %.2f (height %.3f, ui %ux%u) UI_X_Offset %.2f UI_Y_Offset %.2f UI_FollowView %d",
                m.distance, m.width, m.width / m.aspect, uw, uh, m.offset_right, m.offset_up, (int)follow);
        uevr_logged_ = true;
        uevr_m_ = m;
        uevr_follow_ = follow;
    }

    void record_corner(votv::Vec3 head, votv::Quat hq, votv::Vec3 origin, votv::Vec3 dir) {
        static const char* names[4] = {"top-left", "top-right", "bottom-right", "bottom-left"};
        auto l = votv::ray_on_plane_local(head, hq, origin, dir, s_.screen.distance);
        if (!l.ok) { log("calibration: corner %s not recorded (ray doesn't reach the plane in front); try again", names[calib_n_]); return; }
        calib_[calib_n_] = l;
        log("calibration: corner %d of 4 (%s) at x %.3f y %.3f m%s", calib_n_ + 1, names[calib_n_], l.x, l.y,
            calib_n_ < 3 ? (std::string("; next: ") + names[calib_n_ + 1]).c_str() : "");
        if (++calib_n_ < 4) return;
        calib_n_ = 0;
        auto m = votv::fit_screen(calib_, s_.screen.distance);
        if (m.width < 0.2f || m.width > 10.f || m.aspect < 0.5f || m.aspect > 4.f) {
            log("calibration: fit rejected (width %.2f m, aspect %.2f); corners again from top-left", m.width, m.aspect);
            return;
        }
        s_.screen = m;
        s_.calibrate = false;
        log("calibration: fitted width %.3f m aspect %.3f right %.3f up %.3f at %.2f m; applied, clicking %s",
            m.width, m.aspect, m.offset_right, m.offset_up, m.distance, s_.click ? "on" : "off");
        save_screen(m);
    }

    // Rewrite votv_pointer.txt with the fitted screen and ptr_calibrate=0, keeping other lines.
    void save_screen(const votv::ScreenModel& m) {
        auto p = dir_ / "scripts" / "votv_pointer.txt";
        std::ifstream in(p);
        std::stringstream out;
        std::string line;
        static const char* keys[] = {"ptr_screen_distance_m", "ptr_screen_width_m", "ptr_screen_aspect", "ptr_screen_offset_right_m",
                                     "ptr_screen_offset_up_m", "ptr_calibrate", "ptr_screen_uevr"};
        while (std::getline(in, line)) {
            bool drop = false;
            for (auto k : keys) if (line.rfind(k, 0) == 0) drop = true;
            if (!drop) out << line << "\n";
        }
        in.close();
        char buf[512];
        snprintf(buf, sizeof(buf), "ptr_screen_distance_m=%.3f\nptr_screen_width_m=%.3f\nptr_screen_aspect=%.4f\nptr_screen_offset_right_m=%.3f\nptr_screen_offset_up_m=%.3f\nptr_calibrate=0\nptr_screen_uevr=0\n",
                 m.distance, m.width, m.aspect, m.offset_right, m.offset_up);
        out << "# calibrated " << buf;
        std::ofstream o(p, std::ios::trunc);
        o << out.str();
        o.close();
        std::error_code ec;
        settings_mtime_ = fs::last_write_time(p, ec);  // don't reload our own write as a change
        log("calibration: saved to %s", p.string().c_str());
    }

    void load_settings(bool first) {
        auto p = dir_ / "scripts" / "votv_pointer.txt";
        std::error_code ec;
        auto mt = fs::last_write_time(p, ec);
        auto cp = dir_ / "scripts" / "votv_controls.txt";
        auto mt2 = fs::last_write_time(cp, ec);
        auto up = dir_ / "votv_controls_user.txt";   // the VR menu's values (win over the shipped file)
        auto mt3 = fs::last_write_time(up, ec);
        if (ec) mt3 = {};
        if (!first && mt == settings_mtime_ && mt2 == controls_mtime_ && mt3 == user_mtime_) return;
        settings_mtime_ = mt; controls_mtime_ = mt2; user_mtime_ = mt3;
        Settings n;
        auto kv = parse_kv(p);
        auto f = [&](const char* k, float& v) { auto it = kv.find(k); if (it != kv.end()) try { v = std::stof(it->second); } catch (...) {} };
        auto d = [&](const char* k, double& v) { auto it = kv.find(k); if (it != kv.end()) try { v = std::stod(it->second); } catch (...) {} };
        auto i = [&](const char* k, int& v) { auto it = kv.find(k); if (it != kv.end()) try { v = std::stoi(it->second); } catch (...) {} };
        auto b = [&](const char* k, bool& v) { auto it = kv.find(k); if (it != kv.end()) v = it->second == "1" || it->second == "true"; };
        b("ptr_enabled", n.enabled);
        f("ptr_screen_distance_m", n.screen.distance);
        f("ptr_screen_width_m", n.screen.width);
        f("ptr_screen_aspect", n.screen.aspect);
        f("ptr_screen_offset_up_m", n.screen.offset_up);
        f("ptr_screen_offset_right_m", n.screen.offset_right);
        f("ptr_trigger_on", n.trigger_on);
        f("ptr_trigger_off", n.trigger_off);
        f("ptr_wheel_threshold", n.wheel_threshold);
        d("ptr_wheel_repeat_ms", n.wheel_repeat_ms);
        i("ptr_dot_px", n.dot_px);
        b("ptr_trace_hits", n.trace_hits);
        b("ptr_dot_desktop", n.dot_desktop);
        b("ptr_calibrate", n.calibrate);
        b("ptr_dot_ui", n.dot_ui);
        b("ptr_dot_umg", n.dot_umg);
        b("ptr_dot_scene", n.dot_scene);
        b("ptr_click", n.click);
        b("ptr_dot_framework", n.dot_framework);
        b("ptr_screen_follow_yaw", n.follow_yaw);
        b("ptr_screen_uevr", n.uevr_screen);
        f("ptr_offset_x", n.off_x);
        f("ptr_offset_y", n.off_y);
        f("ptr_scale", n.scale);
        b("ptr_ui_screens", n.ui_screens);
        b("ptr_ui_top_left", n.ui_top_left);
        if (auto it = kv.find("ptr_ui_classes"); it != kv.end() && !it->second.empty()) n.ui_classes = it->second;
        rclick_action_ = 0;  // re-resolve for the hand in use
        if (n.calibrate) n.uevr_screen = false;  // calibration fits (and then uses) the ptr_screen_* model
        f("ptr_smooth", n.smooth);
        i("ptr_deadzone_px", n.deadzone_px);
        d("ptr_mouse_pause_ms", n.mouse_pause_ms);
        f("ptr_edge_margin", n.edge_margin);
        i("ptr_guard_px", n.guard_px);
        f("ptr_dot_framework_scale", n.dot_framework_scale);
        auto ckv = parse_kv(cp);
        auto lh = ckv.find("ctl_left_handed");
        n.left_handed = lh != ckv.end() && (lh->second == "1" || lh->second == "true");
        for (auto& [k, v] : parse_kv(up)) if (k.rfind("ptr_menu_cursor_", 0) == 0 || k.rfind("ptr_game_cursor_", 0) == 0 || k.rfind("ptr_click_", 0) == 0) ckv[k] = v;
        auto cf = [&](const char* k, float& v) { auto it = ckv.find(k); if (it != ckv.end()) try { v = std::stof(it->second); } catch (...) {} };
        cf("ptr_menu_cursor_x", n.menu_cur_x); cf("ptr_menu_cursor_y", n.menu_cur_y);
        cf("ptr_game_cursor_x", n.game_cur_x); cf("ptr_game_cursor_y", n.game_cur_y);
        cf("ptr_click_hold", n.click_hold_pct); cf("ptr_click_snap", n.click_snap_pct);
        if (n.calibrate && !s_.calibrate) { calib_n_ = 0; log("calibration: started; point at the screen's top-left corner and pull the trigger"); }
        s_ = n;
        log("settings: cursor offset main menu %+.1f%% right %+.1f%% up, pause menu/inventory %+.1f%% right %+.1f%% up (VR menu, votv_controls_user.txt)",
            n.menu_cur_x, n.menu_cur_y, n.game_cur_x, n.game_cur_y);
        log("settings: click hold %.1f%% of the screen width, double-click snap %.1f%% (VR menu), edge margin %.2f, real-mouse threshold %d px, Windows double-click time %u ms",
            n.click_hold_pct, n.click_snap_pct, n.edge_margin, n.guard_px, GetDoubleClickTime());
        log("settings: uevr_screen=%d trim %.3f,%.3f x%.3f enabled=%d calibrate=%d click=%d distance=%.2f width=%.2f aspect=%.3f up=%.2f right=%.2f dot=%d left_handed=%d (%s)",
            (int)n.uevr_screen, n.off_x, n.off_y, n.scale, (int)n.enabled, (int)n.calibrate, (int)n.click, n.screen.distance, n.screen.width, n.screen.aspect, n.screen.offset_up, n.screen.offset_right,
            n.dot_px, (int)n.left_handed, kv.empty() ? "defaults, no votv_pointer.txt" : "votv_pointer.txt");
    }

    void log(const char* fmt, ...) {
        char buf[1024];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        SYSTEMTIME st;
        GetLocalTime(&st);
        char line[1100];
        snprintf(line, sizeof(line), "[%02d:%02d:%02d.%03d] %s", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf);
        if (trace_) { trace_ << line << "\n"; trace_.flush(); }
        API::get()->log_info("[votv_pointer] %s", buf);
    }

    fs::path dir_;
    std::ofstream trace_;
    Settings s_;
    fs::file_time_type settings_mtime_{}, controls_mtime_{}, user_mtime_{};
    double settings_t_ = 0, hit_log_t_ = 0, wheel_t_ = 0;
    UEVR_ActionHandle trigger_action_{};
    votv::Hysteresis trigger_;
    bool button_down_ = false, rbutton_down_ = false, a_down_ = false;
    UEVR_ActionHandle rclick_action_{};
    int bag_logged_ = -1;
    bool lh_ = false;   // the laser hand this tick is the left one (ctl_left_handed, or the bag in the right hand)
    std::string ui_screen_, last_why_;
    bool ui_cursor_ = false;
    double ui_check_t_ = 0;
    std::atomic<bool> ui_mode_{false};
    POINT last_pt_{-100000, -100000};
    POINT last_client_{0, 0};
    votv::Vec3 pin_head_{};
    votv::Quat pin_rot_{};
    votv::ScreenModel uevr_m_;
    bool uevr_follow_ = false, uevr_logged_ = false;
    votv::Smoother smoother_;
    votv::MouseGuard guard_;
    bool edge_ = false, edge_logged_ = false, dragging_ = false;
    POINT down_pt_{-100000, -100000}, last_down_pt_{-100000, -100000};
    float down_u_ = 0.5f, down_v_ = 0.5f, last_down_u_ = 0.5f, last_down_v_ = 0.5f;
    double last_down_t_ = -1e300;
    double mouse_log_t_ = 0;
    std::atomic<bool> dot_visible_{false};
    std::atomic<float> dot_u_{0.5f}, dot_v_{0.5f};
    bool warned_renderer_ = false;
    bool logged_framework_ = false;
    RtCache ui_rt_, scene_rt_;
    votv::Local2 calib_[4];
    int calib_n_ = 0;
    ID3D11RenderTargetView* rtv_ = nullptr;
    ID3D11Texture2D* rtv_tex_ = nullptr;
};

VotvPointer g_plugin{};

}  // namespace
