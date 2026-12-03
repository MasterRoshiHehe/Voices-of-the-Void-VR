// VOTV VR: world screens ("3D HUD"), the game side (UEVR calls). Panel math and laser buttons: world_ui.hpp.
// First user: the inventory bag (bag_game.hpp) shows the game's inventory screen, and only that, over the bag.
//
// One Host = one world panel: a WidgetComponent on the pawn showing one game UserWidget that was taken off the
// viewport, a WidgetInteractionComponent that clicks it, and a laser beam on the pointing hand.
//   show(): RemoveFromParent (off the flat HUD) -> WidgetComponent.SetWidget(w). hide(): SetWidget(None) ->
//   w.AddToViewport(its z-order), so the game finds it exactly where it left it (all its logic keeps running meanwhile:
//   it is the same object, only drawn elsewhere).
//   Clicks: the mod does the laser/panel math itself (world_ui.hpp hit) and hands the result to the interaction
//   component as a custom hit (InteractionSource Custom, GameplayStatics::MakeHitResult -> SetCustomHitResult), so no
//   collision is needed on the panel (it has none: hands, look-at and pickup traces never touch it).
//   Checked for the inventory (dumps umg/test/ui_FreeLayoutInventory): it takes the cursor from the pointer events it
//   receives (Tick 2F7E PointerEvent_GetScreenSpacePosition -> AbsoluteToLocal on its own geometry), not from the real
//   mouse, so laser moves/clicks land where the laser points.
// Engine facts used (SDK dump UMG.hpp, UE 4.27): WidgetComponent Space World=0, BlendMode Opaque 0 / Masked 1 /
// Transparent 2, bIsTwoSided, DrawSize; materials are picked from BlendMode/bIsTwoSided when the component registers,
// so they are written before FinishAddComponent. WidgetInteractionComponent VirtualUserIndex, InteractionSource
// (Custom = 3), bEnableHitTesting: written before it registers too (its virtual Slate user is made on activation).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <cwchar>
#include <string>
#include <vector>

#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "uevr/API.hpp"
#include "world_ui.hpp"

namespace worldui {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;

struct HostSettings {
    bool on = true;              // hud3d_on: game screens may move into the world (off: everything stays on the flat HUD)
    int px_w = 1920, px_h = 1080;   // hud3d_px_w / hud3d_px_h: layout size the screen is drawn at (the game's 1080p layout)
    int blend = 2;               // hud3d_blend: 0 solid, 1 cut-out, 2 see-through
    bool beam = true;            // hud3d_beam: laser beam visible
    float reach_cm = 300;        // hud3d_reach: laser reach
    bool strip_bg = true;        // hud3d_bg: a moved screen's full-screen background images made invisible while it is in the world
    int virtual_user = 4;        // Slate virtual user for the laser (the game's own WidgetInteraction uses 0)
    ClickSettings click;         // hud3d_wheel_threshold / hud3d_wheel_ms
};

inline API::UObject* cdo_of(const wchar_t* cls);   // below

class Host {
public:
    HostSettings s;
    std::function<void(const std::string&)> event;

    API::UObject* hosted() const { return alive(widget_) ? widget_ : nullptr; }
    bool showing() const { return hosted() != nullptr; }
    const Frame& frame() const { return f_; }
    const std::string& what() const { return what_; }
    // Where the laser is on the panel (0..1 from the top-left), while it is on it.
    bool laser_uv(float& u, float& v) const { if (!on_panel_) return false; u = last_u_; v = last_v_; return true; }
    // A keyboard key for the hosted screen (it is off the viewport, so the game's own key path no longer reaches it):
    // sent through the laser's virtual user, to the widget its click focused. Key: UE key name (One, SpaceBar...).
    void key_event(const std::string& name, bool down) {
        if (!alive(interact_) || name.empty()) return;
        std::wstring w(name.begin(), name.end());
        Call c(interact_, down ? L"PressKey" : L"ReleaseKey");
        c.set(L"Key", FKeyRaw{API::FName(w)});
        if (down) c.set(L"bRepeat", false);
        c.run();
        if (down) log("world screen: key " + name + " sent to the " + what_);
    }
    bool hovering() const { return on_panel_; }

    // Puts game widget `w` on the world panel (frame f). zorder: where AddToViewport puts it back.
    bool show(API::UObject* pawn, API::UObject* w, int zorder, const Frame& f, const char* what) {
        if (pawn == nullptr || !alive(w)) return false;
        if (!ensure(pawn)) {
            if (err_ != last_err_) { last_err_ = err_; log(std::string("world screen: can't show ") + what + ": " + err_ + " (it stays on the flat HUD)"); }
            return false;
        }
        place(f);
        if (widget_ == w) return true;
        if (widget_ != nullptr) hide("another screen takes the panel");
        bool in_vp = false;
        { struct { bool r; } p{false}; w->call_function(L"IsInViewport", &p); in_vp = p.r; }
        Call rm(w, L"RemoveFromParent");
        rm.run();
        Call sw(comp_, L"SetWidget");
        sw.set(L"Widget", w);
        if (!sw.run()) { err_ = "SetWidget not found"; add_back(w, zorder); return false; }
        widget_ = w; zorder_ = zorder; what_ = what;
        strip_background(w);
        vis(comp_, true);
        clicks_.release_all();
        char b[300];
        snprintf(b, sizeof b, "world screen: %s moved off the flat HUD onto a %.0f x %.0f cm panel (drawn at %d x %d, %s; was in the viewport: %s)",
                 what, f.w, f.h, s.px_w, s.px_h, s.blend == 0 ? "solid" : s.blend == 1 ? "cut-out" : "see-through", in_vp ? "yes" : "no");
        log(b);
        return true;
    }

    // Widget back to the flat HUD (viewport) exactly as the game created it.
    void hide(const char* why) {
        release_buttons();
        set_hit(nullptr);
        if (alive(beam_)) vis(beam_, false);
        if (widget_ == nullptr) return;
        restore_background();
        API::UObject* w = widget_;
        widget_ = nullptr;
        if (alive(comp_)) {
            Call sw(comp_, L"SetWidget");
            sw.set(L"Widget", (API::UObject*)nullptr);
            sw.run();
            vis(comp_, false);
        }
        const bool back = alive(w) && add_back(w, zorder_);
        log(std::string("world screen: ") + what_ + " back on the flat HUD (" + why + ")" + (back ? "" : ", but it no longer exists"));
    }

    // Pawn gone (level load / respawn): its components went with it.
    void reset() {
        if (widget_ != nullptr) hide("player changed");
        comp_ = interact_ = beam_ = beam_rt_ = beam_mid_ = nullptr;
        owner_ = nullptr; beam_len_ = 0; on_panel_ = false;
    }

