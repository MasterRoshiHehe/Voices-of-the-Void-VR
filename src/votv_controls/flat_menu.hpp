// In-headset settings menu on the flat main-menu screen (UEVR 2D screen mode).
//
// Why (run 2026-12-01_00-34-54): left grip + B in the main menu logged "menu: not in the flat 2D menu screen" six
// times. While UEVR's 2D screen is on, the headset shows the game's flat picture on a quad, so the 3D panel
// (menu_panel.hpp, a mesh near the pawn) can't be seen there. The game's own UI is what that screen shows, so here
// the same draw list (settings_menu.hpp) is drawn as native UMG widgets (Image boxes + TextBlocks) added to the
// visible menu widget's root CanvasPanel: ui_disclaimer_C on the warning screen, else ui_menu_C (dumps:
// umg/interfaces/ui_menu.txt, ui_disclaimer.txt). This is how votv_menu_camera.lua already adds its green cursor dot
// (SpawnObject(Image, WidgetTree) + AddChildToCanvas, ZOrder 10000), so the dot stays on top of this menu.
// Not the panel's render target as an Image brush: canvas drawing leaves that target's alpha 0 (menu_panel.hpp,
// run 18:08), and Slate multiplies by texture alpha, so it would show nothing.
// Pointing: the main-menu cursor is the OS mouse that votv_pointer moves (main-menu cursor offsets included), read
// with WidgetLayoutLibrary.GetMousePositionOnViewport like the Lua dot. The full-size background box is hit-testable,
// so the pointer's own click lands on it and never on a main-menu button behind the settings menu.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "menu_panel.hpp"

namespace vflat {

using namespace uevr;
using vpanel::Call;
using vpanel::V2;
using vpanel::LC;
using vpanel::alive;
using vpanel::cdo;

struct alignas(8) FTextRaw { uint8_t b[24]; };   // FText bytes, copied raw (each SetText keeps one extra reference: a few bytes per changed text)
struct alignas(8) SlateColor { LC c; uint8_t rule; uint8_t pad[7]; void* p0; void* p1; };   // FSlateColor, 0x28 (SlateCore.hpp)
struct alignas(8) FontRaw { uint8_t b[0x58]; };   // FSlateFontInfo, Size at 0x48 (SlateCore.hpp)
static_assert(sizeof(SlateColor) == 0x28 && sizeof(FontRaw) == 0x58, "UE struct sizes");

class Overlay {
public:
    std::string last_error, host_name, last_place;

    bool is_open() const { return root_ != nullptr; }

    // Finds the visible main-menu widget and works out where the menu goes (centred, size_pct of the screen height).
    bool open(float size_pct) {
        close();
        world_ = world();
        if (!world_) return fail("no game world");
        auto* host = find_host();
        if (!host) return fail("no visible main menu widget (ui_menu_C / ui_disclaimer_C)");
        auto* tree = prop(host, L"WidgetTree");
        auto* root = tree ? prop(tree, L"RootWidget") : nullptr;
        if (!root) return fail("main menu widget has no root widget");
        if (name_of(root).rfind("CanvasPanel", 0) != 0) return fail("main menu root is " + name_of(root) + ", not a CanvasPanel");
        auto* wll = cdo(L"Class /Script/UMG.WidgetLayoutLibrary");
        if (!wll) return fail("WidgetLayoutLibrary not found");
        V2 px{0, 0}; float dpi = 1;
        { Call c(wll, L"GetViewportSize"); c.set({L"WorldContextObject"}, world_); if (c.run(wll)) px = c.get<V2>(L"ReturnValue"); }
        { Call c(wll, L"GetViewportScale"); c.set({L"WorldContextObject"}, world_); if (c.run(wll)) dpi = c.get<float>(L"ReturnValue"); }
        if (px.x < 16 || px.y < 16 || dpi <= 0) return fail("viewport size unknown");
        const float vw = px.x / dpi, vh = px.y / dpi;
        const float frac = std::clamp(size_pct, 20.f, 100.f) / 100.f;
        scale_ = std::min(vh * frac / vmenu::kH, vw * 0.98f / vmenu::kW);
        ox_ = (vw - vmenu::kW * scale_) / 2;
        oy_ = (vh - vmenu::kH * scale_) / 2;
        host_ = host; tree_ = tree; root_ = root;
        host_name = name_of(host);
        host_name = host_name.substr(0, host_name.find(' '));
        char b[200];
        snprintf(b, sizeof b, "on the main menu screen (%s), viewport %.0fx%.0f px, dpi %.2f, menu %.0fx%.0f at %.0f,%.0f",
                 host_name.c_str(), px.x, px.y, dpi, vmenu::kW * scale_, vmenu::kH * scale_, ox_, oy_);
        last_place = b;
        return true;
    }

    // The menu widget is still shown (it goes when a level loads or the game hides it).
    bool host_ok() const {
        if (!alive(host_) || !alive(root_)) return false;
        return call_bool(host_, L"IsInViewport") && call_bool(host_, L"IsVisible");
    }

