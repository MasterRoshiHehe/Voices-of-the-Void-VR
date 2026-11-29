// In-headset settings menu, the engine side: a flat panel in the world plus a laser beam on the pointing hand.
//
// Why not an OpenXR quad layer (the Sims 4 mod's way): under UEVR 1.05 a plugin can't add compositor layers, and
// UEVR's own framework texture is only shown while UEVR's menu is open. So the panel is drawn the way the game
// draws its own in-world screens (dumps: objects/panelBase uses a WidgetComponent with the game material
// Widget3DPassThrough_noFIlt, param SlateUI): a ProceduralMeshComponent quad with a dynamic instance of a
// Widget3DPassThrough material whose SlateUI texture is a canvas render target. The draw list (settings_menu.hpp)
// is painted into that target with UCanvas K2_DrawTexture / K2_DrawText (KismetRenderingLibrary
// Begin/EndDrawCanvasToRenderTarget), only when it changed. Being part of the scene it is stereo-correct and works
// the same on OpenXR and SteamVR; it is world-fixed where it was opened (never follows the head).
//
// Every call goes through reflection (UFunction + parameter offsets by name), no struct guessing except the
// plain UE types (FVector, FVector2D, FLinearColor, FTransform, FString, FName).
#pragma once

#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "uevr/Plugin.hpp"
#include "hand_mesh.hpp"
#include "settings_menu.hpp"

namespace vpanel {

using namespace uevr;
using handmesh::V3;

struct V2 { float x, y; };
struct LC { float r, g, b, a; };
struct Rot { float pitch, yaw, roll; };
struct alignas(16) Xf { float q[4]; float t[3]; float p0; float s[3]; float p1; };
struct FStr { const wchar_t* data; int32_t num, max; };
template <class T> struct TArr { const T* data; int32_t num, max; };

inline LC lc(uint32_t rgba) { return {((rgba >> 24) & 255) / 255.f, ((rgba >> 16) & 255) / 255.f, ((rgba >> 8) & 255) / 255.f, (rgba & 255) / 255.f}; }

// One reflected call: parameters written by name at their own offsets.
struct Call {
    API::UFunction* fn = nullptr;
    std::vector<uint8_t> buf;
    Call(API::UObject* o, const wchar_t* name) {
        if (o == nullptr) return;
        for (API::UStruct* c = o->get_class(); c != nullptr && fn == nullptr; c = c->get_super()) fn = c->find_function(name);
        if (fn) buf.assign(std::max(512, fn->get_properties_size() + 64), 0);
    }
    explicit operator bool() const { return fn != nullptr; }
    template <class T> bool set(std::initializer_list<const wchar_t*> names, const T& v) {
        if (!fn) return false;
        for (auto* n : names) if (auto* p = fn->find_property(n)) { std::memcpy(buf.data() + p->get_offset(), &v, sizeof(T)); return true; }
        return false;
    }
    template <class T> T get(const wchar_t* name) const {
        T v{};
        if (fn) if (auto* p = fn->find_property(name)) std::memcpy(&v, buf.data() + p->get_offset(), sizeof(T));
        return v;
    }
    bool run(API::UObject* o) { if (!fn || o == nullptr) return false; o->process_event(fn, buf.data()); return true; }
};

inline API::UObject* cdo(const wchar_t* cls) {
    auto* c = API::get()->find_uobject<API::UClass>(cls);
    return c ? c->get_class_default_object() : nullptr;
}
inline bool alive(API::UObject* o) { return o != nullptr && API::UObjectHook::exists(o); }

class Panel {
public:
    std::string last_error;
    std::string font_name, material_name;

    bool ready() const { return alive(quad_) && alive(rt_) && alive(beam_) && alive(head_); }

