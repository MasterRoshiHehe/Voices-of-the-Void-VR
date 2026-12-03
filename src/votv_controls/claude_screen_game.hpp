// VOTV VR: Claude on an in-game computer screen, the game side (UEVR calls). Pure math: claude_screen.hpp. Window
// capture and real mouse: claude_capture.hpp. Design and test steps: docs/CLAUDE-SCREEN.md.
//
// Open: point the right hand at a screen and click the right stick. The laser's line trace (Visibility, as the game's
// own look ray) finds the actor; of its StaticMesh/Widget components, the ones named like a screen (dumps:
// analogDScreenTest screen_play/_download/_coords/_comp, laptop "screen" WidgetComponent) are tested against the laser
// and the face it enters becomes the picture. The picture is the menu panel's recipe (menu_panel.hpp): a
// ProceduralMeshComponent quad with a Widget3DPassThrough_Opaque material instance showing a render target. The Claude
// window's pixels go straight into that render target's D3D11 texture on the render thread (on_present ->
// UpdateSubresource), found through UTexture::Resource -> FTexture::TextureRHI (matched against the vtable of UEVR's
// own UI render target, so a wrong guess is never called). Nothing of the game's own screen is changed.
// Use: the laser moves the real mouse in the Claude window once Claude has the front (first trigger pull on the picture
// brings it there); trigger = left click, right stick = scroll. While Claude has the front, the game gets no controller
// keys (the mod's own focus check) and your real keyboard types into Claude. Trigger off the picture, or the left
// stick, gives the front back to the game. Stick click on the picture, or walking away, closes it.
#pragma once
#include <d3d11.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "claude_capture.hpp"
#include "claude_screen.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "uevr/API.hpp"

namespace claudescr {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;

struct Settings {
    bool on = true;            // claude_on
    int px = 1280;             // claude_px: picture width in pixels (the Claude window is sized to it)
    int fps = 15;              // claude_fps
    float reach = 300;         // claude_reach: laser reach (cm)
    bool beam = true;          // claude_beam: laser visible on the picture
    float scroll = 10;         // claude_scroll: wheel notches per second at full stick
    float close_dist = 300;    // claude_close_cm: walking this far from the screen closes it
    bool any_surface = false;  // claude_any: also open on things not named like a screen
    Adjust adj;                // claude_fwd/right/up/tilt/rot/spin/w/h
};

// ---- render thread side: SEH-guarded reads (no C++ objects in these functions) ----
inline bool read_ptr(const void* at, void*& out) {
    __try { out = *(void* const*)at; return true; } __except (1) { out = nullptr; return false; }
}
inline void* native_of(API::FRHITexture2D* rhi) {
    __try { return rhi->get_native_resource(); } __except (1) { return nullptr; }
}
inline bool tex_size(ID3D11Texture2D* t, UINT& w, UINT& h, int& fmt) {
    __try { D3D11_TEXTURE2D_DESC d{}; t->GetDesc(&d); w = d.Width; h = d.Height; fmt = (int)d.Format; return true; } __except (1) { return false; }
}

// UTexture::Resource (FTextureResource*) -> FTexture::TextureRHI (FRHITexture2D*) -> ID3D11Texture2D. Offsets are found by
// scanning, and only a pointer whose vtable equals the reference RHI texture's (UEVR's UI or scene target, the engine's
// own D3D11 texture class) is ever called. res_off / rhi_off report where it was found.
inline ID3D11Texture2D* find_native(void* rt, int w, int h, void* ref_vt, int& res_off, int& rhi_off, int& fmt) {
    res_off = rhi_off = -1;
    if (rt == nullptr || ref_vt == nullptr) return nullptr;
    for (int ro = 0x80; ro <= 0x140; ro += 8) {
        void* res = nullptr;
        if (!read_ptr((uint8_t*)rt + ro, res) || res == nullptr || ((uintptr_t)res & 7) != 0) continue;
        for (int o = 0x08; o <= 0x80; o += 8) {
            void* rhi = nullptr; void* vt = nullptr;
            if (!read_ptr((uint8_t*)res + o, rhi) || rhi == nullptr || ((uintptr_t)rhi & 7) != 0) continue;
            if (!read_ptr(rhi, vt) || vt != ref_vt) continue;
            auto* tex = (ID3D11Texture2D*)native_of((API::FRHITexture2D*)rhi);
            UINT tw = 0, th = 0;
            if (tex != nullptr && tex_size(tex, tw, th, fmt) && (int)tw == w && (int)th == h) { res_off = ro; rhi_off = o; return tex; }
        }
    }
    return nullptr;
}

class Screen {
public:
    Settings s;
    std::function<void(const std::string&)> event;

