// VOTV VR: world notes, game side. The text of a held note is printed on the note's own paper instead of only in
// the game's flat reading menu.
//
// How the game does it (dumps): every note, paper, clipboard and notebook is a prop_notebook_C (subclasses
// prop_notebook_paper(_u), prop_notebook_uneditable, prop_papernote_*, prop_unotebook_*). Its pages are `text`
// (Array<Str>, what the player wrote) or, when `uneditable`, `text_u` (Array<Text>, the game's own notes); `page` is
// the open page. E (action 4) calls mainGamemode.enterClipboard -> ui_notebook, which shows notebookText[page] in
// MLET_text with font_note. Nothing draws the text in the world.
// The game's own way to put pictures on paper (prop_paper_drawable): a canvas render target set as texture
// parameter "tex" of a dynamic instance of /Game/materials/basic/mat_paperDraw (lit, so the paper is as dark as the
// room). We do the same on a thin ProceduralMeshComponent quad attached to the note's StaticMesh just above its
// paper surface (found by a line trace against that mesh, else its bounds), drawn with font_note. Redrawn only when
// the note, its page, its text or a setting changes.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "menu_panel.hpp"
#include "notes.hpp"

namespace notesgame {
using namespace uevr;
using vpanel::Call;
using vpanel::alive;
using vpanel::cdo;
using vpanel::LC;
using vpanel::V2;
using vpanel::FStr;
using vpanel::TArr;
using vpanel::Xf;
using notes::V;

struct FTextRaw { uint8_t b[24]; };   // FText: TSharedRef<ITextData> (16) + uint32 flags, padded

class NoteGlue {
public:
    notes::Settings s;
    int settings_stamp = 0;            // bumped by the plugin when a setting changes (forces a redraw)
    std::function<void(const std::string&)> event;

    void tick(double t) {
        if (t - check_t_ < 150) return;
        check_t_ = t;
        API::UObject* pawn = API::get()->get_local_pawn(0);
        API::UObject* note = nullptr;
        if (s.on && pawn != nullptr) {
            auto** g = pawn->get_property_data<API::UObject*>(L"grabbing_actor");
            if (g && *g && alive(*g) && is_note(*g)) note = *g;
        }
        if (note == nullptr) { release(); return; }
        std::wstring text; int page = 0, pages = 0;
        read_page(note, text, page, pages);
        if (text.find_first_not_of(L" \r\n\t") == std::wstring::npos) {   // blank page: leave the paper as it is
            if (shown_ && log_blank_ != note) { log_blank_ = note; say("notes: " + name_of(note) + " page " + std::to_string(page + 1) + " is blank, nothing drawn"); }
            hide();
            return;
        }
        if (!ensure(pawn)) return;
        const size_t key = std::hash<std::wstring>{}(text) ^ ((size_t)page * 1000003u) ^ ((size_t)settings_stamp * 7919u);
        if (note != note_ || settings_stamp != placed_stamp_) {
            if (!place(note)) { hide(); return; }
            placed_stamp_ = settings_stamp;
            drawn_key_ = 0;
        }
        if (key != drawn_key_) { draw(note, text, page, pages); drawn_key_ = key; }
        show(true);
    }

    void release() {
        if (note_ != nullptr && alive(quad_)) {
            Call d(quad_, L"K2_DetachFromComponent");
            d.set({L"LocationRule"}, (uint8_t)1); d.set({L"RotationRule"}, (uint8_t)1); d.set({L"ScaleRule"}, (uint8_t)1); d.set({L"bCallModify"}, false);
            d.run(quad_);
            if (s.log) say("notes: let go of " + name_of(note_) + ", text hidden");
        }
        note_ = nullptr; log_blank_ = nullptr;
        hide();
    }

private:
    API::UObject *owner_ = nullptr, *quad_ = nullptr, *rt_ = nullptr, *mid_ = nullptr, *font_ = nullptr, *note_ = nullptr, *log_blank_ = nullptr;
    API::UClass* note_cls_ = nullptr;
    API::UObject* cache_note_ = nullptr;
    int cache_page_ = -1;
    FTextRaw cache_raw_{};
    std::wstring cache_text_;
    double check_t_ = 0;
    bool shown_ = true, paper_mat_ = false;
    int placed_stamp_ = -1;
    size_t drawn_key_ = 0;
    notes::Frame f_;
    float wc_ = 1, hc_ = 1;   // quad size in world cm (right, up)
    std::string mat_name_, font_name_, surface_how_;
    static constexpr int kRes = 1024;