    // Creates (or re-creates after a level change) the render targets, materials, quad and beam on the pawn.
    bool ensure(API::UObject* pawn, int beam_hand) {
        if (ready() && pawn == owner_) { if (beam_hand != beam_hand_) attach_beam(beam_hand); return true; }
        quad_ = beam_ = head_ = rt_ = beam_rt_ = mid_ = beam_mid_ = nullptr;
        owner_ = pawn;
        if (pawn == nullptr) return fail("no pawn");
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        auto* kml = cdo(L"Class /Script/Engine.KismetMaterialLibrary");
        if (!krl || !kml) return fail("Kismet libraries not found");
        rt_ = make_rt(krl, pawn, vmenu::kW, vmenu::kH, lc(0x15181dff));
        beam_rt_ = make_rt(krl, pawn, 8, 8, lc(0x7fc4ffff));
        if (!rt_ || !beam_rt_) return fail("CreateRenderTarget2D failed");
        {   Call c(krl, L"ClearRenderTarget2D");
            c.set({L"WorldContextObject"}, pawn); c.set({L"TextureRenderTarget"}, beam_rt_); c.set({L"ClearColor"}, lc(0x7fc4ffff)); c.run(krl); }
        API::UObject* parent = nullptr;
        for (auto* n : {L"Material /Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque",
                        L"Material /Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked",
                        L"Material /Engine/EngineMaterials/Widget3DPassThrough_Translucent.Widget3DPassThrough_Translucent",
                        L"Material /Game/materials/basic/Widget3DPassThrough_noFIlt.Widget3DPassThrough_noFIlt"}) {
            parent = API::get()->find_uobject<API::UObject>(n);
            if (parent) { material_name = narrow(n); break; }
        }
        if (!parent) return fail("no Widget3DPassThrough material loaded");
        mid_ = make_mid(kml, pawn, parent, rt_);
        beam_mid_ = make_mid(kml, pawn, parent, beam_rt_);
        if (!mid_ || !beam_mid_) return fail("CreateDynamicMaterialInstance failed");
        quad_ = add_mesh(pawn);
        beam_ = add_mesh(pawn);
        // Head: a scene component UEVR drives to the HMD (motion controller state hand 2), as votv_hands.lua does for
        // the flashlight glare. Run 2026-11-29_18-56-46: the stereo view callback's eye data were unusable (eyes
        // 17.8 m apart, yaw 0), so the panel landed out of sight on every open.
        head_ = add_mesh(pawn, L"Class /Script/Engine.SceneComponent");
        if (head_) if (auto* s = API::UObjectHook::get_or_add_motion_controller_state(head_)) { s->set_hand(2); s->set_permanent(true); }
        if (!quad_ || !beam_) return fail("AddComponentByClass(ProceduralMeshComponent) failed");
        for (auto* c : {quad_, beam_}) {
            { Call a(c, L"SetAbsolute"); a.set({L"bNewAbsoluteLocation"}, true); a.set({L"bNewAbsoluteRotation"}, true); a.set({L"bNewAbsoluteScale"}, true); if (c == quad_) a.run(c); }
            { Call a(c, L"SetCollisionEnabled"); a.set({L"NewType"}, (uint8_t)0); a.run(c); }
            { Call a(c, L"SetCastShadow"); a.set({L"NewCastShadow"}, false); a.run(c); }
            if (auto* bs = c->get_property_data<float>(L"BoundsScale")) *bs = 4.f;
        }
        build_quad(62);
        build_beam(50);
        attach_beam(beam_hand);
        set_visible(false, false);
        if (auto* eng = API::get()->get_engine()) {
            for (auto* n : {L"LargeFont", L"MediumFont", L"SmallFont"}) {
                auto* pf = eng->get_property_data<API::UObject*>(n);
                if (pf && *pf) { font_ = *pf; font_name = narrow(n); break; }
            }
        }
        font_px_ = 0;
        last_error.clear();
        return true;
    }

    void set_visible(bool panel, bool beam) {
        if (alive(quad_) && panel != quad_vis_) { vis(quad_, panel); quad_vis_ = panel; }
        if (alive(beam_) && beam != beam_vis_) { vis(beam_, beam); beam_vis_ = beam; }
    }

    // Panel in front of the head (yaw only): dist ahead, down below eye level, right sideways; tilt leans the top away.
    void place(const V3& head, float yaw_deg, float dist, float down, float right, float width, float tilt) {
        if (!alive(quad_)) return;
        if (std::fabs(width - width_) > 0.01f) build_quad(width);
        const float y = yaw_deg * 3.14159265f / 180.f;
        const V3 f{std::cos(y), std::sin(y), 0}, r{-std::sin(y), std::cos(y), 0}, up{0, 0, 1};
        c_ = head + f * dist + r * right + up * (-down);
        const float t = tilt * 3.14159265f / 180.f;
        r_ = r;                                     // panel right as seen by the player
        u_ = up * std::cos(t) + f * std::sin(t);    // panel up (tilted away for tilt > 0)
        n_ = (f * -std::cos(t)) + up * std::sin(t); // towards the player
        Call c(quad_, L"K2_SetWorldLocationAndRotation");
        c.set({L"NewLocation"}, c_);
        c.set({L"NewRotation"}, Rot{tilt, yaw_deg + 180.f, 0});   // local X = towards the player
        c.set({L"bTeleport"}, true);
        c.run(quad_);
        V3 got{};
        handmesh::HandMeshes::vec_call(quad_, L"K2_GetComponentLocation", got);
        char b[256];
        snprintf(b, sizeof b, "head %.0f %.0f %.0f yaw %.0f, panel wanted %.0f %.0f %.0f, panel at %.0f %.0f %.0f, %.0fx%.0f cm, quad section %s, beam section %s",
                 head.x, head.y, head.z, yaw_deg, c_.x, c_.y, c_.z, got.x, got.y, got.z, width_, height_, quad_ok_ ? "ok" : "FAILED", beam_ok_ ? "ok" : "FAILED");
        last_place = b;
    }
    std::string last_place;