    bool open() const { return open_; }
    // Claude has the front: the mod's focus check keeps controller keys from the game (they would type into Claude).
    bool claude_front() const { return open_ && cap_.foreground(); }

    // Game thread, every tick, before the mod's focus check. Clears what it used from p so the key mapper never sees it.
    void tick(votv::PadState& p, double t, bool blocked) {
        drain();
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (!s.on || pawn == nullptr) { if (open_) close(!s.on ? "turned off in the menu" : "no player"); return; }
        if (!ensure(pawn)) { if (t - err_t_ > 10000) { err_t_ = t; say("claude screen: can't build the picture: " + err_); } return; }
        read_hand(p);
        V3 lp{}, ld{};
        const bool have_ray = laser(lp, ld);
        float u = 0, v = 0, dist = 0;
        V3 w{};
        const bool on_pic = open_ && have_ray && worldui::hit(frame_, lp, ld, s.reach, u, v, w, dist, 0.f);
        const bool near_pic = open_ && have_ray && worldui::hit(frame_, lp, ld, s.reach, u, v, w, dist, 0.15f);

        // right stick click: on the picture = close; anywhere else = open on the screen the laser points at
        if (click_ && !click_was_ && !blocked) {
            if (near_pic) { close("stick click on the picture"); click_mask_ = true; }
            else if (have_ray && pick(pawn, lp, ld)) click_mask_ = true;
        }
        click_was_ = click_;
        if (click_mask_) { p.buttons &= ~votv::PAD_RTHUMB; if (!click_) click_mask_ = false; }
        if (!open_) { show_beam(false, 0); return; }

        // walked away
        V3 pl{};
        if (vcall(pawn, L"K2_GetActorLocation", pl)) {
            const V3 d = pl - frame_.c;
            if (std::sqrt(d.x * d.x + d.y * d.y) > s.close_dist) { close("walked away"); return; }
        }
        show_beam(s.beam && near_pic, dist);
        const bool front = cap_.foreground();
        if (front != front_was_) {
            front_was_ = front;
            cap_.clip(front);   // the game's own cursor lock must not keep the real mouse out of Claude
            say(front ? "claude screen: Claude has the front: your keyboard types into it, controllers don't reach the game"
                      : "claude screen: the game has the front again");
        }
        // trigger: on the picture = bring Claude to the front and click there; off it while Claude has the front = back to the game
        if (trig_ && !trig_was_) {
            if (on_pic) {
                std::string how;
                if (!front) { const bool ok = claudecap::Capture::to_front(cap_.window(), how); say(std::string("claude screen: trigger on the picture, Claude to the front: ") + (ok ? "ok (" : "FAILED (") + how + ")"); }
                cap_.point(u, v);
                say("claude screen: click on the picture at " + cap_.where(u, v));
                down_ = claudecap::Capture::button(true, true);
            } else if (front) give_back("trigger off the picture");
        }
        if (!trig_ && trig_was_ && down_) { claudecap::Capture::button(true, false); down_ = false; }
        trig_was_ = trig_;
        if (front && (on_pic || down_)) cap_.point(u, v);
        // stick up/down on the picture = scroll (only while Claude has the front: the wheel goes to the front window)
        const double dt = last_t_ > 0 ? std::clamp(t - last_t_, 0.0, 100.0) / 1000.0 : 0.0;
        last_t_ = t;
        if (front && on_pic && std::fabs(stick_y_) > 0.25f) {
            wheel_acc_ += stick_y_ * s.scroll * 120.f * (float)dt;
            const int n = (int)wheel_acc_;
            if (n != 0) { claudecap::Capture::wheel(n); wheel_acc_ -= n; }
        } else wheel_acc_ = 0;
        // (build 1 gave the front back on any left stick push; run 2026-12-02 18:00:32 lost it 0.9 s after the trigger
        // that way, before anything could be clicked or typed. Now only the trigger off the picture or closing does.)
        // keep the game from seeing the hand on the picture
        if (near_pic || down_) { p.rt = 0; p.rx = 0; p.ry = 0; p.buttons &= ~votv::PAD_RTHUMB; }
        // picture size follows the menu values
        int pw = 0, ph = 0;
        picture_size(frame_, s.px, pw, ph);
        if (pw != pic_w_ || ph != pic_h_ || std::fabs(frame_.w - placed_w_) > 0.05f || std::fabs(frame_.h - placed_h_) > 0.05f) place();
        cap_.start(pic_w_, pic_h_, s.fps);
    }