    void say(const std::string& m) { if (event) event(m); }
    static std::string narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s.push_back(c < 128 ? (char)c : '?'); return s; }
    static std::string name_of(API::UObject* o) { return o ? narrow(o->get_class()->get_fname()->to_string()) : std::string("none"); }

    bool is_note(API::UObject* a) {
        if (note_cls_ == nullptr) note_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop_notebook.prop_notebook_C");
        return note_cls_ != nullptr && a->is_a(note_cls_);
    }

    // The open page as the reading menu shows it (ui_notebook.init + clampPages): text_u when uneditable, else text.
    void read_page(API::UObject* note, std::wstring& out, int& page, int& pages) {
        auto* pg = note->get_property_data<int32_t>(L"page");
        auto* un = note->get_property_data<uint8_t>(L"uneditable");
        page = pg ? *pg : 0;
        out.clear();
        if (un && *un) {
            auto* arr = note->get_property_data<TArr<FTextRaw>>(L"text_u");
            pages = arr ? arr->num : 0;
            if (pages <= 0) return;
            page = std::clamp(page, 0, pages - 1);
            if (note == cache_note_ && page == cache_page_ && std::memcmp(&arr->data[page], &cache_raw_, sizeof cache_raw_) == 0) { out = cache_text_; return; }
            auto* ktl = cdo(L"Class /Script/Engine.KismetTextLibrary");
            Call c(ktl, L"Conv_TextToString");
            if (!c) return;
            c.set({L"InText"}, arr->data[page]);
            c.run(ktl);
            const FStr r = c.get<FStr>(L"ReturnValue");   // engine-allocated copy, a few hundred bytes once per change
            if (r.data && r.num > 0) out.assign(r.data, r.data + r.num - 1);
            cache_note_ = note; cache_page_ = page; cache_raw_ = arr->data[page]; cache_text_ = out;   // converted once, not every check
        } else {
            auto* arr = note->get_property_data<TArr<FStr>>(L"text");
            pages = arr ? arr->num : 0;
            if (pages <= 0) return;
            page = std::clamp(page, 0, pages - 1);
            const FStr& r = arr->data[page];
            if (r.data && r.num > 0) out.assign(r.data, r.data + r.num - 1);
        }
    }