    void close() {
        for (auto* list : {&boxes_, &texts_})
            for (auto& it : *list) if (alive(it.w)) { Call c(it.w, L"RemoveFromParent"); c.run(it.w); }
        boxes_.clear(); texts_.clear();
        host_ = tree_ = root_ = nullptr;
    }

    // Mouse (the main-menu cursor) as menu u/v; false if unknown. Outside the menu gives values outside 0..1.
    bool mouse_uv(float& u, float& v) {
        auto* wll = cdo(L"Class /Script/UMG.WidgetLayoutLibrary");
        if (!wll || !alive(world_)) return false;
        Call c(wll, L"GetMousePositionOnViewport");
        c.set({L"WorldContextObject"}, world_);
        if (!c.run(wll)) return false;
        const V2 m = c.get<V2>(L"ReturnValue");
        u = (m.x - ox_) / (vmenu::kW * scale_);
        v = (m.y - oy_) / (vmenu::kH * scale_);
        return true;
    }

    void draw(const std::vector<vmenu::Op>& ops) {
        if (!host_ok()) return;
        size_t bi = 0, ti = 0;
        int z = 0;
        for (const auto& o : ops) {
            ++z;
            if (o.type == 0) {
                if (bi == boxes_.size() && !add(boxes_, L"Class /Script/UMG.Image")) return;
                box(boxes_[bi], o, bi == 0, z); ++bi;
            } else if (o.type == 1) {
                if (ti == texts_.size() && !add(texts_, L"Class /Script/UMG.TextBlock")) return;
                text(texts_[ti], o, z); ++ti;
            }
        }
        for (; bi < boxes_.size(); ++bi) hide(boxes_[bi]);
        for (; ti < texts_.size(); ++ti) hide(texts_[ti]);
    }

private:
    struct Item {
        API::UObject *w = nullptr, *slot = nullptr;
        bool shown = false;
        int z = -1, vis = -1, font = -1;
        float x = -1e9f, y = -1e9f, sw = -1, sh = -1, ax = -1;
        uint32_t rgba = 0; bool has_rgba = false;
        std::string text; bool has_text = false;
    };
    API::UObject *world_ = nullptr, *host_ = nullptr, *tree_ = nullptr, *root_ = nullptr;
    std::vector<Item> boxes_, texts_;
    float ox_ = 0, oy_ = 0, scale_ = 1, line_per_size_ = 0;

    bool fail(const std::string& why) { last_error = why; return false; }

    static std::string name_of(API::UObject* o) {
        if (!o) return "";
        const std::wstring w = o->get_full_name();
        std::string s; s.reserve(w.size());
        for (wchar_t c : w) s.push_back((char)c);
        return s;
    }
    static API::UObject* prop(API::UObject* o, const wchar_t* name) {
        auto* p = o->get_property_data<API::UObject*>(name);
        return (p && alive(*p)) ? *p : nullptr;
    }
    static bool call_bool(API::UObject* o, const wchar_t* fn) {
        Call c(o, fn);
        return c.run(o) && c.get<bool>(L"ReturnValue");
    }
    static API::UObject* world() {
        auto* eng = API::get()->get_engine();
        auto* gv = eng ? prop(eng, L"GameViewport") : nullptr;
        return gv ? prop(gv, L"World") : nullptr;
    }
    // ui_disclaimer_C (warning screen, on top of everything) wins over ui_menu_C, as in votv_menu_camera.lua.
    static API::UObject* find_host() {
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/UMG.UserWidget");
        if (!cls) return nullptr;
        API::UObject* best = nullptr;
        for (auto* w : cls->get_objects_matching(false)) {
            if (!alive(w)) continue;
            const std::string n = name_of(w);
            const bool disc = n.rfind("ui_disclaimer_C ", 0) == 0, menu = n.rfind("ui_menu_C ", 0) == 0;
            if (!disc && !menu) continue;
            if (!call_bool(w, L"IsInViewport") || !call_bool(w, L"IsVisible")) continue;
            best = w;
            if (disc) break;
        }
        return best;
    }

    bool add(std::vector<Item>& list, const wchar_t* cls_name) {
        auto* gs = cdo(L"Class /Script/Engine.GameplayStatics");
        auto* cls = API::get()->find_uobject<API::UClass>(cls_name);
        if (!gs || !cls || !alive(tree_) || !alive(root_)) return false;
        Call s(gs, L"SpawnObject");
        s.set({L"ObjectClass"}, (API::UObject*)cls); s.set({L"Outer"}, tree_);
        if (!s.run(gs)) return false;
        Item it;
        it.w = s.get<API::UObject*>(L"ReturnValue");
        if (!it.w) return false;
        Call a(root_, L"AddChildToCanvas");
        a.set({L"Content"}, it.w);
        if (!a.run(root_)) return false;
        it.slot = a.get<API::UObject*>(L"ReturnValue");
        if (!it.slot) return false;
        it.shown = true;
        list.push_back(it);
        return true;
    }