    // Menu values changed: re-place an open picture.
    void settings_changed() { if (open_) { frame_ = adjusted(face_, s.adj); place(); } }

    void close(const std::string& why) {
        if (!open_) return;
        open_ = false;
        const bool front = cap_.foreground();
        if (down_) { claudecap::Capture::button(true, false); down_ = false; }
        cap_.clip(false);
        cap_.stop();
        if (front) give_back("closing");
        vis(quad_, false);
        show_beam(false, 0);
        rt_render_.store(nullptr);
        say("claude screen: closed (" + why + ")");
        drain();
    }

    // Render thread (UEVR on_present): newest picture into the render target's texture.
    void on_present() {
        void* rt = rt_render_.load();
        if (rt == nullptr) return;
        auto r = API::get()->param()->renderer;
        if (r == nullptr || r->renderer_type != UEVR_RENDERER_D3D11 || r->device == nullptr) return;
        const int w = rt_w_.load(), h = rt_h_.load();
        if (rt != tex_for_) {
            tex_for_ = rt; tex_ = nullptr; tries_ = 0;
        }
        if (tex_ == nullptr) {
            if (tries_ > 600) return;
            ++tries_;
            void* ref_vt = nullptr;
            API::FRHITexture2D* ref = API::StereoHook::get_ui_render_target();
            if (ref == nullptr) ref = API::StereoHook::get_scene_render_target();
            if (ref != nullptr) read_ptr(ref, ref_vt);
            int ro = -1, ho = -1, fmt = 0;
            tex_ = find_native(rt, w, h, ref_vt, ro, ho, fmt);
            if (tex_ != nullptr) { found_ro_ = ro; found_ho_ = ho; found_fmt_ = fmt; found_.store(true); }
            else if (tries_ == 600) failed_.store(true);
            if (tex_ == nullptr) return;
        }
        auto* dev = (ID3D11Device*)r->device;
        ID3D11DeviceContext* ctx = nullptr;
        dev->GetImmediateContext(&ctx);
        if (ctx == nullptr) return;
        cap_.with_frame(seq_, [&](const uint32_t* px, int fw, int fh) {
            if (fw == w && fh == h) { ctx->UpdateSubresource(tex_, 0, nullptr, px, (UINT)fw * 4, 0); ++uploads_; }
        });
        ctx->Release();
    }

private:
    claudecap::Capture cap_;
    API::UObject *owner_ = nullptr, *quad_ = nullptr, *rt_ = nullptr, *mid_ = nullptr, *beam_ = nullptr, *beam_rt_ = nullptr, *beam_mid_ = nullptr;
    std::string err_;
    double err_t_ = 0, last_t_ = 0;
    bool open_ = false, front_was_ = false, down_ = false;
    bool click_ = false, click_was_ = false, click_mask_ = false, trig_ = false, trig_was_ = false;
    float stick_y_ = 0, lstick_x_ = 0, lstick_y_ = 0, wheel_acc_ = 0;
    Frame face_{}, frame_{};
    float placed_w_ = 0, placed_h_ = 0, beam_len_ = 0;
    int pic_w_ = 0, pic_h_ = 0;
    UEVR_ActionHandle a_trig_{}, a_click_{};
    // render thread
    std::atomic<void*> rt_render_{nullptr};
    std::atomic<int> rt_w_{0}, rt_h_{0};
    void* tex_for_ = nullptr;
    ID3D11Texture2D* tex_ = nullptr;
    int tries_ = 0, found_ro_ = -1, found_ho_ = -1, found_fmt_ = 0;
    uint64_t seq_ = 0;
    std::atomic<uint64_t> uploads_{0};
    std::atomic<bool> found_{false}, failed_{false};
    uint64_t uploads_logged_ = 0;
    double up_log_t_ = 0;