    bool ensure(API::UObject* pawn) {
        if (pawn == owner_ && alive(quad_) && alive(rt_) && alive(mid_)) return true;
        owner_ = pawn; quad_ = rt_ = mid_ = nullptr; note_ = nullptr;
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        auto* kml = cdo(L"Class /Script/Engine.KismetMaterialLibrary");
        if (!krl || !kml) { say("notes: Kismet libraries not found, no world notes"); return false; }
        {   Call c(krl, L"CreateRenderTarget2D");
            c.set({L"WorldContextObject"}, pawn); c.set({L"Width"}, (int32_t)kRes); c.set({L"Height"}, (int32_t)kRes);
            c.set({L"Format"}, (uint8_t)2); c.set({L"ClearColor"}, LC{1, 1, 1, 1}); c.set({L"bAutoGenerateMipMaps"}, false);
            c.run(krl); rt_ = c.get<API::UObject*>(L"ReturnValue"); }
        if (!rt_) { say("notes: CreateRenderTarget2D failed"); return false; }
        API::UObject* parent = API::get()->find_uobject<API::UObject>(L"Material /Game/materials/basic/mat_paperDraw.mat_paperDraw");
        paper_mat_ = parent != nullptr;
        mat_name_ = paper_mat_ ? "mat_paperDraw (the game's drawable paper, lit)" : "";
        if (!parent) for (auto* n : {L"Material /Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque",
                                     L"Material /Game/materials/basic/Widget3DPassThrough_noFIlt.Widget3DPassThrough_noFIlt"}) {
            parent = API::get()->find_uobject<API::UObject>(n);
            if (parent) { mat_name_ = narrow(n) + " (fallback, unlit: glows in the dark)"; break; }
        }
        if (!parent) { say("notes: no paper material loaded, no world notes"); return false; }
        {   Call c(kml, L"CreateDynamicMaterialInstance");
            c.set({L"WorldContextObject"}, pawn); c.set({L"Parent"}, parent);
            c.run(kml); mid_ = c.get<API::UObject*>(L"ReturnValue"); }
        if (!mid_) { say("notes: CreateDynamicMaterialInstance failed"); return false; }
        {   Call c(mid_, L"SetTextureParameterValue");
            c.set({L"ParameterName"}, API::FName(paper_mat_ ? L"tex" : L"SlateUI")); c.set({L"Value"}, rt_); c.run(mid_); }
        if (!paper_mat_) {
            Call op(mid_, L"SetScalarParameterValue");
            op.set({L"ParameterName"}, API::FName(L"OpacityFromTexture")); op.set({L"Value"}, 0.f); op.run(mid_);
        }
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
        if (cls) {
            Call c(pawn, L"AddComponentByClass");
            Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
            c.set({L"Class"}, (API::UObject*)cls); c.set({L"bManualAttachment"}, true);
            c.set({L"relativeTransform", L"RelativeTransform"}, id); c.set({L"bDeferredFinish"}, false);
            c.run(pawn); quad_ = c.get<API::UObject*>(L"ReturnValue");
        }
        if (!quad_) { say("notes: AddComponentByClass(ProceduralMeshComponent) failed"); return false; }
        { Call a(quad_, L"SetCollisionEnabled"); a.set({L"NewType"}, (uint8_t)0); a.run(quad_); }
        { Call a(quad_, L"SetCastShadow"); a.set({L"NewCastShadow"}, false); a.run(quad_); }
        font_ = API::get()->find_uobject<API::UObject>(L"Font /Game/main/fonts/font_note.font_note");
        font_name_ = font_ ? "font_note" : "";
        if (!font_) if (auto* eng = API::get()->get_engine()) for (auto* n : {L"MediumFont", L"SmallFont"}) {
            auto* pf = eng->get_property_data<API::UObject*>(n);
            if (pf && *pf) { font_ = *pf; font_name_ = narrow(n) + " (font_note not loaded)"; break; }
        }
        shown_ = true; hide();
        say("notes: ready, material " + mat_name_ + ", font " + font_name_);
        return true;
    }

    void show(bool on) {
        if (!alive(quad_) || on == shown_) return;
        Call a(quad_, L"SetVisibility"); a.set({L"bNewVisibility"}, on); a.set({L"bPropagateToChildren"}, false); a.run(quad_);
        shown_ = on;
    }
    void hide() { show(false); }

    static bool xf_call(API::UObject* lib, const wchar_t* fn, const Xf& x, V in, V& out) {
        Call c(lib, fn);
        if (!c || !c.set({L"T"}, x) || !c.set({L"Location"}, in)) return false;
        c.run(lib); out = c.get<V>(L"ReturnValue"); return true;
    }

