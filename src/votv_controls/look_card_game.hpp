// VOTV VR: look-at text on the object (3D HUD step 2, method B in docs/HUD-INVENTORY.md). The name and extra text the
// game shows on the flat HUD for the thing you look at (wall clock: weekday + "Day N"; fuel, battery, ...) drawn by the mod
// on a small card at that thing, facing your eyes; the flat copies are made invisible (worldui::HudParts).
//
// Game side (dumps main/mainPlayer LookAtFunction 0EDF..142D, umg/interfaces/ui_UI): the looked-at actor's
// int_player_C.lookAt returns a text; mainPlayer puts it in ui_UI.text_hovertext_bottom (setLeftSideText: shows
// canvas_hovertext_bottomtext when not empty) and the prop's display name in ui_UI.text_hoverItemName (openHovertext:
// canvas_lookatP shown while a usable thing is looked at). lookatBox is moved to the trace hit point each tick (0CAA).
// The mod reads those two texts and the two canvases' visibility (0 Visible, 3 HitTestInvisible, 4 Self... = shown).
// Digital wall clock (objects/clocks clocks_C.lookAt 0000..038F): text = "Day: " + (gamemode.time.Z + 1) + "\n" +
// days[gamemode.daynightCycle.weekDay] (Monday..Sunday). When that text can't be read from the HUD, the mod builds it the
// same way from mainPlayer.lookAtActor (hud3d_look_clock), so the clock always shows day number + weekday in VR.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "hand_mesh.hpp"
#include "world_ui_game.hpp"

