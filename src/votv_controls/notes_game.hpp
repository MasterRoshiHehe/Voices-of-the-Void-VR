// VOTV VR: world notes, game side. The text of a held note is printed on the note's own paper instead of only in
// the game's flat reading menu.
//
// How the game does it (dumps): every note, paper, clipboard and notebook is a prop_notebook_C (subclasses
// prop_notebook_paper(_u), prop_notebook_uneditable, prop_papernote_*, prop_unotebook_*). Its pages are `text`
// (Array<Str>, what the player wrote) or, when `uneditable`, `text_u` (Array<Text>, the game's own notes); `page` is
// the open page. E (action 4) calls mainGamemode.enterClipboard -> ui_notebook, which shows notebookText[page] in
// MLET_text with font_note. Nothing draws the text in the world.
// The game's own way to put pictures on paper (prop_paper_drawable): a canvas render target as texture "tex" of
// /Game/materials/basic/mat_paperDraw. Build 1 did that, but mat_paperDraw is BLEND_Masked, two-sided, with only "tex"
// (uasset names), so our white render target covered the paper with a blank sheet (user, 2026-12-01: "looks weird").
// Build 2 printed only the ink with a UCanvas render target, but canvas text never writes alpha (run 03:06), so the
// text was invisible. Now the page is rasterized on the CPU (notes_raster.hpp, stb_truetype, a Windows handwriting
// font) into ink colour + alpha = coverage, packed as PNG and imported with ImportBufferAsTexture2D, shown through the
// engine's Widget3DPassThrough_Translucent (OpacityFromTexture 1), so the note's own paper texture stays visible.
// The quad is a thin ProceduralMeshComponent attached to the note's StaticMesh just above its paper surface. Notes
// within range of the head are printed too (nearest first), not only the held one. Redrawn only on change.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <string>
#include <vector>

#include "menu_panel.hpp"
#include "notes.hpp"
#include "notes_raster.hpp"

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
    int settings_stamp = 0;            // bumped by the plugin when a notes setting changes (forces re-place + redraw)
    std::function<void(const std::string&)> event;

    void tick(double t) {
        if (t - check_t_ < 150) return;
        check_t_ = t;
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (!s.on || pawn == nullptr) { release(); return; }
        if (pawn != owner_) { release(); slots_.clear(); owner_ = pawn; ready_ = false; }
        if (!ready_ && !setup(pawn)) return;
        API::UObject* held = nullptr;
        if (auto** g = pawn->get_property_data<API::UObject*>(L"grabbing_actor")) if (*g && alive(*g) && is_note(*g)) held = *g;
        if (t - scan_t_ > 1000 || held != last_held_) { scan_t_ = t; last_held_ = held; scan(pawn, held); }
        // free slots whose note left the wanted set
        for (auto& sl : slots_) if (sl.note && std::find(want_.begin(), want_.end(), sl.note) == want_.end()) free_slot(sl);
        for (auto* n : want_) {
            Slot* sl = nullptr;
            for (auto& x : slots_) if (x.note == n) sl = &x;
            if (!sl) { for (auto& x : slots_) if (!x.note) { sl = &x; break; } }
            if (!sl && (int)slots_.size() < s.max_shown) { slots_.emplace_back(); sl = &slots_.back(); }
            if (!sl) break;
            if (sl->note != n) { sl->note = n; sl->stamp = -1; sl->key = 0; sl->logged = false; }
            update(*sl, n == held);
        }
    }

    void release() {
        for (auto& sl : slots_) free_slot(sl);
        want_.clear(); last_held_ = nullptr;
    }