    // Frame on the note's mesh, surface height by a trace from outside the drawn face, quad built and attached.
    bool place(API::UObject* note) {
        auto** pm = note->get_property_data<API::UObject*>(L"StaticMesh");
        API::UObject* mesh = pm ? *pm : nullptr;
        if (!alive(mesh)) { say("notes: " + name_of(note) + " has no StaticMesh component"); return false; }
        V mn, mx;
        { Call c(mesh, L"GetLocalBounds"); if (!c || !c.run(mesh)) return false; mn = c.get<V>(L"Min"); mx = c.get<V>(L"Max"); }
        if (mx.x - mn.x <= 0 && mx.y - mn.y <= 0) { say("notes: " + name_of(note) + " mesh has empty bounds"); return false; }
        f_ = notes::frame(mn, mx, s);
        const int n = f_.n_axis;
        const V out = notes::axis(n, f_.n_sign);
        const float ext_n = notes::comp(mx - mn, n);
        Xf T{};
        { Call c(mesh, L"K2_GetComponentToWorld"); c.run(mesh); T = c.get<Xf>(L"ReturnValue"); }
        const V S{T.s[0], T.s[1], T.s[2]};
        auto* kml = cdo(L"Class /Script/Engine.KismetMathLibrary");
        float surf = f_.n_sign > 0 ? notes::comp(mx, n) : notes::comp(mn, n);
        surface_how_ = "bounds";
        V ws, we;
        if (kml && xf_call(kml, L"TransformLocation", T, f_.centre + out * (ext_n + 2.f), ws) && xf_call(kml, L"TransformLocation", T, f_.centre, we)) {
            for (bool complex : {true, false}) {
                Call c(mesh, L"K2_LineTraceComponent");
                if (!c) break;
                c.set({L"TraceStart"}, ws); c.set({L"TraceEnd"}, we); c.set({L"bTraceComplex"}, complex);
                c.set({L"bShowTrace"}, false); c.set({L"bPersistentShowTrace"}, false);
                c.run(mesh);
                if (!c.get<bool>(L"ReturnValue")) continue;
                V hl, loc;
                hl = c.get<V>(L"HitLocation");
                if (!xf_call(kml, L"InverseTransformLocation", T, hl, loc)) break;
                surf = notes::comp(loc, n);
                surface_how_ = complex ? "trace (complex)" : "trace (simple)";
                break;
            }
        }
        auto sc = [&](V axis_v) { for (int i = 0; i < 3; ++i) if (std::fabs(notes::comp(axis_v, i)) > 0.5f) return std::max(1e-3f, std::fabs(notes::comp(S, i))); return 1.f; };
        const float sn = sc(out);
        wc_ = f_.w * sc(f_.right); hc_ = f_.h * sc(f_.up);
        V c = f_.centre;
        (n == 0 ? c.x : n == 1 ? c.y : c.z) = surf + f_.n_sign * s.lift_cm / sn;
        const V r = f_.right * (f_.w / 2), u = f_.up * (f_.h / 2);
        std::vector<V> p{c - r + u, c + r + u, c + r - u, c - r - u};
        std::vector<V> nn(4, out);
        std::vector<V2> uv{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        std::vector<int32_t> tr{0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};   // both sides
        {   Call m(quad_, L"CreateMeshSection_LinearColor");
            if (!m) { say("notes: CreateMeshSection_LinearColor not found"); return false; }
            m.set({L"SectionIndex"}, (int32_t)0);
            m.set({L"Vertices"}, TArr<V>{p.data(), 4, 4});
            m.set({L"Triangles"}, TArr<int32_t>{tr.data(), (int32_t)tr.size(), (int32_t)tr.size()});
            m.set({L"normals", L"Normals"}, TArr<V>{nn.data(), 4, 4});
            m.set({L"UV0"}, TArr<V2>{uv.data(), 4, 4});
            m.set({L"bCreateCollision"}, false);
            m.run(quad_); }
        { Call m(quad_, L"SetMaterial"); m.set({L"ElementIndex"}, (int32_t)0); m.set({L"Material"}, mid_); m.run(quad_); }
        {   Call a(quad_, L"K2_AttachToComponent");
            a.set({L"Parent"}, mesh); a.set({L"SocketName"}, API::FName(L"None"));
            a.set({L"LocationRule"}, (uint8_t)0); a.set({L"RotationRule"}, (uint8_t)0); a.set({L"ScaleRule"}, (uint8_t)0);
            a.set({L"bWeldSimulatedBodies"}, false);
            a.run(quad_); }
        { Call a(quad_, L"SetRelativeTransform"); Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0}; a.set({L"NewTransform"}, id); a.set({L"bSweep"}, false); a.set({L"bTeleport"}, true); a.run(quad_); }
        note_ = note;
        if (s.log) {
            static const char* ax = "XYZ";
            auto an = [&](V v) { for (int i = 0; i < 3; ++i) { float k = notes::comp(v, i); if (std::fabs(k) > 0.5f) return std::string(k > 0 ? "+" : "-") + ax[i]; } return std::string("?"); };
            char b[400];
            snprintf(b, sizeof b, "notes: holding %s; paper face %s (surface %.2f by %s, mesh bounds %.1f..%.1f %.1f..%.1f %.1f..%.1f), text right %s up %s, page %.1f x %.1f cm (turn %d, mirror %d, flip %d)",
                     name_of(note).c_str(), an(out).c_str(), surf, surface_how_.c_str(), mn.x, mx.x, mn.y, mx.y, mn.z, mx.z,
                     an(f_.right).c_str(), an(f_.up).c_str(), wc_, hc_, s.turn, s.mirror ? 1 : 0, s.flip ? 1 : 0);
            say(b);
        }
        return true;
    }