    // Laser from hand `side` (0 left, 1 right). trig/alt: trigger past its press point, the hand's lower face button.
    // Returns true while the panel uses that hand (its trigger, face button and stick are then kept from the game).
    bool laser(int side, bool trig, bool alt, float stick_y, double t) {
        if (!showing() || !alive(interact_) || !alive(beam_)) { on_panel_ = false; return false; }
        if (side != beam_side_) attach_beam(side);
        V3 p{}, d{};
        handmesh::V3 hp, hd;
        const bool have = handmesh::HandMeshes::vec_call(beam_, L"K2_GetComponentLocation", hp) && handmesh::HandMeshes::vec_call(beam_, L"GetForwardVector", hd);
        p = {hp.x, hp.y, hp.z}; d = {hd.x, hd.y, hd.z};
        float u = 0, v = 0, dist = 0; V3 w{};
        const bool hit_now = have && hit(f_, p, d, s.reach_cm, u, v, w, dist);
        if (hit_now) { last_u_ = u; last_v_ = v; }
        if (hit_now != on_panel_) {
            on_panel_ = hit_now;
            char b[160];
            if (hit_now) snprintf(b, sizeof b, "world screen: %s laser on the %s panel at %.0f%% across, %.0f%% down, %.0f cm away", side ? "right" : "left", what_.c_str(), u * 100, v * 100, dist);
            else snprintf(b, sizeof b, "world screen: %s laser left the %s panel", side ? "right" : "left", what_.c_str());
            log(b);
        }
        set_hit(hit_now ? &w : nullptr, p, d * s.reach_cm + p);
        clicks_.s = s.click;
        ClickIn in; in.trig = trig; in.alt = alt; in.stick_y = stick_y; in.on_panel = hit_now; in.t = t; in.u = u; in.v = v;
        apply(clicks_.update(in), u, v);
        if (alive(beam_)) {
            vis(beam_, s.beam);
            set_beam_length(hit_now ? dist : std::min(s.reach_cm, 60.f));
        }
        return hit_now || clicks_.busy();
    }

    // The beam alone, for a screen that is not on this panel (main computer's own screen, pc_laser_game.hpp): beam on
    // hand `side`, its start and direction. Only while nothing is hosted (the hosted screen's laser owns the beam then).
    bool beam_ray(API::UObject* pawn, int side, V3& p, V3& d) {
        if (showing() || !ensure(pawn) || !alive(beam_)) return false;
        if (side != beam_side_) attach_beam(side);
        handmesh::V3 hp, hd;
        if (!handmesh::HandMeshes::vec_call(beam_, L"K2_GetComponentLocation", hp) || !handmesh::HandMeshes::vec_call(beam_, L"GetForwardVector", hd)) return false;
        p = {hp.x, hp.y, hp.z}; d = {hd.x, hd.y, hd.z};
        return d.len() > 0.5f;
    }
    void beam_show(bool on, float len) {
        if (!alive(beam_) || showing()) return;
        vis(beam_, on && s.beam);
        if (on) set_beam_length(len);
    }

private:
    API::UObject *owner_ = nullptr, *comp_ = nullptr, *interact_ = nullptr, *beam_ = nullptr, *beam_rt_ = nullptr, *beam_mid_ = nullptr;
    API::UObject* widget_ = nullptr;
    float last_u_ = 0, last_v_ = 0;
    // ---- full-screen backgrounds ----
    // A screen made for the flat HUD can have an image stretched over the whole screen behind it (the inventory's dark
    // shading, user mark 2026-12-02: "background radiant transparent overlay"). On a world panel that is just a tinted
    // sheet, so while a screen is in the world every Image variable of its own class whose canvas slot is anchored to
    // the full screen (anchors 0,0 - 1,1) gets render opacity 0; its opacity comes back when it returns to the flat HUD.
    std::vector<std::pair<API::UObject*, float>> bg_hidden_;
    void strip_background(API::UObject* w) {
        if (!s.strip_bg || !alive(w)) return;
        int images = 0;
        std::string names;
        for (API::FField* f = w->get_class()->get_child_properties(); f != nullptr; f = f->get_next()) {
            auto* fn = f->get_fname();
            if (fn == nullptr) continue;
            const std::wstring name = fn->to_string();
            auto* img = grabgame::GrabGlue::obj_prop_pub(w, name.c_str());
            if (!alive(img) || img->get_class() == nullptr || img->get_class()->get_fname()->to_string() != L"Image") continue;
            ++images;
            auto* slot = grabgame::GrabGlue::obj_prop_pub(img, L"Slot");
            auto* ld = alive(slot) ? slot->get_property_data<uint8_t>(L"LayoutData") : nullptr;   // FAnchorData: Offsets (16), Anchors min/max
            if (ld == nullptr) continue;
            float a[4];
            std::memcpy(a, ld + 16, sizeof a);
            if (!(a[0] <= 0.001f && a[1] <= 0.001f && a[2] >= 0.999f && a[3] >= 0.999f)) continue;
            auto* op = img->get_property_data<float>(L"RenderOpacity");
            if (op == nullptr || *op <= 0.f) continue;
            bg_hidden_.push_back({img, *op});
            Call c(img, L"SetRenderOpacity"); c.set(L"InOpacity", 0.f); c.run();
            if (!names.empty()) names += ", ";
            names += HudPartsName(name);
        }
        log("world screen: " + what_ + " background: " + (bg_hidden_.empty() ? std::string("no full-screen image found") : "hid " + names)
            + " (" + std::to_string(images) + " images checked)");
    }
    void restore_background() {
        for (auto& [img, op] : bg_hidden_) if (alive(img)) { Call c(img, L"SetRenderOpacity"); c.set(L"InOpacity", op); c.run(); }
        bg_hidden_.clear();
    }
    static std::string HudPartsName(const std::wstring& w) { std::string s; for (wchar_t c : w) s.push_back(c < 128 ? (char)c : '?'); return s; }
    void paused_tick(API::UObject* c) { Call a(c, L"SetTickableWhenPaused"); a.set(L"bTickableWhenPaused", true); a.run(); }
    int zorder_ = 0, beam_side_ = -1, made_blend_ = -1, made_w_ = 0, made_h_ = 0;
    std::string what_, err_, last_err_;
    Frame f_;
    Clicks clicks_;
    bool on_panel_ = false;
    float beam_len_ = 0;

    void log(const std::string& m) { if (event) event(m); }

    static void vis(API::UObject* c, bool on) {
        Call a(c, L"SetVisibility"); a.set(L"bNewVisibility", on); a.set(L"bPropagateToChildren", false); a.run();
    }
    static bool add_back(API::UObject* w, int zorder) {
        Call a(w, L"AddToViewport"); a.set(L"ZOrder", (int32_t)zorder);
        return a.run();
    }