private:
    struct Slot {
        API::UObject *note = nullptr, *quad = nullptr, *mid = nullptr;
        size_t key = 0; int stamp = -1; bool shown = true, logged = false;
        float wc = 1, hc = 1;
    };
    std::vector<Slot> slots_;   // never shrinks while the pawn lives (pointers into it stay valid within a tick)
    std::vector<API::UObject*> want_;
    struct TextCache { int page = -1; FTextRaw raw{}; std::wstring text; };
    std::unordered_map<API::UObject*, TextCache> text_cache_;   // per note: text_u converted once per page/text change
    std::string scan_log_;
    API::UObject *owner_ = nullptr, *parent_mat_ = nullptr, *last_held_ = nullptr;
    notesraster::Font font_;
    API::UClass* note_cls_ = nullptr;
    double check_t_ = 0, scan_t_ = 0;
    bool ready_ = false;
    std::string mat_name_;

    void say(const std::string& m) { if (event) event(m); }
    static std::string narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s.push_back(c < 128 ? (char)c : '?'); return s; }
    static std::string name_of(API::UObject* o) { return o ? narrow(o->get_class()->get_fname()->to_string()) : std::string("none"); }
    static API::UObject* krl() { return cdo(L"Class /Script/Engine.KismetRenderingLibrary"); }

    bool is_note(API::UObject* a) {
        if (note_cls_ == nullptr) note_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop_notebook.prop_notebook_C");
        return note_cls_ != nullptr && a->is_a(note_cls_);
    }
    static bool loc(API::UObject* o, const wchar_t* fn, V& out) {
        Call c(o, fn);
        if (!c || !c.run(o)) return false;
        out = c.get<V>(L"ReturnValue"); return true;
    }

    static bool blank(const std::wstring& t) { return t.find_first_not_of(L" \r\n\t") == std::wstring::npos; }

    // Notes to print: the held one, then the nearest within range of the head that have text on their open page, up
    // to max_shown. Blank notes are skipped here: run 03:53 printed one note only, the six slots being taken by the
    // nearest notes whether or not they had any text (blank paper stacks), which update() then just hid.
    void scan(API::UObject* pawn, API::UObject* held) {
        want_.clear();
        if (held) want_.push_back(held);
        V head{};
        auto** cam = pawn->get_property_data<API::UObject*>(L"Camera");
        if (!(cam && *cam && alive(*cam) && loc(*cam, L"K2_GetComponentLocation", head)) && !loc(pawn, L"K2_GetActorLocation", head)) return;
        is_note(pawn);   // resolves note_cls_
        if (!note_cls_) return;
        std::vector<std::pair<float, API::UObject*>> near_list;
        int total = 0, blanks = 0;
        for (auto* o : note_cls_->get_objects_matching(false)) {
            if (!alive(o)) continue;
            ++total;
            if (o == held) continue;
            V p{};
            if (!loc(o, L"K2_GetActorLocation", p)) continue;
            const V d = p - head;
            const float dist = std::sqrt(notes::dot(d, d));
            if (dist > s.range_cm) continue;
            std::wstring t; int pg = 0, pgs = 0;
            read_page(o, t, pg, pgs);
            if (blank(t)) { ++blanks; continue; }
            near_list.push_back({dist, o});
        }
        std::sort(near_list.begin(), near_list.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (auto& [d, o] : near_list) { if ((int)want_.size() >= s.max_shown) break; want_.push_back(o); }
        if (text_cache_.size() > 4 * (size_t)std::max(total, 16)) text_cache_.clear();   // notes destroyed since
        if (s.log) {   // the set as a sentence, only when it changes
            std::string m = "notes: " + std::to_string(total) + " notes in the level; within " + std::to_string((int)s.range_cm) + " cm with text: " + std::to_string(near_list.size()) + ", blank skipped: " + std::to_string(blanks) + "; printing";
            if (held) m += " held " + name_of(held);
            std::string key = m, dists;
            for (size_t i = held ? 1 : 0; i < want_.size(); ++i) {
                char k[32]; snprintf(k, sizeof k, " %p", (void*)want_[i]); key += k;
                for (auto& [d, o] : near_list) if (o == want_[i]) { char b[96]; snprintf(b, sizeof b, " %s@%.0fcm", name_of(o).c_str(), d); dists += b; }
            }
            if (want_.empty()) dists += " none";
            if (key != scan_log_) { scan_log_ = key; say(m + dists); }   // logged when the set changes, not the distances
        }
    }

    // A slot's quad and material are destroyed when its note leaves, and a new note gets fresh ones (make_slot).
    // Marks 2026-12-01 22:16..22:25: of every note printed in a run, only the FIRST one ever showed ink (the computer
    // room note, run 22:14 first draw 22:17:3x); every later one logged "texture made" yet the marks show bare paper,
    // the held 14-char note at 22:25:16 included. Same in runs 03:53 and 04:33 (one working note each). The first note
    // is the only one drawn on a never-reused quad; all later ones reused a quad detached from the previous note and
    // re-attached, re-meshed and re-textured. So reuse is out: every note gets the path that works.
    void free_slot(Slot& sl) {
        if (alive(sl.quad) && alive(owner_)) { Call d(sl.quad, L"K2_DestroyComponent"); d.set({L"Object"}, owner_); d.run(sl.quad); }   // Object = the owning actor (K2_DestroyComponent refuses another)
        else if (alive(sl.quad)) show(sl, false);
        sl.quad = sl.mid = nullptr;
        sl.note = nullptr; sl.stamp = -1; sl.key = 0; sl.shown = false;
    }

    // The open page as the reading menu shows it (ui_notebook.init + clampPages): text_u when uneditable, else text.
    void read_page(API::UObject* note, std::wstring& out, int& page, int& pages) {
        TextCache& tc = text_cache_[note];
        auto* pg = note->get_property_data<int32_t>(L"page");
        auto* un = note->get_property_data<uint8_t>(L"uneditable");
        page = pg ? *pg : 0;
        out.clear(); pages = 0;
        if (un && *un) {
            auto* arr = note->get_property_data<TArr<FTextRaw>>(L"text_u");
            pages = arr ? arr->num : 0;
            if (pages <= 0) return;
            page = std::clamp(page, 0, pages - 1);
            if (page == tc.page && std::memcmp(&arr->data[page], &tc.raw, sizeof tc.raw) == 0) { out = tc.text; return; }
            auto* ktl = cdo(L"Class /Script/Engine.KismetTextLibrary");
            Call c(ktl, L"Conv_TextToString");
            if (!c) return;
            c.set({L"InText"}, arr->data[page]);
            c.run(ktl);
            const FStr r = c.get<FStr>(L"ReturnValue");   // engine-allocated copy, made once per page change
            if (r.data && r.num > 0) out.assign(r.data, r.data + r.num - 1);
            tc.page = page; tc.raw = arr->data[page]; tc.text = out;
        } else {
            auto* arr = note->get_property_data<TArr<FStr>>(L"text");
            pages = arr ? arr->num : 0;
            if (pages <= 0) return;
            page = std::clamp(page, 0, pages - 1);
            const FStr& r = arr->data[page];
            if (r.data && r.num > 0) out.assign(r.data, r.data + r.num - 1);
        }
    }

    void update(Slot& sl, bool held) {
        std::wstring text; int page = 0, pages = 0;
        read_page(sl.note, text, page, pages);
        if (text.find_first_not_of(L" \r\n\t") == std::wstring::npos) { show(sl, false); return; }   // blank: paper as it is
        if (!make_slot(sl)) return;
        if (sl.stamp != settings_stamp) {
            if (!place(sl)) { show(sl, false); sl.note = nullptr; return; }
            sl.stamp = settings_stamp; sl.key = 0;
        }
        const size_t key = std::hash<std::wstring>{}(text) ^ ((size_t)page * 1000003u);
        if (key != sl.key) { draw(sl, text, page, pages, held); sl.key = key; }
        show(sl, true);
    }

    // Once per pawn: material and font.
    bool setup(API::UObject* pawn) {
        owner_ = pawn;
        if (!cdo(L"Class /Script/Engine.KismetRenderingLibrary") || !cdo(L"Class /Script/Engine.KismetMaterialLibrary")) { say("notes: Kismet libraries not found, no world notes"); return false; }
        parent_mat_ = nullptr;
        for (auto* n : {L"MaterialInstanceConstant /Engine/EngineMaterials/Widget3DPassThrough_Translucent.Widget3DPassThrough_Translucent",
                        L"Material /Engine/EngineMaterials/Widget3DPassThrough_Translucent.Widget3DPassThrough_Translucent",
                        L"MaterialInstanceConstant /Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked",
                        L"Material /Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked"}) {
            parent_mat_ = API::get()->find_uobject<API::UObject>(n);
            if (parent_mat_) { mat_name_ = narrow(n); break; }
        }
        if (!parent_mat_) { say("notes: no Widget3DPassThrough translucent or masked material loaded, no world notes"); return false; }
        if (!font_.ok()) for (auto& f : notesraster::windows_fonts()) if (font_.load(f)) break;
        if (!font_.ok()) { say("notes: no font found (tried Inkfree, Segoe Print, Segoe Script, Segoe UI, Arial in the Windows Fonts folder), no world notes"); return false; }
        say("notes: ready, material " + mat_name_ + ", font " + font_.path + " (pages drawn on the CPU, alpha = ink)");
        ready_ = true;
        return true;
    }
    bool make_slot(Slot& sl) {
        if (alive(sl.quad) && alive(sl.mid)) return true;
        sl.quad = sl.mid = nullptr; sl.stamp = -1; sl.key = 0;
        auto* kml = cdo(L"Class /Script/Engine.KismetMaterialLibrary");
        if (!kml) return false;
        {   Call c(kml, L"CreateDynamicMaterialInstance");
            c.set({L"WorldContextObject"}, owner_); c.set({L"Parent"}, parent_mat_);
            c.run(kml); sl.mid = c.get<API::UObject*>(L"ReturnValue"); }
        if (!sl.mid) { say("notes: CreateDynamicMaterialInstance failed"); return false; }
        { Call c(sl.mid, L"SetScalarParameterValue"); c.set({L"ParameterName"}, API::FName(L"OpacityFromTexture")); c.set({L"Value"}, 1.f); c.run(sl.mid); }
        { Call c(sl.mid, L"SetVectorParameterValue"); c.set({L"ParameterName"}, API::FName(L"TintColorAndOpacity")); c.set({L"Value"}, LC{1, 1, 1, 1}); c.run(sl.mid); }
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
        if (cls) {
            Call c(owner_, L"AddComponentByClass");
            Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
            c.set({L"Class"}, (API::UObject*)cls); c.set({L"bManualAttachment"}, true);
            c.set({L"relativeTransform", L"RelativeTransform"}, id); c.set({L"bDeferredFinish"}, false);
            c.run(owner_); sl.quad = c.get<API::UObject*>(L"ReturnValue");
        }
        if (!sl.quad) { say("notes: AddComponentByClass(ProceduralMeshComponent) failed"); return false; }
        { Call a(sl.quad, L"SetCollisionEnabled"); a.set({L"NewType"}, (uint8_t)0); a.run(sl.quad); }
        { Call a(sl.quad, L"SetCastShadow"); a.set({L"NewCastShadow"}, false); a.run(sl.quad); }
        sl.shown = true; show(sl, false);
        return true;
    }

    void show(Slot& sl, bool on) {
        if (!alive(sl.quad) || on == sl.shown) return;
        Call a(sl.quad, L"SetVisibility"); a.set({L"bNewVisibility"}, on); a.set({L"bPropagateToChildren"}, false); a.run(sl.quad);
        sl.shown = on;
    }

    static bool xf_call(API::UObject* lib, const wchar_t* fn, const Xf& x, V in, V& out) {
        Call c(lib, fn);
        if (!c || !c.set({L"T"}, x) || !c.set({L"Location"}, in)) return false;
        c.run(lib); out = c.get<V>(L"ReturnValue"); return true;
    }

    // Frame on the note's mesh, paper surface, quad built and attached.
    // Surface: a complex trace when the mesh has CPU triangles; else, for a flat card (under 1 cm thick), its bounds
    // (run 02:24: prop_notebook_paper_u bounds z 0.3..0.3 but the simple-collision trace hit 0.76, so the text
    // floated 0.46 cm above the paper); else the simple-collision trace (clipboards: board, not the clip); else bounds.
    bool place(Slot& sl) {
        API::UObject* note = sl.note;
        auto** pm = note->get_property_data<API::UObject*>(L"StaticMesh");
        API::UObject* mesh = pm ? *pm : nullptr;
        if (!alive(mesh)) { say("notes: " + name_of(note) + " has no StaticMesh component"); return false; }
        V mn, mx;
        { Call c(mesh, L"GetLocalBounds"); if (!c || !c.run(mesh)) return false; mn = c.get<V>(L"Min"); mx = c.get<V>(L"Max"); }
        if (mx.x - mn.x <= 0 && mx.y - mn.y <= 0) { say("notes: " + name_of(note) + " mesh has empty bounds"); return false; }
        notes::Frame f = notes::frame(mn, mx, s);
        const int n = f.n_axis;
        const V out = notes::axis(n, f.n_sign);
        const float ext_n = notes::comp(mx - mn, n);
        Xf T{};
        { Call c(mesh, L"K2_GetComponentToWorld"); c.run(mesh); T = c.get<Xf>(L"ReturnValue"); }
        const V S{T.s[0], T.s[1], T.s[2]};
        auto* kml = cdo(L"Class /Script/Engine.KismetMathLibrary");
        // Upright on walls (s.upright): a page standing or hanging (face normal under 45 deg from level) whose "up"
        // points down in the world is turned 180 deg. Mark 2026-12-01 23:37:02: the "password: 1111" paper_u on the
        // keypad wall read upside down while the same mesh held in the hand (23:37:57) read upright; the level places
        // that sheet rotated, and the game's reading menu always shows the page upright. Lying and held notes keep the
        // mesh's own layout (the player turns them).
        std::string turned;
        auto upright = [&](notes::Frame& fr, const char* which) {
            if (!s.upright || !kml) return;
            auto dir = [&](V v) { Call c(kml, L"TransformDirection"); V o{}; if (c && c.set({L"T"}, T) && c.set({L"Direction"}, v)) { c.run(kml); o = c.get<V>(L"ReturnValue"); } return o; };
            const V nw = dir(notes::axis(fr.n_axis, fr.n_sign)), uw = dir(fr.up);
            const float nl = std::sqrt(notes::dot(nw, nw)), ul = std::sqrt(notes::dot(uw, uw));
            if (nl < 1e-4f || ul < 1e-4f) return;
            if (std::fabs(nw.z / nl) < 0.7071f && uw.z / ul < 0) {
                fr.right = fr.right * -1; fr.up = fr.up * -1;
                char b[96]; snprintf(b, sizeof b, ", %s turned 180 deg to read upright (page up pointed %.0f deg below level)", which, std::asin(std::clamp(-uw.z / ul, -1.f, 1.f)) * 57.2958f);
                turned += b;
            }
        };
        upright(f, "front");
        const float bound_surf = f.n_sign > 0 ? notes::comp(mx, n) : notes::comp(mn, n);
        float surf = bound_surf;
        std::string how = "bounds";
        V ws, we;
        if (kml && xf_call(kml, L"TransformLocation", T, f.centre + out * (ext_n + 2.f), ws) && xf_call(kml, L"TransformLocation", T, f.centre, we)) {
            for (bool complex : {true, false}) {
                if (!complex && ext_n < 1.f) { how = "bounds (flat card)"; break; }
                Call c(mesh, L"K2_LineTraceComponent");
                if (!c) break;
                c.set({L"TraceStart"}, ws); c.set({L"TraceEnd"}, we); c.set({L"bTraceComplex"}, complex);
                c.set({L"bShowTrace"}, false); c.set({L"bPersistentShowTrace"}, false);
                c.run(mesh);
                if (!c.get<bool>(L"ReturnValue")) continue;
                V lp;
                if (!xf_call(kml, L"InverseTransformLocation", T, c.get<V>(L"HitLocation"), lp)) break;
                surf = notes::comp(lp, n);
                how = complex ? "trace (complex)" : "trace (simple)";
                break;
            }
        }
        auto sc = [&](V axis_v) { for (int i = 0; i < 3; ++i) if (std::fabs(notes::comp(axis_v, i)) > 0.5f) return std::max(1e-3f, std::fabs(notes::comp(S, i))); return 1.f; };
        const float sn = sc(out);
        sl.wc = f.w * sc(f.right); sl.hc = f.h * sc(f.up);
        V c = f.centre;
        (n == 0 ? c.x : n == 1 ? c.y : c.z) = surf + f.n_sign * s.lift_cm / sn;
        const V r = f.right * (f.w / 2), u = f.up * (f.h / 2);
        std::vector<V> p{c - r + u, c + r + u, c + r - u, c - r - u};
        std::vector<V> nn(4, out);
        std::vector<V2> uv{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        std::vector<int32_t> tr{0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};   // both sides
        // The same page on the back face too, laid out to read from that side (s.both_faces). Run 04:33: the held
        // note (prop_notebook_paper_u, 418 chars) was drawn 5 s before it was picked up and kept its quad while held,
        // yet the user saw no text in the hand: the quad sat 0.05 cm over the +Z face only, so a paper held back-side
        // up hides it behind the paper. The read menu has no sides, so either face shows the page.
        if (s.both_faces) {
            notes::Settings s2 = s; s2.flip = !s.flip;
            notes::Frame fb = notes::frame(mn, mx, s2);
            upright(fb, "back");
            const V outb = notes::axis(n, fb.n_sign);
            V cb = fb.centre;   // back surface: the opposite bounds face (flat cards: the same plane, so 0.05 cm under it)
            (n == 0 ? cb.x : n == 1 ? cb.y : cb.z) = (fb.n_sign > 0 ? notes::comp(mx, n) : notes::comp(mn, n)) + fb.n_sign * s.lift_cm / sn;
            const V rb = fb.right * (fb.w / 2), ub = fb.up * (fb.h / 2);
            for (V q : {cb - rb + ub, cb + rb + ub, cb + rb - ub, cb - rb - ub}) p.push_back(q);
            for (int i = 0; i < 4; ++i) { const V2 t = uv[i]; nn.push_back(outb); uv.push_back(t); }
            for (int32_t i : {4, 5, 6, 4, 6, 7, 4, 6, 5, 4, 7, 6}) tr.push_back(i);
        }
        const int32_t nv = (int32_t)p.size();
        {   Call m(sl.quad, L"CreateMeshSection_LinearColor");
            if (!m) { say("notes: CreateMeshSection_LinearColor not found"); return false; }
            m.set({L"SectionIndex"}, (int32_t)0);
            m.set({L"Vertices"}, TArr<V>{p.data(), nv, nv});
            m.set({L"Triangles"}, TArr<int32_t>{tr.data(), (int32_t)tr.size(), (int32_t)tr.size()});
            m.set({L"normals", L"Normals"}, TArr<V>{nn.data(), nv, nv});
            m.set({L"UV0"}, TArr<V2>{uv.data(), nv, nv});
            m.set({L"bCreateCollision"}, false);
            m.run(sl.quad); }
        { Call m(sl.quad, L"SetMaterial"); m.set({L"ElementIndex"}, (int32_t)0); m.set({L"Material"}, sl.mid); m.run(sl.quad); }
        {   Call a(sl.quad, L"K2_AttachToComponent");
            a.set({L"Parent"}, mesh); a.set({L"SocketName"}, API::FName(L"None"));
            a.set({L"LocationRule"}, (uint8_t)0); a.set({L"RotationRule"}, (uint8_t)0); a.set({L"ScaleRule"}, (uint8_t)0);
            a.set({L"bWeldSimulatedBodies"}, false);
            a.run(sl.quad); }
        { Call a(sl.quad, L"SetRelativeTransform"); Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0}; a.set({L"NewTransform"}, id); a.set({L"bSweep"}, false); a.set({L"bTeleport"}, true); a.run(sl.quad); }
        if (s.log && !sl.logged) {
            static const char* ax = "XYZ";
            auto an = [&](V v) { for (int i = 0; i < 3; ++i) { float k = notes::comp(v, i); if (std::fabs(k) > 0.5f) return std::string(k > 0 ? "+" : "-") + ax[i]; } return std::string("?"); };
            V ql{}, ml{};
            const bool got = loc(sl.quad, L"K2_GetComponentLocation", ql) && loc(mesh, L"K2_GetComponentLocation", ml);
            API::UObject* par = nullptr;
            { Call g(sl.quad, L"GetAttachParent"); if (g && g.run(sl.quad)) par = g.get<API::UObject*>(L"ReturnValue"); }
            const V dq = ql - ml;
            char b[900];
            snprintf(b, sizeof b, "notes: fresh quad %s, attached to %s, its origin %.1f cm from the mesh origin%s; printing on %s; paper face %s at %.2f by %s (bounds face %.2f, mesh bounds %.1f..%.1f %.1f..%.1f %.1f..%.1f), text right %s up %s, page %.1f x %.1f cm, %s%s",
                     narrow(sl.quad->get_fname()->to_string()).c_str(), par == mesh ? "the note's StaticMesh" : (par ? name_of(par).c_str() : "nothing"),
                     got ? std::sqrt(notes::dot(dq, dq)) : -1.f, got ? "" : " (location unknown)",
                     name_of(note).c_str(), an(out).c_str(), surf, how.c_str(), bound_surf, mn.x, mx.x, mn.y, mx.y, mn.z, mx.z,
                     an(f.right).c_str(), an(f.up).c_str(), sl.wc, sl.hc, s.both_faces ? "back face too (reads from either side)" : "front face only", turned.c_str());
            say(b);
        }
        return true;
    }

    // The page as a PNG (notes_raster.hpp) imported as a texture (KismetRenderingLibrary::ImportBufferAsTexture2D) and
    // set as the slot material's SlateUI; the material instance keeps it referenced, the old one is left to the GC.
    void draw(Slot& sl, const std::wstring& text, int page, int pages, bool held) {
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        if (!krl || !alive(sl.mid) || !alive(owner_)) return;
        const notesraster::Result r = notesraster::render(font_, text, sl.wc, sl.hc, s);
        const std::vector<uint8_t> png = notesraster::png(r.img);
        Call c(krl, L"ImportBufferAsTexture2D");
        if (!c) { say("notes: ImportBufferAsTexture2D not found"); return; }
        c.set({L"WorldContextObject"}, owner_);
        c.set({L"Buffer"}, TArr<uint8_t>{png.data(), (int32_t)png.size(), (int32_t)png.size()});
        c.run(krl);
        auto* tex = c.get<API::UObject*>(L"ReturnValue");
        if (tex) { Call t(sl.mid, L"SetTextureParameterValue"); t.set({L"ParameterName"}, API::FName(L"SlateUI")); t.set({L"Value"}, tex); t.run(sl.mid); }
        if (s.log && (!sl.logged || !tex)) {
            sl.logged = true;
            char m[320];
            snprintf(m, sizeof m, "notes: drew %s (%s) page %d of %d: %d chars in %d lines at %.2f cm letters%s, %dx%d px, png %d KB, texture %s",
                     name_of(sl.note).c_str(), held ? "held" : "nearby", page + 1, pages, (int)text.size(), r.lines, r.used_cm,
                     r.used_cm < s.text_cm - 1e-3f ? " (shrunk to fit)" : "", r.img.w, r.img.h, (int)(png.size() / 1024), tex ? "made" : "IMPORT FAILED");
            say(m);
        }
    }
};

}  // namespace notesgame