    // Beam ray (pointing hand) against the panel: u,v from the top-left, distance in cm.
    // Head location and yaw (deg): the HMD-driven component, or the pawn's game camera if UEVR doesn't move it.
    bool head(V3& loc, float& yaw, std::string& src) {
        V3 fwd{};
        API::UObject* c = nullptr;
        if (alive(head_)) {
            V3 a{};
            handmesh::HandMeshes::vec_call(head_, L"K2_GetComponentLocation", loc);
            if (alive(owner_) && handmesh::HandMeshes::vec_call(owner_, L"K2_GetActorLocation", a)) {
                const V3 d = loc - a;
                if (d.dot(d) > 1.f) { c = head_; src = "HMD component"; }
            }
        }
        if (c == nullptr && alive(owner_)) {
            auto* pc = owner_->get_property_data<API::UObject*>(L"Camera");
            if (pc && alive(*pc)) { c = *pc; src = "game camera"; handmesh::HandMeshes::vec_call(c, L"K2_GetComponentLocation", loc); }
        }
        if (c == nullptr || !handmesh::HandMeshes::vec_call(c, L"GetForwardVector", fwd)) return false;
        if (fwd.x * fwd.x + fwd.y * fwd.y < 1e-6f) return false;
        yaw = std::atan2(fwd.y, fwd.x) * 180.f / 3.14159265f;
        return true;
    }

    bool beam_location(V3& out) { return alive(beam_) && handmesh::HandMeshes::vec_call(beam_, L"K2_GetComponentLocation", out); }

    bool hit(float& u, float& v, float& dist) {
        if (!alive(beam_)) return false;
        V3 p, d;
        if (!handmesh::HandMeshes::vec_call(beam_, L"K2_GetComponentLocation", p) || !handmesh::HandMeshes::vec_call(beam_, L"GetForwardVector", d)) return false;
        const float dn = d.dot(n_);
        if (dn > -1e-4f) return false;   // pointing away or parallel
        const float t = (c_ - p).dot(n_) / dn;
        if (t < 0 || t > 500) return false;
        const V3 h = p + d * t, rel = h - c_;
        u = 0.5f + rel.dot(r_) / width_;
        v = 0.5f - rel.dot(u_) / height_;
        dist = t;
        return u >= -0.05f && u <= 1.05f && v >= -0.05f && v <= 1.05f;
    }

    void set_beam_length(float cm) {
        cm = std::clamp(cm, 2.f, 500.f);
        if (std::fabs(cm - beam_len_) > 0.5f) build_beam(cm);
    }