    struct alignas(16) Xf { float q[4]; float t[3]; float p0; float s[3]; float p1; };
    API::UObject* add_component(API::UObject* pawn, const wchar_t* cls_name, bool deferred) {
        auto* cls = API::get()->find_uobject<API::UClass>(cls_name);
        if (cls == nullptr) return nullptr;
        Call c(pawn, L"AddComponentByClass");
        const Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
        c.set(L"Class", (API::UObject*)cls); c.set(L"bManualAttachment", true);
        c.set(L"RelativeTransform", id); c.set(L"bDeferredFinish", deferred);
        if (!c.run()) return nullptr;
        API::UObject* out = nullptr;
        c.get(L"ReturnValue", out);
        return out;
    }
    bool finish(API::UObject* pawn, API::UObject* comp) {
        Call c(pawn, L"FinishAddComponent");
        const Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
        c.set(L"Component", comp); c.set(L"bManualAttachment", true); c.set(L"RelativeTransform", id);
        return c.run();
    }
    template <class T> static bool put(API::UObject* o, const wchar_t* name, T v) {
        auto* p = o->get_property_data<T>(name);
        if (p == nullptr) return false;
        *p = v;
        return true;
    }

    bool ensure(API::UObject* pawn) {
        if (pawn != owner_) { if (owner_ != nullptr) reset(); owner_ = pawn; }
        // a changed look or size needs a new component (materials and render target are made when it registers)
        if (alive(comp_) && widget_ == nullptr && (made_blend_ != s.blend || made_w_ != s.px_w || made_h_ != s.px_h)) {
            Call d(comp_, L"K2_DestroyComponent"); d.set(L"Object", pawn); d.run();
            comp_ = nullptr;
        }
        if (!alive(comp_)) {
            comp_ = add_component(pawn, L"Class /Script/UMG.WidgetComponent", true);
            if (comp_ == nullptr) return fail("AddComponentByClass(WidgetComponent) failed");
            struct IP { int32_t x, y; };
            bool ok = put<uint8_t>(comp_, L"Space", 0) && put<uint8_t>(comp_, L"BlendMode", (uint8_t)std::clamp(s.blend, 0, 2))
                      && put<bool>(comp_, L"bIsTwoSided", true) && put<IP>(comp_, L"DrawSize", IP{s.px_w, s.px_h})
                      && put<bool>(comp_, L"TickWhenOffscreen", true);
            if (!finish(pawn, comp_)) return fail("FinishAddComponent(WidgetComponent) failed");
            if (!ok) log("world screen: some WidgetComponent properties not found (Space/BlendMode/bIsTwoSided/DrawSize/TickWhenOffscreen)");
            { Call a(comp_, L"SetAbsolute"); a.set(L"bNewAbsoluteLocation", true); a.set(L"bNewAbsoluteRotation", true); a.set(L"bNewAbsoluteScale", true); a.run(); }
            { Call a(comp_, L"SetCollisionEnabled"); a.set(L"NewType", (uint8_t)0); a.run(); }
            { Call a(comp_, L"SetCastShadow"); a.set(L"NewCastShadow", false); a.run(); }
            paused_tick(comp_);   // the server mini games pause the game (ui_serverMinigame.enter SetGamePaused): keep drawing
            vis(comp_, false);
            made_blend_ = s.blend; made_w_ = s.px_w; made_h_ = s.px_h;
            log("world screen: panel component made (WidgetComponent, world space, two-sided, no collision)");
        }
        if (!alive(interact_)) {
            interact_ = add_component(pawn, L"Class /Script/UMG.WidgetInteractionComponent", true);
            if (interact_ == nullptr) return fail("AddComponentByClass(WidgetInteractionComponent) failed");
            const bool ok = put<int32_t>(interact_, L"VirtualUserIndex", s.virtual_user) && put<int32_t>(interact_, L"PointerIndex", 0)
                            && put<uint8_t>(interact_, L"InteractionSource", 3) && put<bool>(interact_, L"bEnableHitTesting", true)
                            && put<float>(interact_, L"InteractionDistance", s.reach_cm);
            if (!finish(pawn, interact_)) return fail("FinishAddComponent(WidgetInteractionComponent) failed");
            { Call a(interact_, L"Activate"); a.set(L"bReset", false); a.run(); }
            paused_tick(interact_);   // hover / clicks while the game is paused
            log(std::string("world screen: laser click component made (WidgetInteractionComponent, custom hits, virtual user ") + std::to_string(s.virtual_user) + ")"
                + (ok ? "" : ", some properties not found"));
        }
        if (!alive(beam_)) {
            if (!make_beam(pawn)) return false;
        }
        err_.clear();
        return true;
    }
    bool fail(const std::string& why) { err_ = why; return false; }

    void place(const Frame& f) {
        f_ = f;
        if (!alive(comp_)) return;
        struct Rot { float pitch, yaw, roll; };
        Call c(comp_, L"K2_SetWorldLocationAndRotation");
        c.set(L"NewLocation", handmesh::V3{f.c.x, f.c.y, f.c.z});
        c.set(L"NewRotation", Rot{f.pitch, f.yaw, f.roll});
        c.set(L"bTeleport", true);
        c.run();
        const float k = f.w / (float)std::max(1, s.px_w);   // 1 widget px = 1 local unit
        Call sc(comp_, L"SetWorldScale3D");
        sc.set(L"NewScale", handmesh::V3{k, k, k});
        sc.run();
    }

    // Custom hit for the interaction component: on the panel at world point w, or nothing.
    void set_hit(const V3* w, V3 start = {}, V3 end = {}) {
        if (!alive(interact_)) return;
        auto* gs_cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics");
        auto* gs = gs_cls ? gs_cls->get_class_default_object() : nullptr;
        if (gs == nullptr) return;
        Call m(gs, L"MakeHitResult");
        const handmesh::V3 n{f_.n.x, f_.n.y, f_.n.z};
        const handmesh::V3 at = w ? handmesh::V3{w->x, w->y, w->z} : handmesh::V3{};
        m.set(L"bBlockingHit", w != nullptr); m.set(L"bInitialOverlap", false);
        m.set(L"Time", 0.f); m.set(L"Distance", 0.f);
        m.set(L"Location", at); m.set(L"ImpactPoint", at); m.set(L"Normal", n); m.set(L"ImpactNormal", n);
        m.set(L"PhysMat", (API::UObject*)nullptr);
        m.set(L"HitActor", w ? owner_ : (API::UObject*)nullptr);
        m.set(L"HitComponent", w ? comp_ : (API::UObject*)nullptr);
        m.set(L"TraceStart", handmesh::V3{start.x, start.y, start.z}); m.set(L"TraceEnd", handmesh::V3{end.x, end.y, end.z});
        if (!m.run()) return;
        struct HitBytes { uint8_t b[0x88]; } hb{};
        if (!m.get(L"ReturnValue", hb)) return;
        Call c(interact_, L"SetCustomHitResult");
        c.set(L"HitResult", hb);
        c.run();
    }