namespace worldui {

// The game's look-at square (ui_UI canvas_lookatBounds + its corner images, material inst_squareBorderCorner) drawn as
// corner brackets in the world. Game side (dumps umg/interfaces/ui_UI): ubergraph 02AE..043C sizes canvas_lookatBounds
// to calcSize() each tick and puts canvas_lookatP (the name) at its top-left; calcSize = bpCodeLib::BoundingBox2D(PC,
// hovertextComp) (printedObject_C: BoundingBox2DPoints of its collPoints). openHovertext sets hovertextComp (the
// looked-at component, or player.lookatBox when cursorBox and lookAtBoundsReplace is set) and shows canvas_lookatP only
// while player.lookAtActor is valid and not hidden; the whole square sits in canvas_hideBoundingbox, shown by the game's
// own setting save_settings.hovertext (showBoundingBox). One ProceduralMesh, an 8x8 render target in the corner colour
// on an opaque Widget3DPassThrough material (as the laser in world_ui_game.hpp); mesh rebuilt only when its size changes.
class Brackets {
public:
    std::string last_error;
    bool ensure(API::UObject* pawn) {
        if (alive(mesh_) && alive(mid_) && pawn == owner_) return true;
        mesh_ = rt_ = mid_ = nullptr; owner_ = pawn; shown_ = true; w_ = h_ = th_ = 0;
        if (pawn == nullptr) return fail("no pawn");
        auto* krl = cdo_of(L"Class /Script/Engine.KismetRenderingLibrary");
        auto* kml = cdo_of(L"Class /Script/Engine.KismetMaterialLibrary");
        if (!krl || !kml) return fail("Kismet libraries not found");
        const LC col{1, 1, 1, 1};   // shortcut: the corner images' tint isn't in the dumps (no widget tree), white assumed
        { Call c(krl, L"CreateRenderTarget2D");
          c.set(L"WorldContextObject", pawn); c.set(L"Width", (int32_t)8); c.set(L"Height", (int32_t)8);
          c.set(L"Format", (uint8_t)2); c.set(L"ClearColor", col); c.set(L"bAutoGenerateMipMaps", false);
          if (c.run()) c.get(L"ReturnValue", rt_); }
        if (!rt_) return fail("CreateRenderTarget2D failed");
        { Call c(krl, L"ClearRenderTarget2D"); c.set(L"WorldContextObject", pawn); c.set(L"TextureRenderTarget", rt_); c.set(L"ClearColor", col); c.run(); }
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
            if (c.run()) c.get(L"ReturnValue", mesh_);
        }
        if (!mesh_) return fail("AddComponentByClass(ProceduralMeshComponent) failed");
        { Call a(mesh_, L"SetAbsolute"); a.set(L"bNewAbsoluteLocation", true); a.set(L"bNewAbsoluteRotation", true); a.set(L"bNewAbsoluteScale", true); a.run(); }
        { Call a(mesh_, L"SetCollisionEnabled"); a.set(L"NewType", (uint8_t)0); a.run(); }
        { Call a(mesh_, L"SetCastShadow"); a.set(L"NewCastShadow", false); a.run(); }
        show(false);
        last_error.clear();
        return true;
    }
    void show(bool on) {
        if (!alive(mesh_) || on == shown_) return;
        shown_ = on;
        Call a(mesh_, L"SetVisibility"); a.set(L"bNewVisibility", on); a.set(L"bPropagateToChildren", false); a.run();
    }
    void place(const Frame& f, float th, float arm) {
        if (!alive(mesh_)) return;
        auto off = [](float a, float b) { return std::fabs(a - b) > 0.03f * std::max(b, 1.f); };
        if (off(f.w, w_) || off(f.h, h_) || off(th, th_)) {
            w_ = f.w; h_ = f.h; th_ = th;
            bracket_mesh(f.w, f.h, th, arm, p_, tri_);
            Call c(mesh_, L"CreateMeshSection_LinearColor");
            c.set(L"SectionIndex", (int32_t)0);
            c.set(L"Vertices", TArr<V3>{p_, 32, 32});
            c.set(L"Triangles", TArr<int32_t>{tri_, 96, 96});
            c.set(L"Normals", TArr<V3>{n_, 32, 32});
            c.set(L"UV0", TArr<V2>{uv_, 32, 32});
            c.set(L"bCreateCollision", false);
            c.run();
            Call m(mesh_, L"SetMaterial"); m.set(L"ElementIndex", (int32_t)0); m.set(L"Material", mid_); m.run();
        }
        struct Rot { float pitch, yaw, roll; };
        Call c(mesh_, L"K2_SetWorldLocationAndRotation");
        c.set(L"NewLocation", handmesh::V3{f.c.x, f.c.y, f.c.z}); c.set(L"NewRotation", Rot{f.pitch, f.yaw, f.roll}); c.set(L"bTeleport", true);
        c.run();
    }

private:
    struct LC { float r, g, b, a; };
    struct V2 { float x, y; };
    template <class T> struct TArr { const T* data; int32_t num, max; };
    API::UObject *owner_ = nullptr, *mesh_ = nullptr, *rt_ = nullptr, *mid_ = nullptr;
    bool shown_ = true;
    float w_ = 0, h_ = 0, th_ = 0;
    V3 p_[32]{};
    V3 n_[32] = {{1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0},
                 {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0},
                 {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    V2 uv_[32] = {{0.5f, 0.5f}};
    int32_t tri_[96]{};
    bool fail(const std::string& w) { last_error = w; return false; }
};

struct LookSettings {
    int mode = 0;              // hud3d_look_mode: 0 glow on the pull target (grab), 1 the game's square as 3D corners, 2 both
    float sq_pad = 1;          // hud3d_look_sq_pad: cm added on each side of the 3D square
    float sq_min = 4;          // hud3d_look_sq_min: smallest side of the 3D square, cm
    float sq_thick = 0.004f;   // hud3d_look_sq_thick: corner bar thickness per cm of distance (0.004 = 0.4 cm at 1 m)
    bool on = true;            // hud3d_look: look-at text on a card at the object (off: the flat HUD shows it)
    bool hide_box = true;      // hud3d_look_box: also hide the flat HUD's square around the looked-at thing
    float size = 0.2f;         // hud3d_look_size: card width per cm of distance (0.2 = 20 cm wide at 1 m)
    float min_cm = 8, max_cm = 45;
    float up_cm = 10;          // hud3d_look_up: card above the looked-at point
    float toward_cm = 10;      // hud3d_look_toward: card pulled towards your eyes from that point
    bool clock = true;         // hud3d_look_clock: wall clock day number + weekday built by the mod when the HUD text is empty
};

class LookCard {
public:
    LookSettings s;
    std::function<void(const std::string&)> event;

    void tick(API::UObject* pawn, bool have_eye, handmesh::V3 eye, double t, bool blocked, HudParts& hud) {
        const bool want_hide = s.on;
        hud.set(L"canvas_lookatP", want_hide, "look-at name on a card at the object");
        hud.set(L"canvas_hovertext_bottomtext", want_hide, "look-at text on a card at the object");
        hud.set(L"canvas_lookatBounds", want_hide && s.hide_box, "look-at square hidden (hud3d_look_box)");
        if (!s.on || pawn == nullptr) { card_.show(false); shown_ = false; square(pawn, false, eye, t); return; }
        if (!card_.ensure(pawn)) {
            if (card_.last_error != err_) { err_ = card_.last_error; log("look card: can't draw the card: " + err_); }
            return;
        }
        if (t - read_t_ >= 100) { read_t_ = t; read(pawn); }
        const bool sq = square(pawn, !blocked && have_eye && s.mode != 0, eye, t);
        const bool show = !blocked && have_eye && !lines_.empty() && have_at_;
        if (show != shown_) {
            shown_ = show;
            if (show) log("look card: shown at the looked-at thing: " + HudParts::narrow(join()));
            else log("look card: hidden (" + std::string(blocked ? "menu/typing/computer view" : lines_.empty() ? "nothing with a name or text looked at" : "no look point") + ")");
        } else if (show && lines_ != logged_) log("look card: text now: " + HudParts::narrow(join()));
        logged_ = lines_;
        card_.show(show);
        if (!show) return;
        card_.text(lines_);
        const V3 e{eye.x, eye.y, eye.z};
        V3 to = e - at_;
        const float dist = to.len();
        if (dist > 1.f) to = to * (1.f / dist);
        const V3 c = at_ + to * std::min(s.toward_cm, dist * 0.5f) + V3{0, 0, s.up_cm};
        const float w = std::clamp(dist * s.size, s.min_cm, s.max_cm);
        if (sq) {   // the game puts the name at the square's top-left; here the card sits on the square's top edge
            Frame f = sq_f_;
            const float cw = std::min(w, std::max(sq_f_.w, w * 0.5f)), ch = cw * card_.aspect();
            f.c = sq_f_.c + sq_f_.u * (sq_f_.h * 0.5f + ch * 0.5f + 0.5f);
            f.w = cw; f.h = ch;
            card_.place(f);
        } else card_.place(facing(c, e, w, w * card_.aspect(), true));
    }

private:
    Brackets br_;
    Frame sq_f_;
    bool sq_shown_ = false;
    double sq_t_ = -1e9, sq_log_t_ = -1e9;
    API::UObject* sq_comp_ = nullptr;
    std::string sq_why_;
    // The 3D square: shown only while the game would show its own (canvas_lookatP and canvas_hideBoundingbox shown,
    // isHovertextActive, not disableBoundingBox, hovertextComp valid), around hovertextComp's world bounds. Bounds read
    // 10x a second; the brackets turn to the eyes every tick. True while drawn.
    bool square(API::UObject* pawn, bool want, handmesh::V3 eye, double t) {
        std::string why;
        API::UObject* comp = nullptr;
        if (want) {
            API::UObject* ui = HudParts::player_ui(pawn);
            auto prop = [&](const wchar_t* n) { return grabgame::GrabGlue::obj_prop_pub(ui, n); };
            if (ui == nullptr) why = "no game HUD";
            else if (!shown(prop(L"canvas_lookatP"))) why = "nothing looked at";
            else if (!shown(prop(L"canvas_hideBoundingbox"))) why = "the game's own setting hides its square (hovertext)";
            else if (!ui->get_bool_property(L"isHovertextActive") || ui->get_bool_property(L"disableBoundingBox")) why = "the game has its square off for this thing";
            else if (!alive(comp = prop(L"hovertextComp"))) why = "no looked-at component";
        } else why = s.mode == 0 ? "glow mode" : "menu/typing/computer view or no eyes";
        if (why.empty() && !br_.ensure(pawn)) {
            if (br_.last_error != err_) { err_ = br_.last_error; log("look-at: can't draw the 3D square: " + err_); }
            why = "can't draw";
        }
        if (why.empty() && (comp != box_comp_ || t - sq_t_ >= 100)) {
            sq_t_ = t; box_comp_ = comp;
            V3 o, e; float r = 0;
            Call c(cdo_of(L"Class /Script/Engine.KismetSystemLibrary"), L"GetComponentBounds");
            if (!c.ok() || !c.set(L"Component", comp) || !c.run() || !c.get(L"Origin", o) || !c.get(L"BoxExtent", e) || !c.get(L"SphereRadius", r)) why = "bounds unreadable";
            else { box_o_ = o; box_e_ = e; box_r_ = r; }
        }
        Frame f;
        if (why.empty() && !look_rect(box_o_, box_e_, box_r_, V3{eye.x, eye.y, eye.z}, s.sq_pad, s.sq_min, f)) why = "eyes inside the thing";
        const bool on = why.empty();
        if (on) {
            const float dn = (f.c - V3{eye.x, eye.y, eye.z}).len(), th = std::max(dn * s.sq_thick, 0.05f);
            br_.place(f, th, std::max(th * 4, std::min(f.w, f.h) * 0.2f));
            sq_f_ = f;
        }
        br_.show(on);
        const bool changed = on != sq_shown_ || (on && comp != sq_comp_) || (!on && why != sq_why_);
        if (changed && (t - sq_log_t_ >= 500 || on != sq_shown_)) {   // rate-limited: a new thing at most twice a second
            sq_log_t_ = t;
            char b[220];
            if (on) {
                API::UObject* owner = nullptr;
                { Call g(comp, L"GetOwner"); if (g.run()) g.get(L"ReturnValue", owner); }
                const std::string cls = alive(owner) ? HudParts::narrow(owner->get_class()->get_fname()->to_string()) : std::string("?");
                snprintf(b, sizeof b, "look-at: vanilla corners around %s (%.0f x %.0f cm at %.0f cm)", cls.c_str(), f.w, f.h, (f.c - V3{eye.x, eye.y, eye.z}).len());
            } else snprintf(b, sizeof b, "look-at: no 3D square (%s)", why.c_str());
            if (on || sq_shown_ || s.mode != 0) log(b);
            sq_why_ = why;
            sq_comp_ = comp;
        }
        sq_shown_ = on;
        return on;
    }
    V3 box_o_, box_e_;
    API::UObject* box_comp_ = nullptr;
    float box_r_ = 0;
    Card card_;
    std::vector<std::wstring> lines_, logged_;
    V3 at_;
    bool have_at_ = false, shown_ = false;
    double read_t_ = -1e9;
    std::string err_;
    bool unread_logged_ = false;
    void log(const std::string& m) { if (event) event(m); }
    std::wstring join() const { std::wstring r; for (auto& l : lines_) { if (!r.empty()) r += L" | "; r += l; } return r; }
    static bool shown(API::UObject* w) {
        if (!alive(w)) return false;
        auto* v = w->get_property_data<uint8_t>(L"Visibility");
        return v != nullptr && (*v == 0 || *v == 3 || *v == 4);
    }
    bool clock_logged_ = false;
    // clocks_C.lookAt: "Day: " + (gamemode.time.Z + 1) + newline + weekday. Empty when not looking at the wall clock.
    static std::wstring clock_text(API::UObject* pawn) {
        auto* a = grabgame::GrabGlue::obj_prop_pub(pawn, L"lookAtActor");
        if (!alive(a) || a->get_class()->get_fname()->to_string() != L"clocks_C") return L"";
        auto* gm = grabgame::GrabGlue::obj_prop_pub(pawn, L"GameMode");
        if (!alive(gm)) return L"";
        auto* tm = gm->get_property_data<int32_t>(L"time");   // FIntVector X, Y, Z
        auto* dnc = grabgame::GrabGlue::obj_prop_pub(gm, L"daynightCycle");
        auto* wd = alive(dnc) ? dnc->get_property_data<int32_t>(L"weekDay") : nullptr;
        static const wchar_t* kDays[7] = {L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday", L"Sunday"};
        std::wstring r;
        if (tm != nullptr) r = L"Day: " + std::to_wstring(tm[2] + 1);
        if (wd != nullptr && *wd >= 0 && *wd < 7) r += (r.empty() ? L"" : L"\n") + std::wstring(kDays[*wd]);
        return r;
    }
    void read(API::UObject* pawn) {
        lines_.clear();
        have_at_ = false;
        API::UObject* ui = HudParts::player_ui(pawn);
        if (ui == nullptr) return;
        auto prop = [&](const wchar_t* n) { return grabgame::GrabGlue::obj_prop_pub(ui, n); };
        std::wstring name, extra;
        if (shown(prop(L"canvas_lookatP"))) text_of(prop(L"text_hoverItemName"), L"Text", name);
        if (shown(prop(L"canvas_hovertext_bottomtext"))) text_of(prop(L"text_hovertext_bottom"), L"Text", extra);
        auto trim = [](std::wstring& x) { while (!x.empty() && (x.back() == L' ' || x.back() == L'\n' || x.back() == L'\r')) x.pop_back(); while (!x.empty() && (x[0] == L' ' || x[0] == L'\n')) x.erase(0, 1); };
        trim(name); trim(extra);
        const bool game_text = shown(prop(L"canvas_hovertext_bottomtext"));
        if (game_text && extra.empty()) {
            if (!unread_logged_) { unread_logged_ = true; log("look card: the game shows look-at text but reading it from the HUD gave nothing"); }
        } else if (!extra.empty()) unread_logged_ = false;
        if (extra.empty() && s.clock) {
            std::wstring c = clock_text(pawn);
            if (!c.empty()) {
                if (!clock_logged_) { clock_logged_ = true; log("look card: wall clock looked at, day + weekday built like clocks.lookAt: " + HudParts::narrow(c)); }
                extra = c;
            }
        } else if (!extra.empty()) clock_logged_ = false;
        if (!name.empty()) lines_.push_back(name);
        size_t a = 0;
        while (a <= extra.size() && !extra.empty()) {   // the extra text may hold several lines
            size_t b = extra.find(L'\n', a);
            std::wstring l = extra.substr(a, b == std::wstring::npos ? std::wstring::npos : b - a);
            trim(l);
            if (!l.empty()) lines_.push_back(l);
            if (b == std::wstring::npos) break;
            a = b + 1;
        }
        if (lines_.empty()) { clock_logged_ = false; return; }
        auto* box = grabgame::GrabGlue::obj_prop_pub(pawn, L"lookatBox");
        handmesh::V3 p;
        if (alive(box) && handmesh::HandMeshes::vec_call(box, L"K2_GetComponentLocation", p)) { at_ = {p.x, p.y, p.z}; have_at_ = true; }
    }
};

}  // namespace worldui