    void draw(const std::vector<vmenu::Op>& ops) {
        auto* krl = cdo(L"Class /Script/Engine.KismetRenderingLibrary");
        if (!krl || !alive(rt_) || !alive(owner_)) return;
        Call b(krl, L"BeginDrawCanvasToRenderTarget");
        b.set({L"WorldContextObject"}, owner_); b.set({L"TextureRenderTarget"}, rt_);
        b.run(krl);
        auto* canvas = b.get<API::UObject*>(L"Canvas");
        struct Ctx { void* rt; void* ev; } ctx = b.get<Ctx>(L"Context");
        if (canvas != nullptr) {
            Call box(canvas, L"K2_DrawTexture"), txt(canvas, L"K2_DrawText"), size(canvas, L"K2_TextSize");
            if (font_px_ <= 0 && size && font_) { font_px_ = measure(size, canvas, L"Ag", 1).y; if (font_px_ <= 1) font_px_ = 16; }
            for (const auto& o : ops) {
                if (o.type == 0 && box) {
                    box.set({L"RenderTexture"}, (API::UObject*)nullptr);
                    box.set({L"ScreenPosition"}, V2{o.x, o.y}); box.set({L"ScreenSize"}, V2{o.w, o.h});
                    box.set({L"CoordinatePosition"}, V2{0, 0}); box.set({L"CoordinateSize"}, V2{1, 1});
                    box.set({L"RenderColor"}, lc(o.rgba)); box.set({L"BlendMode"}, (uint8_t)0);
                    box.set({L"Rotation"}, 0.f); box.set({L"PivotPoint"}, V2{0.5f, 0.5f});
                    box.run(canvas);
                } else if (o.type == 1 && txt && font_ != nullptr) {
                    std::wstring w(o.text.begin(), o.text.end());
                    const float k = o.size / font_px_;
                    float x = o.x;
                    if (o.align == 2 && size) x -= measure(size, canvas, w.c_str(), k).x;
                    FStr s{w.c_str(), (int32_t)w.size() + 1, (int32_t)w.size() + 1};
                    txt.set({L"RenderFont"}, font_); txt.set({L"RenderText"}, s);
                    txt.set({L"ScreenPosition"}, V2{x, o.y}); txt.set({L"Scale"}, V2{k, k});
                    txt.set({L"RenderColor"}, lc(o.rgba)); txt.set({L"Kerning"}, 0.f);
                    txt.set({L"ShadowColor"}, LC{0, 0, 0, 0}); txt.set({L"ShadowOffset"}, V2{0, 0});
                    txt.set({L"bCentreX"}, o.align == 1); txt.set({L"bCentreY"}, false);
                    txt.set({L"bOutlined"}, false); txt.set({L"OutlineColor"}, LC{0, 0, 0, 0});
                    txt.run(canvas);
                }
            }
        }
        Call e(krl, L"EndDrawCanvasToRenderTarget");
        e.set({L"WorldContextObject"}, owner_); e.set({L"Context"}, ctx);
        e.run(krl);
    }

    float font_px() const { return font_px_; }

private:
    API::UObject *owner_ = nullptr, *quad_ = nullptr, *beam_ = nullptr, *head_ = nullptr, *rt_ = nullptr, *beam_rt_ = nullptr, *mid_ = nullptr, *beam_mid_ = nullptr, *font_ = nullptr;
    bool quad_vis_ = true, beam_vis_ = true;
    int beam_hand_ = -1;
    bool quad_ok_ = false, beam_ok_ = false;
    float width_ = 0, height_ = 0, beam_len_ = 0, font_px_ = 0;
    V3 c_{}, r_{0, 1, 0}, u_{0, 0, 1}, n_{-1, 0, 0};

    bool fail(const std::string& why) { last_error = why; return false; }
    static std::string narrow(const wchar_t* w) { std::string s; for (; *w; ++w) s.push_back((char)*w); return s; }

    V2 measure(Call& size, API::UObject* canvas, const wchar_t* text, float k) {
        const int32_t n = (int32_t)std::wcslen(text) + 1;
        size.set({L"RenderFont"}, font_); size.set({L"RenderText"}, FStr{text, n, n}); size.set({L"Scale"}, V2{k, k});
        if (!size.run(canvas)) return {0, 0};
        return size.get<V2>(L"ReturnValue");
    }

    API::UObject* make_rt(API::UObject* krl, API::UObject* ctx, int w, int h, LC clear) {
        Call c(krl, L"CreateRenderTarget2D");
        c.set({L"WorldContextObject"}, ctx); c.set({L"Width"}, (int32_t)w); c.set({L"Height"}, (int32_t)h);
        c.set({L"Format"}, (uint8_t)2);   // RTF_RGBA8
        c.set({L"ClearColor"}, clear); c.set({L"bAutoGenerateMipMaps"}, false);
        if (!c.run(krl)) return nullptr;
        return c.get<API::UObject*>(L"ReturnValue");
    }
    API::UObject* make_mid(API::UObject* kml, API::UObject* ctx, API::UObject* parent, API::UObject* tex) {
        Call c(kml, L"CreateDynamicMaterialInstance");
        c.set({L"WorldContextObject"}, ctx); c.set({L"Parent"}, parent);
        if (!c.run(kml)) return nullptr;
        auto* mid = c.get<API::UObject*>(L"ReturnValue");
        if (!mid) return nullptr;
        Call t(mid, L"SetTextureParameterValue");
        t.set({L"ParameterName"}, API::FName(L"SlateUI")); t.set({L"Value"}, tex); t.run(mid);
        Call tint(mid, L"SetVectorParameterValue");
        tint.set({L"ParameterName"}, API::FName(L"TintColorAndOpacity")); tint.set({L"Value"}, LC{1, 1, 1, 1}); tint.run(mid);
        // Run 18:08: panel "opened" twice but was not seen. Canvas drawing into a render target leaves the alpha
        // channel 0 (or inverted), so a material taking opacity from the texture shows nothing: take it from the tint.
        Call op(mid, L"SetScalarParameterValue");
        op.set({L"ParameterName"}, API::FName(L"OpacityFromTexture")); op.set({L"Value"}, 0.f); op.run(mid);
        Call back(mid, L"SetVectorParameterValue");
        back.set({L"ParameterName"}, API::FName(L"BackColor")); back.set({L"Value"}, LC{0.08f, 0.09f, 0.11f, 1}); back.run(mid);
        return mid;
    }
    API::UObject* add_mesh(API::UObject* pawn, const wchar_t* cls_name = L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent") {
        auto* cls = API::get()->find_uobject<API::UClass>(cls_name);
        if (!cls) return nullptr;
        Call c(pawn, L"AddComponentByClass");
        Xf id{{0, 0, 0, 1}, {0, 0, 0}, 0, {1, 1, 1}, 0};
        c.set({L"Class"}, (API::UObject*)cls); c.set({L"bManualAttachment"}, true);
        c.set({L"relativeTransform", L"RelativeTransform"}, id); c.set({L"bDeferredFinish"}, false);
        if (!c.run(pawn)) return nullptr;
        return c.get<API::UObject*>(L"ReturnValue");
    }
    static void vis(API::UObject* c, bool on) {
        Call a(c, L"SetVisibility"); a.set({L"bNewVisibility"}, on); a.set({L"bPropagateToChildren"}, false); a.run(c);
    }
    void attach_beam(int hand) {
        beam_hand_ = hand;
        if (auto* s = API::UObjectHook::get_or_add_motion_controller_state(beam_)) { s->set_hand((uint32_t)hand); s->set_permanent(true); }
    }