    struct FKeyRaw { API::FName name; void* d0 = nullptr; void* d1 = nullptr; };   // FKey: KeyName + TSharedPtr<FKeyDetails>
    void key(const wchar_t* fn, const wchar_t* name) {
        if (!alive(interact_)) return;
        Call c(interact_, fn);
        c.set(L"Key", FKeyRaw{API::FName(name)});
        c.run();
    }
    void apply(const ClickOut& o, float u, float v) {
        char b[160];
        if (o.dbl) double_click(u, v);   // Slate order: the double-click event first, then the press it falls back to
        if (o.lmb) { key(o.lmb > 0 ? L"PressPointerKey" : L"ReleasePointerKey", L"LeftMouseButton");
                     snprintf(b, sizeof b, "world screen: left click %s at %.0f%% across, %.0f%% down", o.lmb > 0 ? "down" : "up", u * 100, v * 100); log(b); }
        if (o.rmb) { key(o.rmb > 0 ? L"PressPointerKey" : L"ReleasePointerKey", L"RightMouseButton");
                     snprintf(b, sizeof b, "world screen: right click %s at %.0f%% across, %.0f%% down", o.rmb > 0 ? "down" : "up", u * 100, v * 100); log(b); }
        if (o.wheel && alive(interact_)) {
            Call c(interact_, L"ScrollWheel"); c.set(L"ScrollDelta", (float)o.wheel); c.run();
            log(std::string("world screen: wheel ") + (o.wheel > 0 ? "up" : "down"));
        }
    }
    // ---- double-click ----
    // The WidgetInteractionComponent only sends presses, never Slate's double-click event. The game's inventory reacts
    // to a double-click with ui_FreeLayoutInventory.OnMouseButtonDoubleClick -> doubleclickEvent(pointerEvent): left
    // button down in the event + doubleclickObject (set by the first press, cleared after 0.5 s) == hoveringOver ->
    // the item's doubleClickAction (dumps ui_FreeLayoutInventory 2647, 71C6..751B). The mod calls doubleclickEvent itself
    // with a pointer event that says "left button down". FPointerEvent (UE 4.27): FInputEvent (vtable, modifier keys,
    // repeat, user index, event path) then ScreenSpacePosition 0x20, LastScreenSpacePosition 0x28, CursorDelta 0x30,
    // PressedButtons (const TSet<FKey>*) 0x38, EffectingButton FKey 0x40. Checked on first use with the engine's own
    // readers (KismetInputLibrary PointerEvent_*): wrong answers turn double-click off and log why.
    struct KeySet {   // TSet<FKey> holding only LeftMouseButton: one element, one hash bucket (HashSize 1, no hashing)
        struct Elem { FKeyRaw key; int32_t hash_next = -1, hash_index = 0; } elem;
        struct Set {
            void* data; int32_t num, max;                  // TSparseArray::Data
            uint32_t flags_inline[4]; void* flags_heap;   // TSparseArray::AllocationFlags (TBitArray, 4 words inline)
            int32_t num_bits, max_bits;
            int32_t first_free, num_free;
            int32_t hash_inline; int32_t pad0; void* hash_heap;   // Hash (TInlineAllocator<1>)
            int32_t hash_size; int32_t pad1;
        } set;
        void make() {
            elem.key = FKeyRaw{API::FName(L"LeftMouseButton")};
            std::memset(&set, 0, sizeof set);
            set.data = &elem; set.num = 1; set.max = 1;
            set.flags_inline[0] = 1; set.num_bits = 1; set.max_bits = 128;
            set.first_free = -1; set.num_free = 0;
            set.hash_inline = 0; set.hash_size = 1;
        }
    };
    KeySet lmb_set_;
    int dbl_state_ = 0;   // 0 not checked, 1 checked ok, -1 off (logged)
    struct RawCall {
        API::UFunction* fn = nullptr;
        std::vector<uint8_t> buf;
        RawCall(API::UObject* o, const wchar_t* name) {
            if (!alive(o)) return;
            for (API::UStruct* c = o->get_class(); c != nullptr && fn == nullptr; c = c->get_super()) fn = c->find_function(name);
            if (fn) buf.assign((size_t)std::max(64, fn->get_properties_size() + 16), 0);
        }
        uint8_t* at(const wchar_t* p) { auto* pr = fn ? fn->find_property(p) : nullptr; return pr ? buf.data() + pr->get_offset() : nullptr; }
        int off(const wchar_t* p) { auto* pr = fn ? fn->find_property(p) : nullptr; return pr ? pr->get_offset() : -1; }
    };
    void double_click(float u, float v) {
        if (dbl_state_ < 0 || !alive(widget_)) return;
        RawCall ev(widget_, L"doubleclickEvent");
        if (ev.fn == nullptr) { log("world screen: double-click on the " + what_ + ": it has no double-click event (nothing to send)"); return; }
        uint8_t* pe = ev.at(L"pointerEvent");
        const int pe_size = ev.fn->get_properties_size() - std::max(0, ev.off(L"pointerEvent"));
        auto fail_off = [&](const std::string& why) { dbl_state_ = -1; log("world screen: double-click off: " + why); };
        if (pe == nullptr || pe_size < 0x60) { fail_off("doubleclickEvent has no pointerEvent parameter of the expected size (" + std::to_string(pe_size) + " bytes)"); return; }
        lmb_set_.make();
        struct V2f { float x, y; };
        const V2f pos{u * s.px_w, v * s.px_h};
        std::memcpy(pe + 0x14, &s.virtual_user, 4);   // FInputEvent::UserIndex
        std::memcpy(pe + 0x20, &pos, 8);
        std::memcpy(pe + 0x28, &pos, 8);
        void* setp = &lmb_set_.set;
        std::memcpy(pe + 0x38, &setp, 8);
        FKeyRaw lmb{API::FName(L"LeftMouseButton")};
        std::memcpy(pe + 0x40, &lmb, sizeof lmb);   // EffectingButton
        if (dbl_state_ == 0) {
            auto* kil = cdo_of(L"Class /Script/Engine.KismetInputLibrary");
            const V2f mark{1234.f, 567.f}, mark2{89.f, 1011.f};
            std::vector<uint8_t> probe(pe, pe + pe_size);
            std::memcpy(probe.data() + 0x20, &mark, 8);
            std::memcpy(probe.data() + 0x30, &mark2, 8);
            auto get2 = [&](const wchar_t* fn, V2f& out) {
                RawCall c(kil, fn);
                uint8_t* in = c.at(L"Input"); uint8_t* rv = c.at(L"ReturnValue");
                if (!in || !rv || c.off(L"ReturnValue") - c.off(L"Input") < 0x60) return false;
                std::memcpy(in, probe.data(), (size_t)std::min(pe_size, c.off(L"ReturnValue") - c.off(L"Input")));
                kil->process_event(c.fn, c.buf.data());
                std::memcpy(&out, rv, 8);
                return true;
            };
            V2f a{}, d{};
            const bool pos_ok = kil && get2(L"PointerEvent_GetScreenSpacePosition", a) && a.x == mark.x && a.y == mark.y;
            const bool delta_ok = kil && get2(L"PointerEvent_GetCursorDelta", d) && d.x == mark2.x && d.y == mark2.y;
            if (!pos_ok || !delta_ok) {
                char b[200];
                snprintf(b, sizeof b, "pointer event layout not as expected (position read back %.0f,%.0f, delta %.0f,%.0f)", a.x, a.y, d.x, d.y);
                fail_off(b); return;
            }
            auto down = [&](const wchar_t* key) {
                RawCall c(kil, L"PointerEvent_IsMouseButtonDown");
                uint8_t* in = c.at(L"Input"); uint8_t* mb = c.at(L"MouseButton"); uint8_t* rv = c.at(L"ReturnValue");
                if (!in || !mb || !rv) return -1;
                std::memcpy(in, probe.data(), (size_t)std::min(pe_size, c.off(L"MouseButton") - c.off(L"Input")));
                const FKeyRaw k{API::FName(key)};
                std::memcpy(mb, &k, sizeof k);
                kil->process_event(c.fn, c.buf.data());
                return (int)(*rv != 0);
            };
            const int l = down(L"LeftMouseButton"), r = down(L"RightMouseButton");
            if (l != 1 || r != 0) { fail_off("left button check gave " + std::to_string(l) + ", right " + std::to_string(r) + " (want 1, 0)"); return; }
            dbl_state_ = 1;
            log("world screen: double-click checked (pointer event layout and left-button set read back right by the engine)");
        }
        widget_->process_event(ev.fn, ev.buf.data());
        char b[160];
        snprintf(b, sizeof b, "world screen: double-click sent to the %s at %.0f%% across, %.0f%% down", what_.c_str(), u * 100, v * 100);
        log(b);
    }
    void release_buttons() { apply(clicks_.release_all(), 0, 0); on_panel_ = false; }