    void set_vis(Item& it, int vis) {   // ESlateVisibility: 0 Visible, 1 Collapsed, 3 HitTestInvisible
        if (it.vis == vis) return;
        it.vis = vis;
        Call c(it.w, L"SetVisibility"); c.set({L"InVisibility"}, (uint8_t)vis); c.run(it.w);
    }
    void hide(Item& it) { if (alive(it.w)) set_vis(it, 1); }
    void place(Item& it, float x, float y, int z) {
        if (x != it.x || y != it.y) { it.x = x; it.y = y; Call c(it.slot, L"SetPosition"); c.set({L"InPosition"}, V2{x, y}); c.run(it.slot); }
        if (z != it.z) { it.z = z; Call c(it.slot, L"SetZOrder"); c.set({L"InZOrder"}, (int32_t)(9000 + z)); c.run(it.slot); }   // under the Lua dot (10000)
    }

    void box(Item& it, const vmenu::Op& o, bool background, int z) {
        if (!alive(it.w) || !alive(it.slot)) return;
        place(it, ox_ + o.x * scale_, oy_ + o.y * scale_, z);
        const float w = o.w * scale_, h = o.h * scale_;
        if (w != it.sw || h != it.sh) { it.sw = w; it.sh = h; Call c(it.slot, L"SetSize"); c.set({L"InSize"}, V2{w, h}); c.run(it.slot); }
        if (!it.has_rgba || it.rgba != o.rgba) {
            it.has_rgba = true; it.rgba = o.rgba;
            Call c(it.w, L"SetColorAndOpacity"); c.set({L"InColorAndOpacity"}, vpanel::lc(o.rgba)); c.run(it.w);
        }
        set_vis(it, background ? 0 : 3);   // the background takes the pointer's click; the rest never does
    }

    void text(Item& it, const vmenu::Op& o, int z) {
        if (!alive(it.w) || !alive(it.slot)) return;
        if (it.ax < 0) { Call c(it.slot, L"SetAutoSize"); c.set({L"InbAutoSize"}, true); c.run(it.slot); }
        const float ax = o.align * 0.5f;
        if (ax != it.ax) { it.ax = ax; Call c(it.slot, L"SetAlignment"); c.set({L"InAlignment"}, V2{ax, 0}); c.run(it.slot); }
        if (!it.has_text || it.text != o.text) {
            it.has_text = true; it.text = o.text;
            auto* ktl = cdo(L"Class /Script/Engine.KismetTextLibrary");
            if (ktl) {
                const std::wstring w(o.text.begin(), o.text.end());
                Call s(ktl, L"Conv_StringToText");
                s.set({L"InString"}, vpanel::FStr{w.c_str(), (int32_t)w.size() + 1, (int32_t)w.size() + 1});
                if (s.run(ktl)) {
                    const FTextRaw t = s.get<FTextRaw>(L"ReturnValue");
                    Call c(it.w, L"SetText"); c.set({L"InText"}, t); c.run(it.w);
                }
            }
        }
        // Font size: o.size is the line height in menu pixels (menu_panel.hpp scales LargeFont to it). The TextBlock's
        // line height per font point is measured once (layout prepass of the first text) and reused.
        if (line_per_size_ <= 0) measure(it);
        const int want = std::max(4, (int)std::lround(o.size * scale_ / line_per_size_));
        if (want != it.font) {
            it.font = want;
            if (auto* f = it.w->get_property_data<FontRaw>(L"Font")) {
                FontRaw nf = *f;
                *(int32_t*)(nf.b + 0x48) = want;
                Call c(it.w, L"SetFont"); c.set({L"InFontInfo"}, nf); c.run(it.w);
            }
        }
        if (!it.has_rgba || it.rgba != o.rgba) {
            it.has_rgba = true; it.rgba = o.rgba;
            SlateColor sc{vpanel::lc(o.rgba), 0, {}, nullptr, nullptr};   // ColorUseRule 0 = UseColor_Specified
            Call c(it.w, L"SetColorAndOpacity"); c.set({L"InColorAndOpacity"}, sc); c.run(it.w);
        }
        place(it, ox_ + o.x * scale_, oy_ + o.y * scale_, z);
        set_vis(it, 3);
    }

    void measure(Item& it) {
        auto* f = it.w->get_property_data<FontRaw>(L"Font");
        const int32_t size = f ? *(const int32_t*)(f->b + 0x48) : 0;
        line_per_size_ = 1.5f;   // fallback (Roboto: line about 1.17 em, 1 pt = 96/72 px), kept if the measure fails
        if (size <= 0) return;
        { Call c(it.w, L"ForceLayoutPrepass"); c.run(it.w); }
        Call d(it.w, L"GetDesiredSize");
        if (!d.run(it.w)) return;
        const V2 s = d.get<V2>(L"ReturnValue");
        if (s.y > 1 && s.y < size * 4.f) line_per_size_ = s.y / size;
    }
};

}  // namespace vflat