    void say(const std::string& m) { if (event) event(m); }
    void drain() {
        std::vector<std::string> m;
        cap_.drain(m);
        for (auto& x : m) say(x);
        if (found_.exchange(false)) {
            char b[200];
            snprintf(b, sizeof b, "claude screen: picture texture found (UTexture+0x%X -> +0x%X, %dx%d, DXGI format %d), uploading pictures", found_ro_, found_ho_, rt_w_.load(), rt_h_.load(), found_fmt_);
            say(b);
        }
        if (failed_.exchange(false)) say("claude screen: the picture texture was NOT found (no RHI texture with the engine's texture vtable behind the render target): the screen stays dark");
    }

    template <class T> static bool vcall(API::UObject* o, const wchar_t* fn, T& out) { Call c(o, fn); return c.run() && c.get(L"ReturnValue", out); }

    // Right hand from UEVR's actions (they work while another window has the front, unlike the game's XInput poll).
    void read_hand(const votv::PadState& p) {
        if (a_trig_ == 0) a_trig_ = API::VR::get_action_handle("/actions/default/in/Trigger");
        if (a_click_ == 0) a_click_ = API::VR::get_action_handle("/actions/default/in/JoystickClick");
        const auto rs = API::VR::get_right_joystick_source(), ls = API::VR::get_left_joystick_source();
        trig_ = (a_trig_ != 0 && API::VR::is_action_active(a_trig_, rs)) || p.rt > 0.6f;
        click_ = (a_click_ != 0 && API::VR::is_action_active(a_click_, rs)) || (p.buttons & votv::PAD_RTHUMB) != 0;
        const auto ra = API::VR::get_joystick_axis(rs), la = API::VR::get_joystick_axis(ls);
        stick_y_ = std::fabs(ra.y) > std::fabs(p.ry) ? ra.y : p.ry;
        lstick_x_ = la.x; lstick_y_ = la.y;
    }

    bool laser(V3& p, V3& d) {
        if (!alive(beam_)) return false;
        if (!vcall(beam_, L"K2_GetComponentLocation", p) || !vcall(beam_, L"GetForwardVector", d)) return false;
        return d.len() > 0.5f;
    }