    // ---- laser beam (as the VR settings menu's, menu_panel.hpp): a thin box on the pointing hand, UEVR moves it ----
    struct LC { float r, g, b, a; };
    struct V2 { float x, y; };
    template <class T> struct TArr { const T* data; int32_t num, max; };
    bool make_beam(API::UObject* pawn) {
        auto* krl_c = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetRenderingLibrary");
        auto* kml_c = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetMaterialLibrary");
        auto* krl = krl_c ? krl_c->get_class_default_object() : nullptr;
        auto* kml = kml_c ? kml_c->get_class_default_object() : nullptr;
        if (!krl || !kml) return fail("Kismet libraries not found");
        const LC col{0.5f, 0.77f, 1.f, 1.f};
        { Call c(krl, L"CreateRenderTarget2D");
          c.set(L"WorldContextObject", pawn); c.set(L"Width", (int32_t)8); c.set(L"Height", (int32_t)8);
          c.set(L"Format", (uint8_t)2); c.set(L"ClearColor", col); c.set(L"bAutoGenerateMipMaps", false);
          if (c.run()) c.get(L"ReturnValue", beam_rt_); }
        if (!beam_rt_) return fail("CreateRenderTarget2D failed");
        { Call c(krl, L"ClearRenderTarget2D"); c.set(L"WorldContextObject", pawn); c.set(L"TextureRenderTarget", beam_rt_); c.set(L"ClearColor", col); c.run(); }
        API::UObject* parent = nullptr;
        for (auto* n : {L"Material /Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque",
                        L"Material /Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked",
                        L"Material /Engine/EngineMaterials/Widget3DPassThrough_Translucent.Widget3DPassThrough_Translucent",
                        L"Material /Game/materials/basic/Widget3DPassThrough_noFIlt.Widget3DPassThrough_noFIlt"})
            if ((parent = API::get()->find_uobject<API::UObject>(n)) != nullptr) break;
        if (!parent) return fail("no Widget3DPassThrough material loaded for the laser");
        { Call c(kml, L"CreateDynamicMaterialInstance"); c.set(L"WorldContextObject", pawn); c.set(L"Parent", parent);
          if (c.run()) c.get(L"ReturnValue", beam_mid_); }
        if (!beam_mid_) return fail("CreateDynamicMaterialInstance failed");
        { Call t(beam_mid_, L"SetTextureParameterValue"); t.set(L"ParameterName", API::FName(L"SlateUI")); t.set(L"Value", beam_rt_); t.run(); }
        { Call t(beam_mid_, L"SetVectorParameterValue"); t.set(L"ParameterName", API::FName(L"TintColorAndOpacity")); t.set(L"Value", LC{1, 1, 1, 1}); t.run(); }
        { Call t(beam_mid_, L"SetScalarParameterValue"); t.set(L"ParameterName", API::FName(L"OpacityFromTexture")); t.set(L"Value", 0.f); t.run(); }
        beam_ = add_component(pawn, L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent", false);
        if (!beam_) return fail("AddComponentByClass(ProceduralMeshComponent) failed for the laser");
        { Call a(beam_, L"SetCollisionEnabled"); a.set(L"NewType", (uint8_t)0); a.run(); }
        { Call a(beam_, L"SetCastShadow"); a.set(L"NewCastShadow", false); a.run(); }
        if (auto* bs = beam_->get_property_data<float>(L"BoundsScale")) *bs = 4.f;
        beam_len_ = 0; beam_side_ = -1;
        set_beam_length(60);
        vis(beam_, false);
        return true;
    }
    void attach_beam(int side) {
        beam_side_ = side;
        if (auto* st = API::UObjectHook::get_or_add_motion_controller_state(beam_)) { st->set_hand((uint32_t)side); st->set_permanent(true); }
        log(std::string("world screen: laser on the ") + (side ? "right" : "left") + " hand");
    }
    void set_beam_length(float len) {
        len = std::clamp(len, 2.f, 500.f);
        if (std::fabs(len - beam_len_) < 0.5f || !alive(beam_)) return;
        beam_len_ = len;
        const float t = 0.2f;
        std::vector<handmesh::V3> p;
        for (float x : {0.f, len}) for (float y : {-t, t}) for (float z : {-t, t}) p.push_back({x, y, z});
        std::vector<handmesh::V3> n(8, handmesh::V3{0, 0, 1});
        std::vector<V2> uv(8, V2{0.5f, 0.5f});
        const std::vector<int32_t> tr{0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
        std::vector<int32_t> both;
        for (size_t i = 0; i + 2 < tr.size(); i += 3) both.insert(both.end(), {tr[i], tr[i + 1], tr[i + 2], tr[i], tr[i + 2], tr[i + 1]});
        Call c(beam_, L"CreateMeshSection_LinearColor");
        c.set(L"SectionIndex", (int32_t)0);
        c.set(L"Vertices", TArr<handmesh::V3>{p.data(), (int32_t)p.size(), (int32_t)p.size()});
        c.set(L"Triangles", TArr<int32_t>{both.data(), (int32_t)both.size(), (int32_t)both.size()});
        c.set(L"Normals", TArr<handmesh::V3>{n.data(), (int32_t)n.size(), (int32_t)n.size()});
        c.set(L"UV0", TArr<V2>{uv.data(), (int32_t)uv.size(), (int32_t)uv.size()});
        c.set(L"bCreateCollision", false);
        c.run();
        Call m(beam_, L"SetMaterial"); m.set(L"ElementIndex", (int32_t)0); m.set(L"Material", beam_mid_); m.run();
    }
};

// ---- shared pieces for mod-drawn world readouts (method B in docs/HUD-INVENTORY.md) ----

inline API::UObject* cdo_of(const wchar_t* cls) {
    auto* c = API::get()->find_uobject<API::UClass>(cls);
    return c ? c->get_class_default_object() : nullptr;
}

// FText stored in a UObject property (e.g. UTextBlock::Text) -> std::wstring, through KismetTextLibrary::Conv_TextToString.
// The FText bytes are handed over as the by-reference parameter (no copy, no reference count change); the returned
// FString is freed with the engine allocator.
inline bool text_of(API::UObject* o, const wchar_t* prop, std::wstring& out) {
    if (!alive(o)) return false;
    auto* tx = o->get_property_data<uint8_t>(prop);
    auto* ktl = cdo_of(L"Class /Script/Engine.KismetTextLibrary");
    if (tx == nullptr || ktl == nullptr) return false;
    API::UFunction* fn = nullptr;
    for (API::UStruct* c = ktl->get_class(); c != nullptr && fn == nullptr; c = c->get_super()) fn = c->find_function(L"Conv_TextToString");
    if (fn == nullptr) return false;
    auto* pin = fn->find_property(L"InText");
    auto* pret = fn->find_property(L"ReturnValue");
    if (pin == nullptr || pret == nullptr) return false;
    std::vector<uint8_t> buf((size_t)std::max(64, fn->get_properties_size() + 16), 0);
    std::memcpy(buf.data() + pin->get_offset(), tx, 0x18);   // FText: TSharedRef<ITextData> + flags (0x18)
    ktl->process_event(fn, buf.data());
    struct FStrRaw { wchar_t* data; int32_t num, max; } s{};
    std::memcpy(&s, buf.data() + pret->get_offset(), sizeof(s));
    out.assign(s.data != nullptr && s.num > 0 ? s.data : L"");
    if (s.data != nullptr) API::FMalloc::get()->free(s.data);
    return true;
}

// Parts of the game's always-on HUD (ui_UI_C, gamemode.playerInterface) made invisible one by one. Render opacity, not
// visibility: the game keeps switching their visibility itself (openHovertext, setLeftSideText...), opacity it never
// touches, so its logic runs on and the part just isn't seen. Each part's own opacity comes back when shown again.
// For other threads (e.g. vision overlays): set(L"<ui_UI widget variable>", true, "why").
class HudParts {
public:
    std::function<void(const std::string&)> event;
    void set(const std::wstring& part, bool hide, const char* who) {
        auto& p = parts_[part];
        if (p.want == hide) return;
        p.want = hide;
        log(std::string("hud: ") + narrow(part) + (hide ? " hidden from the flat HUD (" : " back on the flat HUD (") + who + ")");
        dirty_ = true;
    }
    bool hidden(const std::wstring& part) const { auto it = parts_.find(part); return it != parts_.end() && it->second.want; }
    // Each tick: applies to the current ui_UI (a new one after a level load gets the same treatment).
    void tick(API::UObject* pawn, double t) {
        API::UObject* ui = player_ui(pawn);
        if (ui != ui_) { ui_ = ui; dirty_ = true; for (auto& [n, p] : parts_) p.applied = false; }
        if (ui_ == nullptr || (!dirty_ && t - t_ < 1000)) return;
        t_ = t; dirty_ = false;
        for (auto& [name, p] : parts_) {
            auto* w = resolve(name, p);
            if (!alive(w)) { if (!p.missing) { p.missing = true; log("hud: no part named " + narrow(name) + " in the game HUD"); } continue; }
            auto* op = w->get_property_data<float>(L"RenderOpacity");
            if (op == nullptr) continue;
            if (p.want) {
                if (!p.applied) { p.orig = *op > 0.001f ? *op : 1.f; p.applied = true; }
                if (*op != 0.f) set_opacity(w, 0.f);
            } else if (p.applied) {
                set_opacity(w, p.orig);
                p.applied = false;
            }
        }
    }
    static API::UObject* player_ui(API::UObject* pawn) {
        if (pawn == nullptr) return nullptr;
        // "GameMode", not "gamemode": UEVR matches the name table's spelling exactly (UE4SS dump: mainPlayer_C:GameMode)
        auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
        auto* ui = gm ? grabgame::GrabGlue::obj_prop_pub(gm, L"playerInterface") : nullptr;
        return alive(ui) ? ui : nullptr;
    }
    static std::string narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s.push_back(c < 128 ? (char)c : '?'); return s; }

private:
    struct Part { bool want = false, applied = false, missing = false; float orig = 1.f; };
    std::map<std::wstring, Part> parts_;
    API::UObject* ui_ = nullptr;
    bool dirty_ = false;
    double t_ = 0;
    void log(const std::string& m) { if (event) event(m); }
    // "^name": the panel holding that part (its icon and label with it), unless that panel is the whole HUD (the
    // user widget's root): then only the part itself. Logged once per part.
    API::UObject* resolve(const std::wstring& name, Part& p) {
        if (name.empty() || name[0] != L'^') return grabgame::GrabGlue::obj_prop_pub(ui_, name.c_str());
        auto* w = grabgame::GrabGlue::obj_prop_pub(ui_, name.c_str() + 1);
        if (!alive(w)) return nullptr;
        API::UObject* par = nullptr;
        { Call c(w, L"GetParent"); if (c.run()) c.get(L"ReturnValue", par); }
        auto* tree = grabgame::GrabGlue::obj_prop_pub(ui_, L"WidgetTree");
        auto* root = alive(tree) ? grabgame::GrabGlue::obj_prop_pub(tree, L"RootWidget") : nullptr;
        const bool use_par = alive(par) && par != root;
        if (!p.applied && p.want) {
            const std::string pn = alive(par) ? narrow(par->get_fname()->to_string()) : std::string("none");
            log("hud: " + narrow(name.substr(1)) + (use_par ? " hidden with its panel " + pn : " hidden alone (its panel " + pn + " is the whole HUD)"));
        }
        return use_par ? par : w;
    }
    static void set_opacity(API::UObject* w, float v) { Call c(w, L"SetRenderOpacity"); c.set(L"InOpacity", v); c.run(); }
};

// A small mod-drawn card in the world (dark background, text lines), facing the eyes. Canvas text into a render
// target on a two-sided quad with an opaque Widget3DPassThrough material, as the VR settings menu (menu_panel.hpp).
class Card {
public:
    std::string last_error;
    static constexpr int kW = 1024, kH = 256;   // default render target size (look-at card)
    explicit Card(int w = kW, int h = kH) : W_(w), H_(h) {}
    float aspect() const { return (float)H_ / (float)W_; }   // height per width
    bool ready() const { return alive(quad_) && alive(rt_) && alive(mid_); }
    bool ensure(API::UObject* pawn) {
        if (ready() && pawn == owner_) return true;
        quad_ = rt_ = mid_ = font_ = nullptr; owner_ = pawn; width_ = 0; shown_ = true; lines_.clear();
        if (pawn == nullptr) return fail("no pawn");
        auto* krl = cdo_of(L"Class /Script/Engine.KismetRenderingLibrary");
        auto* kml = cdo_of(L"Class /Script/Engine.KismetMaterialLibrary");
        if (!krl || !kml) return fail("Kismet libraries not found");
        { Call c(krl, L"CreateRenderTarget2D");
          c.set(L"WorldContextObject", pawn); c.set(L"Width", (int32_t)W_); c.set(L"Height", (int32_t)H_);
          c.set(L"Format", (uint8_t)2); c.set(L"ClearColor", bg_); c.set(L"bAutoGenerateMipMaps", false);
          if (c.run()) c.get(L"ReturnValue", rt_); }
        if (!rt_) return fail("CreateRenderTarget2D failed");
        API::UObject* parent = nullptr;
        for (auto* n : {L"Material /Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque",
                        L"Material /Game/materials/basic/Widget3DPassThrough_noFIlt.Widget3DPassThrough_noFIlt"})
            if ((parent = API::get()->find_uobject<API::UObject>(n)) != nullptr) break;
        if (!parent) return fail("no opaque Widget3DPassThrough material loaded");
        { Call c(kml, L"CreateDynamicMaterialInstance"); c.set(L"WorldContextObject", pawn); c.set(L"Parent", parent);
          if (c.run()) c.get(L"ReturnValue", mid_); }
        if (!mid_) return fail("CreateDynamicMaterialInstance failed");
        { Call t(mid_, L"SetTextureParameterValue"); t.set(L"ParameterName", API::FName(L"SlateUI")); t.set(L"Value", rt_); t.run(); }
        { Call t(mid_, L"SetVectorParameterValue"); t.set(L"ParameterName", API::FName(L"TintColorAndOpacity")); t.set(L"Value", LC{1, 1, 1, 1}); t.run(); }
        { Call t(mid_, L"SetScalarParameterValue"); t.set(L"ParameterName", API::FName(L"OpacityFromTexture")); t.set(L"Value", 0.f); t.run(); }
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
        if (cls) {
            struct alignas(16) Xf { float q[4]; float t[3]; float p0; float s[3]; float p1; };
            Call c(pawn, L"AddComponentByClass");
            const Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
            c.set(L"Class", (API::UObject*)cls); c.set(L"bManualAttachment", true); c.set(L"RelativeTransform", id); c.set(L"bDeferredFinish", false);
            if (c.run()) c.get(L"ReturnValue", quad_);
        }
        if (!quad_) return fail("AddComponentByClass(ProceduralMeshComponent) failed");
        { Call a(quad_, L"SetAbsolute"); a.set(L"bNewAbsoluteLocation", true); a.set(L"bNewAbsoluteRotation", true); a.set(L"bNewAbsoluteScale", true); a.run(); }
        { Call a(quad_, L"SetCollisionEnabled"); a.set(L"NewType", (uint8_t)0); a.run(); }
        { Call a(quad_, L"SetCastShadow"); a.set(L"NewCastShadow", false); a.run(); }
        if (auto* eng = API::get()->get_engine())
            for (auto* n : {L"LargeFont", L"MediumFont", L"SmallFont"}) {
                auto* pf = eng->get_property_data<API::UObject*>(n);
                if (pf && *pf) { font_ = *pf; break; }
            }
        show(false);
        last_error.clear();
        return true;
    }
    void show(bool on) {
        if (!alive(quad_) || on == shown_) return;
        shown_ = on;
        Call a(quad_, L"SetVisibility"); a.set(L"bNewVisibility", on); a.set(L"bPropagateToChildren", false); a.run();
    }
    // Lines: first one big (a name), the rest smaller. Redrawn only when they change.
    void text(const std::vector<std::wstring>& lines) {
        if ((!needle_ && lines == lines_) || !ready()) return;
        lines_ = lines; needle_ = false;
        auto* krl = cdo_of(L"Class /Script/Engine.KismetRenderingLibrary");
        if (!krl) return;
        { Call c(krl, L"ClearRenderTarget2D"); c.set(L"WorldContextObject", owner_); c.set(L"TextureRenderTarget", rt_); c.set(L"ClearColor", bg_); c.run(); }
        if (font_ == nullptr || lines.empty()) return;
        Call b(krl, L"BeginDrawCanvasToRenderTarget");
        b.set(L"WorldContextObject", owner_); b.set(L"TextureRenderTarget", rt_);
        b.run();
        API::UObject* canvas = nullptr; b.get(L"Canvas", canvas);
        struct Ctx { void* rt; void* ev; } ctx{}; b.get(L"Context", ctx);
        if (canvas != nullptr) {
            Call txt(canvas, L"K2_DrawText"), size(canvas, L"K2_TextSize");
            if (font_px_ <= 0) { font_px_ = measure(size, canvas, L"Ag", 1).y; if (font_px_ <= 1) font_px_ = 16; }
            const size_t n = std::min<size_t>(lines.size(), 4);
            const float sc = H_ / 256.f, big = (n > 2 ? 64.f : 84.f) * sc, sub_px = (n > 2 ? 44.f : 56.f) * sc;
            float total = big + (float)(n - 1) * sub_px * 1.1f;
            float y = std::max(6.f, (H_ - total) * 0.5f);
            for (size_t i = 0; i < n; ++i) {
                const float px = i == 0 ? big : sub_px;
                float k = px / font_px_;
                const float wpx = measure(size, canvas, lines[i].c_str(), k).x;
                if (wpx > W_ - 24) k *= (W_ - 24) / wpx;   // too long: shrink to fit
                FStr s{lines[i].c_str(), (int32_t)lines[i].size() + 1, (int32_t)lines[i].size() + 1};
                txt.set(L"RenderFont", font_); txt.set(L"RenderText", s);
                txt.set(L"ScreenPosition", V2{W_ * 0.5f, y}); txt.set(L"Scale", V2{k, k});
                txt.set(L"RenderColor", i == 0 ? LC{1, 1, 1, 1} : LC{0.75f, 0.85f, 1, 1});
                txt.set(L"Kerning", 0.f); txt.set(L"ShadowColor", LC{0, 0, 0, 0}); txt.set(L"ShadowOffset", V2{0, 0});
                txt.set(L"bCentreX", true); txt.set(L"bCentreY", false); txt.set(L"bOutlined", false); txt.set(L"OutlineColor", LC{0, 0, 0, 0});
                txt.run();
                y += (i == 0 ? big : sub_px * 1.1f);
            }
        }
        Call e(krl, L"EndDrawCanvasToRenderTarget");
        e.set(L"WorldContextObject", owner_); e.set(L"Context", ctx);
        e.run();
    }
    // A compass needle: red half towards the card's top, grey half down, the label (N / target) small at the top.
    // The card is then turned so its top points where the needle should. Redrawn only when the label changes.
    void needle(const std::wstring& label) {
        if (!ready() || (needle_ && lines_.size() == 1 && lines_[0] == label)) return;
        needle_ = true; lines_ = {label};
        auto* krl = cdo_of(L"Class /Script/Engine.KismetRenderingLibrary");
        if (!krl) return;
        { Call c(krl, L"ClearRenderTarget2D"); c.set(L"WorldContextObject", owner_); c.set(L"TextureRenderTarget", rt_); c.set(L"ClearColor", bg_); c.run(); }
        Call b(krl, L"BeginDrawCanvasToRenderTarget");
        b.set(L"WorldContextObject", owner_); b.set(L"TextureRenderTarget", rt_);
        b.run();
        API::UObject* canvas = nullptr; b.get(L"Canvas", canvas);
        struct Ctx { void* rt; void* ev; } ctx{}; b.get(L"Context", ctx);
        if (canvas != nullptr) {
            const float cx = W_ * 0.5f, cy = H_ * 0.55f, top = H_ * 0.22f, bot = H_ * 0.92f, hw = W_ * 0.12f;
            Call ln(canvas, L"K2_DrawLine");
            auto line = [&](V2 a, V2 c, float th, LC col) {
                ln.set(L"ScreenPositionA", a); ln.set(L"ScreenPositionB", c); ln.set(L"Thickness", th); ln.set(L"RenderColor", col); ln.run();
            };
            const LC red{0.95f, 0.15f, 0.1f, 1}, grey{0.7f, 0.7f, 0.72f, 1};
            line({cx, cy}, {cx, top}, W_ * 0.05f, red);
            line({cx, top}, {cx - hw, top + hw * 1.3f}, W_ * 0.04f, red);
            line({cx, top}, {cx + hw, top + hw * 1.3f}, W_ * 0.04f, red);
            line({cx, cy}, {cx, bot}, W_ * 0.04f, grey);
            if (font_ != nullptr && !label.empty()) {
                Call txt(canvas, L"K2_DrawText"), size(canvas, L"K2_TextSize");
                if (font_px_ <= 0) { font_px_ = measure(size, canvas, L"Ag", 1).y; if (font_px_ <= 1) font_px_ = 16; }
                float k = H_ * 0.16f / font_px_;
                const float wpx = measure(size, canvas, label.c_str(), k).x;
                if (wpx > W_ - 16) k *= (W_ - 16) / wpx;
                FStr s{label.c_str(), (int32_t)label.size() + 1, (int32_t)label.size() + 1};
                txt.set(L"RenderFont", font_); txt.set(L"RenderText", s);
                txt.set(L"ScreenPosition", V2{cx, H_ * 0.01f}); txt.set(L"Scale", V2{k, k});
                txt.set(L"RenderColor", LC{1, 1, 1, 1});
                txt.set(L"Kerning", 0.f); txt.set(L"ShadowColor", LC{0, 0, 0, 0}); txt.set(L"ShadowOffset", V2{0, 0});
                txt.set(L"bCentreX", true); txt.set(L"bCentreY", false); txt.set(L"bOutlined", false); txt.set(L"OutlineColor", LC{0, 0, 0, 0});
                txt.run();
            }
        }
        Call e(krl, L"EndDrawCanvasToRenderTarget");
        e.set(L"WorldContextObject", owner_); e.set(L"Context", ctx);
        e.run();
    }
    void place(const Frame& f) {
        if (!alive(quad_)) return;
        if (std::fabs(f.w - width_) > 0.2f) build(f.w);
        struct Rot { float pitch, yaw, roll; };
        Call c(quad_, L"K2_SetWorldLocationAndRotation");
        c.set(L"NewLocation", handmesh::V3{f.c.x, f.c.y, f.c.z}); c.set(L"NewRotation", Rot{f.pitch, f.yaw, f.roll}); c.set(L"bTeleport", true);
        c.run();
    }

private:
    struct LC { float r, g, b, a; };
    struct V2 { float x, y; };
    struct FStr { const wchar_t* data; int32_t num, max; };
    template <class T> struct TArr { const T* data; int32_t num, max; };
    API::UObject *owner_ = nullptr, *quad_ = nullptr, *rt_ = nullptr, *mid_ = nullptr, *font_ = nullptr;
    int W_, H_;
    LC bg_{0.03f, 0.035f, 0.045f, 1};
    float width_ = 0, font_px_ = 0;
    bool shown_ = true, needle_ = false;
    std::vector<std::wstring> lines_;
    bool fail(const std::string& w) { last_error = w; return false; }
    V2 measure(Call& size, API::UObject*, const wchar_t* text, float k) {
        const int32_t n = (int32_t)std::wcslen(text) + 1;
        size.set(L"RenderFont", font_); size.set(L"RenderText", FStr{text, n, n}); size.set(L"Scale", V2{k, k});
        V2 r{0, 0};
        if (size.run()) size.get(L"ReturnValue", r);
        return r;
    }
    // Quad in the component's YZ plane, front = +X (as the panel frame: widget right = -Y, up = +Z), both faces.
    void build(float w) {
        width_ = w;
        const float hw = w / 2, hh = w * H_ / W_ / 2;
        std::vector<handmesh::V3> p{{0, hw, hh}, {0, -hw, hh}, {0, -hw, -hh}, {0, hw, -hh}};
        std::vector<handmesh::V3> n(4, handmesh::V3{1, 0, 0});
        std::vector<V2> uv{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        const std::vector<int32_t> tr{0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
        Call c(quad_, L"CreateMeshSection_LinearColor");
        c.set(L"SectionIndex", (int32_t)0);
        c.set(L"Vertices", TArr<handmesh::V3>{p.data(), 4, 4});
        c.set(L"Triangles", TArr<int32_t>{tr.data(), (int32_t)tr.size(), (int32_t)tr.size()});
        c.set(L"Normals", TArr<handmesh::V3>{n.data(), 4, 4});
        c.set(L"UV0", TArr<V2>{uv.data(), 4, 4});
        c.set(L"bCreateCollision", false);
        c.run();
        Call m(quad_, L"SetMaterial"); m.set(L"ElementIndex", (int32_t)0); m.set(L"Material", mid_); m.run();
    }
};

}  // namespace worldui