    void draw(API::UObject* note, const std::wstring& text, int page, int pages) {
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        if (!krl || !alive(rt_) || !alive(owner_)) return;
        {   Call c(krl, L"ClearRenderTarget2D");
            c.set({L"WorldContextObject"}, owner_); c.set({L"TextureRenderTarget"}, rt_); c.set({L"ClearColor"}, LC{1, 1, 1, 1}); c.run(krl); }
        Call b(krl, L"BeginDrawCanvasToRenderTarget");
        b.set({L"WorldContextObject"}, owner_); b.set({L"TextureRenderTarget"}, rt_);
        b.run(krl);
        auto* canvas = b.get<API::UObject*>(L"Canvas");
        struct Ctx { void* rt; void* ev; } ctx = b.get<Ctx>(L"Context");
        int lines_n = 0; float used_cm = s.text_cm;
        if (canvas != nullptr && font_ != nullptr) {
            Call txt(canvas, L"K2_DrawText"), size(canvas, L"K2_TextSize");
            auto measure = [&](const std::wstring& w, float kx, float ky) -> V2 {
                const int32_t nch = (int32_t)w.size() + 1;
                size.set({L"RenderFont"}, font_); size.set({L"RenderText"}, FStr{w.c_str(), nch, nch}); size.set({L"Scale"}, V2{kx, ky});
                if (!size.run(canvas)) return {0, 0};
                return size.get<V2>(L"ReturnValue");
            };
            float font_px = measure(L"Ag", 1, 1).y;
            if (font_px <= 1) font_px = 16;
            const float ppx = kRes / std::max(1.f, wc_), ppy = kRes / std::max(1.f, hc_);   // RT pixels per world cm
            const float x0 = kRes * s.margin, max_w = kRes * (1 - 2 * s.margin);
            const float y0 = kRes * s.top, max_h = kRes * (1 - s.top) - kRes * s.margin * wc_ / std::max(1.f, hc_);
            std::vector<std::wstring> lines;
            float kx = 1, ky = 1, lh = 0;
            for (float cm = s.text_cm;; cm *= 0.9f) {
                used_cm = cm;
                kx = cm * ppx / font_px; ky = cm * ppy / font_px; lh = font_px * ky * 1.2f;
                lines = notes::wrap(text, max_w, [&](const std::wstring& w) { return measure(w, kx, ky).x; });
                if (!s.fit || lines.size() * lh <= max_h || cm * 0.9f < s.min_text_cm) break;
            }
            const LC ink{s.ink, s.ink, s.ink * 1.1f, 1};
            for (size_t i = 0; i < lines.size(); ++i) {
                const float y = y0 + i * lh;
                if (y + lh > kRes) break;
                const std::wstring& w = lines[i];
                if (w.empty()) continue;
                const int32_t nch = (int32_t)w.size() + 1;
                txt.set({L"RenderFont"}, font_); txt.set({L"RenderText"}, FStr{w.c_str(), nch, nch});
                txt.set({L"ScreenPosition"}, V2{x0, y}); txt.set({L"Scale"}, V2{kx, ky});
                txt.set({L"RenderColor"}, ink); txt.set({L"Kerning"}, 0.f);
                txt.set({L"ShadowColor"}, LC{0, 0, 0, 0}); txt.set({L"ShadowOffset"}, V2{0, 0});
                txt.set({L"bCentreX"}, false); txt.set({L"bCentreY"}, false);
                txt.set({L"bOutlined"}, false); txt.set({L"OutlineColor"}, LC{0, 0, 0, 0});
                txt.run(canvas);
                ++lines_n;
            }
        }
        Call e(krl, L"EndDrawCanvasToRenderTarget");
        e.set({L"WorldContextObject"}, owner_); e.set({L"Context"}, ctx);
        e.run(krl);
        if (s.log) {
            char m[200];
            snprintf(m, sizeof m, "notes: drew %s page %d of %d: %d chars in %d lines at %.2f cm letters%s",
                     name_of(note).c_str(), page + 1, pages, (int)text.size(), lines_n, used_cm, used_cm < s.text_cm - 1e-3f ? " (shrunk to fit)" : "");
            say(m);
        }
    }
};

}  // namespace notesgame