    // Two-sided mesh section (both triangle orders), vertices in the component's own space (cm).
    bool section(API::UObject* comp, API::UObject* mat, const std::vector<V3>& p, const std::vector<V3>& n, const std::vector<V2>& uv, const std::vector<int32_t>& tris) {
        std::vector<int32_t> both;
        for (size_t i = 0; i + 2 < tris.size(); i += 3) both.insert(both.end(), {tris[i], tris[i + 1], tris[i + 2], tris[i], tris[i + 2], tris[i + 1]});
        Call c(comp, L"CreateMeshSection_LinearColor");
        if (!c) return false;
        c.set({L"SectionIndex"}, (int32_t)0);
        c.set({L"Vertices"}, TArr<V3>{p.data(), (int32_t)p.size(), (int32_t)p.size()});
        c.set({L"Triangles"}, TArr<int32_t>{both.data(), (int32_t)both.size(), (int32_t)both.size()});
        c.set({L"normals", L"Normals"}, TArr<V3>{n.data(), (int32_t)n.size(), (int32_t)n.size()});
        c.set({L"UV0"}, TArr<V2>{uv.data(), (int32_t)uv.size(), (int32_t)uv.size()});
        c.set({L"bCreateCollision"}, false);
        c.run(comp);
        Call m(comp, L"SetMaterial"); m.set({L"ElementIndex"}, (int32_t)0); m.set({L"Material"}, mat); m.run(comp);
        return true;
    }
    void build_quad(float width) {
        width_ = width; height_ = width * vmenu::kH / vmenu::kW;
        const float w = width / 2, h = height_ / 2;
        // local X towards the player; local +Y is the player's left (component yaw = player yaw + 180), so u = 0 there
        std::vector<V3> p{{0, w, h}, {0, -w, h}, {0, -w, -h}, {0, w, -h}};
        std::vector<V3> n(4, V3{1, 0, 0});
        std::vector<V2> uv{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        quad_ok_ = section(quad_, mid_, p, n, uv, {0, 1, 2, 0, 2, 3});
    }
    void build_beam(float len) {
        beam_len_ = len;
        const float t = 0.2f;   // half thickness (cm)
        std::vector<V3> p;
        for (float x : {0.f, len}) for (float y : {-t, t}) for (float z : {-t, t}) p.push_back({x, y, z});
        std::vector<V3> n(8, V3{0, 0, 1});
        std::vector<V2> uv(8, V2{0.5f, 0.5f});
        // box faces: 0..3 at x=0, 4..7 at x=len; index = xi*4 + yi*2 + zi
        std::vector<int32_t> tr{0, 1, 3, 0, 3, 2,  4, 6, 7, 4, 7, 5,  0, 4, 5, 0, 5, 1,  2, 3, 7, 2, 7, 6,  0, 2, 6, 0, 6, 4,  1, 5, 7, 1, 7, 3};
        beam_ok_ = section(beam_, beam_mid_, p, n, uv, tr);
    }
};

}  // namespace vpanel