    void give_back(const std::string& why) {
        HWND g = game_window();
        std::string how;
        const bool ok = claudecap::Capture::to_front(g, how);
        say("claude screen: front back to the game (" + why + "): " + (ok ? "ok (" : "FAILED (") + how + ")");
    }
    static HWND game_window() {
        struct C { DWORD pid; HWND h; } c{GetCurrentProcessId(), nullptr};
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            auto* c = (C*)lp; DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            if (pid != c->pid || !IsWindowVisible(h) || GetWindow(h, GW_OWNER) != nullptr) return TRUE;
            wchar_t cls[64]{}; GetClassNameW(h, cls, 63);
            if (wcscmp(cls, L"UnrealWindow") == 0) { c->h = h; return FALSE; }
            if (c->h == nullptr) c->h = h;
            return TRUE;
        }, (LPARAM)&c);
        return c.h;
    }

    // ---- picking the screen ----
    bool pick(API::UObject* pawn, V3 p, V3 d) {
        static API::UObject* ksl = nullptr; static API::UObject* gps = nullptr;
        if (!ksl) if (auto* c = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetSystemLibrary")) ksl = c->get_class_default_object();
        if (!gps) if (auto* c = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics")) gps = c->get_class_default_object();
        if (!ksl || !gps) return false;
        Call c(ksl, L"LineTraceSingle");
        API::UObject* ign[1] = {pawn};
        handmesh::TArr<API::UObject*> ia{ign, 1, 1};
        const V3 end = p + d * s.reach;
        uint8_t chan = 0; bool f = false, tr = true; uint8_t dbg = 0;
        if (!(c.set(L"WorldContextObject", pawn) && c.set(L"Start", p) && c.set(L"End", end) && c.set(L"TraceChannel", chan) && c.set(L"bTraceComplex", f)
              && c.set(L"ActorsToIgnore", ia) && c.set(L"bIgnoreSelf", tr))) return false;
        c.set(L"DrawDebugType", dbg);
        if (!c.run()) return false;
        bool hit = false;
        std::array<uint8_t, 0x88> hr{};
        if (!c.get(L"ReturnValue", hit) || !hit || !c.get(L"OutHit", hr)) { say("claude screen: stick click, the laser hits nothing within reach: passed to the game"); return false; }
        Call bh(gps, L"BreakHitResult");
        API::UObject *actor = nullptr, *hcomp = nullptr;
        V3 hloc{};
        if (!bh.set(L"Hit", hr) || !bh.run()) return false;
        bh.get(L"HitActor", actor); bh.get(L"HitComponent", hcomp); bh.get(L"Location", hloc);
        if (!alive(actor)) return false;
        const std::string an = name_of(actor), hn = alive(hcomp) ? name_of(hcomp) : "?";
        // the actor's mesh and widget components
        static API::UClass *prim = nullptr, *wcls = nullptr, *smc = nullptr;
        if (!prim) prim = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.PrimitiveComponent");
        if (!wcls) wcls = API::get()->find_uobject<API::UClass>(L"Class /Script/UMG.WidgetComponent");
        if (!smc) smc = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.StaticMeshComponent");
        std::vector<API::UObject*> comps;
        {   Call g(actor, L"K2_GetComponentsByClass");
            if (g.set(L"ComponentClass", (API::UObject*)prim) && g.run()) {
                handmesh::TArr<API::UObject*> arr{nullptr, 0, 0};
                if (g.get(L"ReturnValue", arr) && arr.data) for (int i = 0; i < arr.num; ++i) if (alive(arr.data[i])) comps.push_back(arr.data[i]);
            }
        }
        API::UObject* best = nullptr; FaceHit bh_{}; Box bb{}; std::string bn; float hit_t = (hloc - p).len();
        std::string seen;
        for (auto* comp : comps) {
            const bool widget = wcls && comp->is_a(wcls);
            if (!widget && !(smc && comp->is_a(smc))) continue;
            const std::string n = name_of(comp);
            const bool named = screen_name(n, widget);
            if (!named && !(s.any_surface && comp == hcomp)) continue;
            Box b{};
            if (!box_of(comp, b)) continue;
            const FaceHit h = ray_box(b, p, d, s.reach);
            char x[96]; snprintf(x, sizeof x, "%s%s %s", seen.empty() ? "" : ", ", n.c_str(), h.ok ? std::to_string((int)h.t).append(" cm").c_str() : "missed");
            seen += x;
            if (!h.ok) continue;
            if (best == nullptr || h.t < bh_.t) { best = comp; bh_ = h; bb = b; bn = n; }
        }
        if (best == nullptr) {
            say("claude screen: stick click, no screen on " + an + " (laser hit " + hn + " at " + std::to_string((int)hit_t) + " cm; screen parts: " + (seen.empty() ? "none" : seen) + "): passed to the game");
            return false;
        }
        face_ = face_frame(bb, bh_, d);
        frame_ = adjusted(face_, s.adj);
        char m[400];
        snprintf(m, sizeof m, "claude screen: opening on %s of %s (laser hit %s at %.0f cm, face %c%c at %.0f cm, face %.1f x %.1f cm, picture %.1f x %.1f cm; screen parts: %s)",
                 bn.c_str(), an.c_str(), hn.c_str(), hit_t, bh_.sign > 0 ? '+' : '-', "XYZ"[bh_.axis], bh_.t, face_.w, face_.h, frame_.w, frame_.h, seen.c_str());
        say(m);
        open_ = true; front_was_ = false;
        place();
        vis(quad_, true);
        return true;
    }
    static std::string name_of(API::UObject* o) {
        std::wstring w = o->get_fname()->to_string();
        std::string s; for (wchar_t ch : w) s.push_back(ch < 128 ? (char)ch : '?');
        return s;
    }
    bool box_of(API::UObject* comp, Box& b) {
        Call c(comp, L"GetLocalBounds");
        if (!c.run() || !c.get(L"Min", b.mn) || !c.get(L"Max", b.mx)) return false;
        return vcall(comp, L"K2_GetComponentLocation", b.loc) && vcall(comp, L"K2_GetComponentRotation", b.rot) && vcall(comp, L"K2_GetComponentScale", b.scale);
    }

    // ---- the picture ----
    void place() {
        picture_size(frame_, s.px, pic_w_, pic_h_);
        if (rt_w_.load() != pic_w_ || rt_h_.load() != pic_h_ || !alive(rt_)) make_rt();
        build_quad(frame_.w, frame_.h);
        placed_w_ = frame_.w; placed_h_ = frame_.h;
        struct Rot { float pitch, yaw, roll; };
        Call c(quad_, L"K2_SetWorldLocationAndRotation");
        c.set(L"NewLocation", frame_.c); c.set(L"NewRotation", Rot{frame_.pitch, frame_.yaw, frame_.roll}); c.set(L"bTeleport", true);
        c.run();
        char m[200];
        snprintf(m, sizeof m, "claude screen: picture %.1f x %.1f cm at %.0f %.0f %.0f, %dx%d pixels at %d pictures a second", frame_.w, frame_.h, frame_.c.x, frame_.c.y, frame_.c.z, pic_w_, pic_h_, s.fps);
        say(m);
    }
    bool fail(const std::string& w) { err_ = w; return false; }
    static API::UObject* cdo(const wchar_t* n) { auto* c = API::get()->find_uobject<API::UClass>(n); return c ? c->get_class_default_object() : nullptr; }
    struct LC { float r, g, b, a; };
    struct V2 { float x, y; };

    bool ensure(API::UObject* pawn) {
        if (pawn == owner_ && alive(quad_) && alive(mid_) && alive(beam_)) return true;
        if (open_) { open_ = false; cap_.stop(); rt_render_.store(nullptr); }
        owner_ = pawn; quad_ = rt_ = mid_ = beam_ = beam_rt_ = beam_mid_ = nullptr; rt_w_ = rt_h_ = 0; beam_len_ = 0;
        auto* kml = cdo(L"Class /Script/Engine.KismetMaterialLibrary");
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        if (!kml || !krl) return fail("Kismet libraries not found");
        API::UObject* parent = nullptr;
        for (auto* n : {L"Material /Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque",
                        L"Material /Game/materials/basic/Widget3DPassThrough_noFIlt.Widget3DPassThrough_noFIlt"})
            if ((parent = API::get()->find_uobject<API::UObject>(n)) != nullptr) break;
        if (!parent) return fail("no opaque Widget3DPassThrough material loaded");
        mid_ = make_mid(kml, pawn, parent);
        beam_mid_ = make_mid(kml, pawn, parent);
        if (!mid_ || !beam_mid_) return fail("CreateDynamicMaterialInstance failed");
        { Call c(krl, L"CreateRenderTarget2D");
          c.set(L"WorldContextObject", pawn); c.set(L"Width", (int32_t)8); c.set(L"Height", (int32_t)8);
          c.set(L"Format", (uint8_t)2); c.set(L"ClearColor", LC{0.5f, 0.77f, 1.f, 1.f}); c.set(L"bAutoGenerateMipMaps", false);
          if (c.run()) c.get(L"ReturnValue", beam_rt_); }
        if (!beam_rt_) return fail("CreateRenderTarget2D failed (laser)");
        { Call c(krl, L"ClearRenderTarget2D"); c.set(L"WorldContextObject", pawn); c.set(L"TextureRenderTarget", beam_rt_); c.set(L"ClearColor", LC{0.5f, 0.77f, 1.f, 1.f}); c.run(); }
        { Call t(beam_mid_, L"SetTextureParameterValue"); t.set(L"ParameterName", API::FName(L"SlateUI")); t.set(L"Value", beam_rt_); t.run(); }
        quad_ = add_mesh(pawn);
        beam_ = add_mesh(pawn);
        if (!quad_ || !beam_) return fail("AddComponentByClass(ProceduralMeshComponent) failed");
        { Call a(quad_, L"SetAbsolute"); a.set(L"bNewAbsoluteLocation", true); a.set(L"bNewAbsoluteRotation", true); a.set(L"bNewAbsoluteScale", true); a.run(); }
        for (auto* comp : {quad_, beam_}) {
            { Call a(comp, L"SetCollisionEnabled"); a.set(L"NewType", (uint8_t)0); a.run(); }
            { Call a(comp, L"SetCastShadow"); a.set(L"NewCastShadow", false); a.run(); }
            if (auto* bs = comp->get_property_data<float>(L"BoundsScale")) *bs = 4.f;
        }
        if (auto* st = API::UObjectHook::get_or_add_motion_controller_state(beam_)) { st->set_hand(1u); st->set_permanent(true); }
        set_beam_length(60);
        vis(quad_, false); vis(beam_, false); beam_vis_ = false;
        err_.clear();
        say("claude screen: picture and laser ready (right hand; point at a screen and click the right stick)");
        return true;
    }
    API::UObject* make_mid(API::UObject* kml, API::UObject* pawn, API::UObject* parent) {
        API::UObject* mid = nullptr;
        { Call c(kml, L"CreateDynamicMaterialInstance"); c.set(L"WorldContextObject", pawn); c.set(L"Parent", parent); if (c.run()) c.get(L"ReturnValue", mid); }
        if (!mid) return nullptr;
        { Call t(mid, L"SetVectorParameterValue"); t.set(L"ParameterName", API::FName(L"TintColorAndOpacity")); t.set(L"Value", LC{1, 1, 1, 1}); t.run(); }
        { Call t(mid, L"SetScalarParameterValue"); t.set(L"ParameterName", API::FName(L"OpacityFromTexture")); t.set(L"Value", 0.f); t.run(); }
        return mid;
    }
    void make_rt() {
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        rt_render_.store(nullptr);
        rt_ = nullptr;
        if (krl) {
            Call c(krl, L"CreateRenderTarget2D");
            c.set(L"WorldContextObject", owner_); c.set(L"Width", (int32_t)pic_w_); c.set(L"Height", (int32_t)pic_h_);
            c.set(L"Format", (uint8_t)2);   // RTF_RGBA8 (PF_B8G8R8A8: the capture's byte order)
            c.set(L"ClearColor", LC{0.02f, 0.02f, 0.025f, 1}); c.set(L"bAutoGenerateMipMaps", false);
            if (c.run()) c.get(L"ReturnValue", rt_);
        }
        if (!rt_) { say("claude screen: CreateRenderTarget2D failed for the picture"); return; }
        { Call t(mid_, L"SetTextureParameterValue"); t.set(L"ParameterName", API::FName(L"SlateUI")); t.set(L"Value", rt_); t.run(); }
        rt_w_ = pic_w_; rt_h_ = pic_h_;
        rt_render_.store(rt_);
    }
    API::UObject* add_mesh(API::UObject* pawn) {
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
        if (!cls) return nullptr;
        struct alignas(16) Xf { float q[4]; float t[3]; float p0; float s[3]; float p1; };
        const Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
        Call c(pawn, L"AddComponentByClass");
        c.set(L"Class", (API::UObject*)cls); c.set(L"bManualAttachment", true); c.set(L"RelativeTransform", id); c.set(L"bDeferredFinish", false);
        API::UObject* out = nullptr;
        if (c.run()) c.get(L"ReturnValue", out);
        return out;
    }
    static void vis(API::UObject* c, bool on) {
        if (!alive(c)) return;
        Call a(c, L"SetVisibility"); a.set(L"bNewVisibility", on); a.set(L"bPropagateToChildren", false); a.run();
    }
    bool beam_vis_ = false;
    void show_beam(bool on, float len) {
        if (on) set_beam_length(len);
        if (on != beam_vis_) { beam_vis_ = on; vis(beam_, on); }
    }
    void section(API::UObject* comp, API::UObject* mat, const std::vector<V3>& pts, const std::vector<V3>& nrm, const std::vector<V2>& uv, const std::vector<int32_t>& tr) {
        std::vector<int32_t> both;
        for (size_t i = 0; i + 2 < tr.size(); i += 3) both.insert(both.end(), {tr[i], tr[i + 1], tr[i + 2], tr[i], tr[i + 2], tr[i + 1]});
        Call c(comp, L"CreateMeshSection_LinearColor");
        c.set(L"SectionIndex", (int32_t)0);
        c.set(L"Vertices", handmesh::TArr<V3>{const_cast<V3*>(pts.data()), (int32_t)pts.size(), (int32_t)pts.size()});
        c.set(L"Triangles", handmesh::TArr<int32_t>{both.data(), (int32_t)both.size(), (int32_t)both.size()});
        c.set(L"Normals", handmesh::TArr<V3>{const_cast<V3*>(nrm.data()), (int32_t)nrm.size(), (int32_t)nrm.size()});
        c.set(L"UV0", handmesh::TArr<V2>{const_cast<V2*>(uv.data()), (int32_t)uv.size(), (int32_t)uv.size()});
        c.set(L"bCreateCollision", false);
        c.run();
        Call m(comp, L"SetMaterial"); m.set(L"ElementIndex", (int32_t)0); m.set(L"Material", mat); m.run();
    }
    // Quad in the component's YZ plane, front = +X (widget right = -Y, up = +Z), as worldui::Card.
    void build_quad(float w, float h) {
        const float hw = w / 2, hh = h / 2;
        section(quad_, mid_, {{0, hw, hh}, {0, -hw, hh}, {0, -hw, -hh}, {0, hw, -hh}}, std::vector<V3>(4, V3{1, 0, 0}),
                {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {0, 1, 2, 0, 2, 3});
    }
    void set_beam_length(float len) {
        len = std::clamp(len, 2.f, 500.f);
        if (std::fabs(len - beam_len_) < 0.5f || !alive(beam_)) return;
        beam_len_ = len;
        const float t = 0.2f;
        std::vector<V3> pts;
        for (float x : {0.f, len}) for (float y : {-t, t}) for (float z : {-t, t}) pts.push_back({x, y, z});
        section(beam_, beam_mid_, pts, std::vector<V3>(8, V3{0, 0, 1}), std::vector<V2>(8, V2{0.5f, 0.5f}),
                {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3});
    }
};

}  // namespace claudescr
