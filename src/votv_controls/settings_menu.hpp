// In-headset settings menu: rows/pages table, navigation, values, user override file, draw list.
// No UEVR or engine code here (menu_panel.hpp draws it, votv_controls.cpp feeds input and applies changes),
// so settings_menu_test.cpp runs it offline. Design follows the user's Sims 4 VR menu (handoff 2026-11-29):
// left grip + B opens, B/Y back (closes on the first page), right stick up/down picks a row, left/right changes, A presses,
// laser + trigger on rows/arrows/Close. Changes apply live, are saved to the user override file a second after
// the last change, and win over the shipped scripts\votv_controls.txt.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace vmenu {

// ---------------------------------------------------------------- key=value store (shipped + user override)
inline std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string{} : s.substr(a, b - a + 1);
}

struct Store {
    std::vector<std::string> lines;          // shipped file, line by line (comments kept)
    std::map<std::string, std::string> shipped, user;

    static std::map<std::string, std::string> parse(const std::string& text, std::vector<std::string>* keep = nullptr) {
        std::map<std::string, std::string> m;
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (keep) keep->push_back(line);
            const std::string t = trim(line);
            if (t.empty() || t[0] == '#') continue;
            auto eq = t.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = trim(t.substr(0, eq));
            if (!k.empty() && !m.count(k)) m[k] = trim(t.substr(eq + 1));
        }
        return m;
    }
    void load(const std::string& shipped_text, const std::string& user_text) {
        lines.clear();
        shipped = parse(shipped_text, &lines);
        user = parse(user_text);
    }
    bool has(const std::string& k) const { return user.count(k) || shipped.count(k); }
    std::string get(const std::string& k, const std::string& def = {}) const {
        auto u = user.find(k); if (u != user.end()) return u->second;
        auto s = shipped.find(k); if (s != shipped.end()) return s->second;
        return def;
    }
    // Shipped file with user values put in place (each key once, so first-match and last-match readers agree),
    // then user keys the shipped file lacks. "uevr.", "marks." and "haunt." keys go to their own targets, not here.
    std::string merged() const {
        std::string out;
        std::set<std::string> done;
        for (const auto& line : lines) {
            const std::string t = trim(line);
            auto eq = t.find('=');
            if (t.empty() || t[0] == '#' || eq == std::string::npos) { out += line + "\n"; continue; }
            const std::string k = trim(t.substr(0, eq));
            if (done.count(k)) continue;
            done.insert(k);
            out += k + "=" + get(k) + "\n";
        }
        for (const auto& [k, v] : user) {
            if (done.count(k) || k.rfind("uevr.", 0) == 0 || k.rfind("marks.", 0) == 0 || k.rfind("haunt.", 0) == 0) continue;
            out += k + "=" + v + "\n";
        }
        return out;
    }
    std::string user_text() const {
        std::string out = "# VOTV VR: your settings from the in-headset menu (left grip + B). These win over scripts\\votv_controls.txt.\n"
                          "# Written by votv_controls.dll a second after the last change; delete a line to go back to the default.\n";
        for (const auto& [k, v] : user) out += k + "=" + v + "\n";
        return out;
    }
};

inline std::string fmt_num(float v) {   // short, round-trippable value text
    char b[32];
    if (std::fabs(v - std::round(v)) < 1e-4f) snprintf(b, sizeof b, "%d", (int)std::lround(v));
    else { snprintf(b, sizeof b, "%.3f", v); std::string s = b; while (s.back() == '0') s.pop_back(); return s; }
    return b;
}
inline std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == ',') { out.push_back(trim(cur)); cur.clear(); } else cur += c; }
    out.push_back(trim(cur));
    return out;
}

// ---------------------------------------------------------------- rows and pages
enum class Kind { Number, Toggle, Choice, Action, Link, Back, Reset };

enum Action { kActNone = 0, kActSaveDefaults, kActRecentre, kActReplace, kActReloadFiles, kActTearPreview, kActTearRip, kActMaxFood, kActMaxSleep, kActHauntPanic, kActFlashBattery, kActHauntTest = 200 };   // kActHauntTest + i: haunt::kTests[i]

struct Row {
    std::string group, label, key;   // key: votv_controls.txt key, "uevr.<UEVR mod value>", or "marks.<votv_marks.txt key>"
    Kind kind = Kind::Number;
    int comp = -1;                   // >= 0: element of a comma list ("handsp_hold_index=35,55,50")
    float def = 0, min = 0, max = 1, step = 1, shown = 1;
    const char* fmt = "%.0f";
    bool wrap = false;
    std::vector<std::string> choices;   // Choice: names for values 0..n-1
    std::string link;                   // Link: target page group
    std::string tip;
    bool dev = false;
    int action = kActNone;
};

struct Page { std::string group, name, parent; };

// ---------------------------------------------------------------- layout (pixels on the panel texture)
constexpr int kW = 1024, kH = 820;
constexpr int kTitleH = 84, kListTop = 100, kRowH = 52, kShown = 12;
constexpr int kValL = 600, kValR = 980, kArrowW = 50;
constexpr int kCloseL = 860, kCloseR = 1004, kCloseT = 14, kCloseB = 70;
constexpr int kTipTop = kListTop + kRowH * kShown + 6;
constexpr int kCloseRow = -1;

struct Op { int type; float x, y, w, h; uint32_t rgba; std::string text; float size; int align; };   // type 0 box, 1 text; align 0 left 1 centre 2 right
enum Flags { kChanged = 1, kCloseRequested = 2, kRedraw = 4, kAction = 8, kSaveNow = 16 };

class Menu {
public:
    std::vector<Row> rows;
    std::vector<Page> pages;
    Store store;
    bool show_dev = true;
    std::string changed_key;   // last changed key (with kChanged)
    int action = kActNone;     // with kAction

    void add_page(const std::string& group, const std::string& name, const std::string& parent) { pages.push_back({group, name, parent}); }

    bool is_open() const { return open_; }
    void open(double now) {
        open_ = true; dirty_ = true; done_t_ = -1e9; reset_armed_t_ = -1e9;
        std::string g = store.get("vrmenu_page", pages.empty() ? "" : pages[0].group);
        if (page_index(g) < 0) g = pages.empty() ? "" : pages[0].group;
        go(g, store.get("vrmenu_row", ""));
        (void)now;
    }
    void close() { open_ = false; }
    const std::string& page() const { return page_; }

    // Back: up one page, close on the first page. Returns kCloseRequested when it closed.
    int back() {
        const Page* p = find_page(page_);
        if (p == nullptr || p->parent.empty()) { remember(); return kCloseRequested; }
        const std::string from = page_;
        go(p->parent, "");
        select_link_to(from);
        return kRedraw;
    }

    // Stick and A, every frame. Stronger axis wins; edge + repeat (400 ms, then 120 ms, 60 ms after 8 steps).
    int update(float sx, float sy, bool press, double now) {
        now_hint_ = now;
        int out = 0;
        const bool vert = std::fabs(sy) >= std::fabs(sx);
        const float a = vert ? sy : sx;
        int dir = a > 0.6f ? 1 : (a < -0.6f ? -1 : 0);
        if (std::fabs(a) < 0.35f) dir = 0;
        const int axis = dir == 0 ? 0 : (vert ? 1 : 2);
        bool step = false;
        if (axis != axis_ || dir != dir_) { axis_ = axis; dir_ = dir; steps_ = 0; step = dir != 0; next_t_ = now + 400; }
        else if (dir != 0 && now >= next_t_) { step = true; ++steps_; next_t_ = now + (steps_ >= 8 ? 60 : 120); }
        if (step) {
            if (axis == 1) { step_row(-dir); out |= kRedraw; }   // stick up (+y) = previous row
            else out |= change(sel_, dir);
        }
        if (press && !press_was_) out |= sel_ == kCloseRow ? (remember(), kCloseRequested) : change(sel_, 0);
        press_was_ = press;
        if (done_t_ > 0 && now - done_t_ > 1500) { done_t_ = -1e9; out |= kRedraw; }
        if (out) dirty_ = true;
        return out;
    }

    // Laser: u,v in 0..1 from the panel's top-left; hover selects, click presses or steps an arrow.
    int point(float u, float v, bool click) {
        int out = 0;
        const float x = u * kW, y = v * kH;
        const bool on = (u >= 0 && u <= 1 && v >= 0 && v <= 1);
        if (on != cursor_ || std::fabs(x - cx_) > 1 || std::fabs(y - cy_) > 1) dirty_ = true;   // redraw only when the dot moved
        cursor_ = on; cx_ = x; cy_ = y;
        if (!cursor_) { click_was_ = click; return 0; }
        const bool edge = click && !click_was_;
        click_was_ = click;
        if (y >= kCloseT && y <= kCloseB && x >= kCloseL && x <= kCloseR) {
            if (sel_ != kCloseRow) { sel_ = kCloseRow; dirty_ = true; }
            if (edge) { remember(); return kCloseRequested | kRedraw; }
            return 0;
        }
        if (y >= kListTop && y < kListTop + kRowH * kShown) {
            const int vis = (int)((y - kListTop) / kRowH) + top_;
            if (vis < (int)vis_.size()) {
                if (sel_ != vis) { sel_ = vis; dirty_ = true; }
                if (edge) {
                    const Row& r = rows[vis_[vis]];
                    const bool has_arrows = r.kind == Kind::Number || r.kind == Kind::Choice;
                    if (has_arrows && x >= kValL && x < kValL + kArrowW) out |= change(sel_, -1);
                    else if (has_arrows && x > kValR - kArrowW && x <= kValR) out |= change(sel_, 1);
                    else if (!has_arrows) out |= change(sel_, 0);
                }
            }
        }
        if (out) dirty_ = true;
        return out;
    }

    bool dirty() const { return dirty_; }
    // Draw list for the panel (clears dirty).
    std::vector<Op> draw(double now) {
        dirty_ = false;
        std::vector<Op> ops;
        auto box = [&](float x, float y, float w, float h, uint32_t c) { ops.push_back({0, x, y, w, h, c, {}, 0, 0}); };
        auto text = [&](float x, float y, const std::string& s, float size, uint32_t c, int align = 0) { ops.push_back({1, x, y, 0, 0, c, s, size, align}); };
        const uint32_t bg = 0x15181dff, bar = 0x262b33ff, selc = 0x2f5d8aff, fg = 0xe8ecf0ff, dim = 0x8a939eff, acc = 0x7fc4ffff, warn = 0xffb04cff;
        box(0, 0, kW, kH, bg);
        box(0, 0, kW, kTitleH, bar);
        text(24, 22, breadcrumb(), 34, fg);
        box(kCloseL, kCloseT, kCloseR - kCloseL, kCloseB - kCloseT, sel_ == kCloseRow ? selc : 0x3a414bff);
        text((kCloseL + kCloseR) / 2.f, 24, "Close", 30, fg, 1);
        for (int i = 0; i < kShown && top_ + i < (int)vis_.size(); ++i) {
            const int vi = top_ + i;
            const Row& r = rows[vis_[vi]];
            const float y = (float)(kListTop + i * kRowH);
            if (vi == sel_) box(8, y + 2, kW - 16, kRowH - 4, selc);
            text(28, y + 10, r.label, 30, r.kind == Kind::Back ? dim : (r.dev ? warn : fg));
            const std::string val = value_text(r, now);
            if (r.kind == Kind::Number || r.kind == Kind::Choice) {
                text(kValL + kArrowW / 2.f, y + 8, "<", 32, acc, 1);
                text(kValR - kArrowW / 2.f, y + 8, ">", 32, acc, 1);
                text((kValL + kValR) / 2.f, y + 10, val, 30, fg, 1);
            } else if (!val.empty()) {
                text(kValR, y + 10, val, 30, r.kind == Kind::Toggle ? (val == "On" ? acc : dim) : acc, 2);
            }
        }
        if ((int)vis_.size() > kShown) {   // scroll bar
            const float h = (float)kRowH * kShown, th = h * kShown / vis_.size();
            box(kW - 8, kListTop + h * top_ / vis_.size(), 4, th, dim);
        }
        box(0, (float)kTipTop, kW, kH - kTipTop, bar);
        if (sel_ >= 0 && sel_ < (int)vis_.size()) {
            const Row& r = rows[vis_[sel_]];
            std::string tip = r.tip;
            if (r.kind == Kind::Number || r.kind == Kind::Choice || r.kind == Kind::Toggle) {
                const bool is_user = store.user.count(r.key) != 0;
                tip += is_user ? "  (changed by you)" : "";
            }
            wrap_text(tip, 62, [&](int line, const std::string& s) { if (line < 2) text(24, kTipTop + 10 + line * 32.f, s, 26, dim); });
        } else if (sel_ == kCloseRow) text(24, kTipTop + 10.f, "Close the menu (B on the first page does the same).", 26, dim);
        if (cursor_) { box(cx_ - 6, cy_ - 6, 12, 12, 0xffffffff); box(cx_ - 3, cy_ - 3, 6, 6, 0x0a84ffff); }
        return ops;
    }

    // Value of a row as stored (component applied), for the host.
    float number(const Row& r) const {
        std::string v = store.get(r.key, "");
        if (v.empty()) return r.def;
        if (r.comp >= 0) { auto parts = split_csv(v); return r.comp < (int)parts.size() ? (float)atof(parts[r.comp].c_str()) : r.def; }
        return (float)atof(v.c_str());
    }
    const Row* row_for_key(const std::string& k) const { for (auto& r : rows) if (r.key == k) return &r; return nullptr; }
    // Rows whose key is not in either file yet get their default (UEVR rows: what UEVR reports now).
    void set_default(const std::string& key, const std::string& v) { for (auto& r : rows) if (r.key == key && r.comp < 0) r.def = (float)atof(v.c_str()); }

    std::string tip_for_test() const { return sel_ >= 0 && sel_ < (int)vis_.size() ? rows[vis_[sel_]].tip : ""; }
    const Row* selected() const { return sel_ >= 0 && sel_ < (int)vis_.size() ? &rows[vis_[sel_]] : nullptr; }
    int selected_index() const { return sel_; }
    size_t visible_count() const { return vis_.size(); }

private:
    bool open_ = false, dirty_ = true, press_was_ = false, click_was_ = false, cursor_ = false;
    std::string page_;
    std::vector<int> vis_;
    int sel_ = 0, top_ = 0, axis_ = 0, dir_ = 0, steps_ = 0;
    double next_t_ = 0, done_t_ = -1e9, reset_armed_t_ = -1e9;
    float cx_ = 0, cy_ = 0;
    int done_row_ = -1;

    int page_index(const std::string& g) const { for (size_t i = 0; i < pages.size(); ++i) if (pages[i].group == g) return (int)i; return -1; }
    const Page* find_page(const std::string& g) const { int i = page_index(g); return i < 0 ? nullptr : &pages[i]; }

    std::string breadcrumb() const {
        std::vector<std::string> names;
        for (const Page* p = find_page(page_); p != nullptr; p = p->parent.empty() ? nullptr : find_page(p->parent)) names.insert(names.begin(), p->name);
        std::string s;
        for (size_t i = 0; i < names.size(); ++i) s += (i ? " > " : "") + names[i];
        if (s.size() > 44) s = "..." + s.substr(s.size() - 41);
        return s;
    }

    void go(const std::string& g, const std::string& row_label) {
        page_ = g;
        vis_.clear();
        for (int i = 0; i < (int)rows.size(); ++i) if (rows[i].group == g && (show_dev || !rows[i].dev)) vis_.push_back(i);
        sel_ = 0; top_ = 0;
        for (int i = 0; i < (int)vis_.size(); ++i) if (!row_label.empty() && rows[vis_[i]].label == row_label) sel_ = i;
        if (vis_.empty()) sel_ = kCloseRow;
        scroll();
        dirty_ = true;
    }
    void select_link_to(const std::string& g) { for (int i = 0; i < (int)vis_.size(); ++i) if (rows[vis_[i]].kind == Kind::Link && rows[vis_[i]].link == g) { sel_ = i; scroll(); } }
    void remember() {
        store.user["vrmenu_page"] = page_;
        store.user["vrmenu_row"] = (sel_ >= 0 && sel_ < (int)vis_.size()) ? rows[vis_[sel_]].label : "";
    }
    void scroll() {
        if (sel_ < 0) { top_ = 0; return; }
        if (sel_ < top_) top_ = sel_;
        if (sel_ >= top_ + kShown) top_ = sel_ - kShown + 1;
    }
    void step_row(int d) {
        if (vis_.empty()) { sel_ = kCloseRow; return; }
        if (sel_ == kCloseRow) { if (d > 0) sel_ = 0; }
        else {
            sel_ += d;
            if (sel_ < 0) sel_ = kCloseRow;            // up past the first row = Close
            else if (sel_ >= (int)vis_.size()) sel_ = (int)vis_.size() - 1;
        }
        scroll();
    }

    std::string value_text(const Row& r, double now) const {
        char b[64];
        switch (r.kind) {
            case Kind::Number: snprintf(b, sizeof b, r.fmt, number(r) * r.shown); return b;
            case Kind::Toggle: return number(r) != 0 ? "On" : "Off";
            case Kind::Choice: {
                const int i = (int)std::lround(number(r));
                return i >= 0 && i < (int)r.choices.size() ? r.choices[i] : fmt_num((float)i);
            }
            case Kind::Link: {
                int n = 0; for (auto& x : rows) if (x.group == r.link && x.kind != Kind::Back && (show_dev || !x.dev)) ++n;
                return std::to_string(n) + " >";
            }
            case Kind::Action: return (done_row_ >= 0 && &rows[done_row_] == &r && now - done_t_ < 1500) ? "Done" : "Press";
            case Kind::Reset: return (now - reset_armed_t_ < 4000) ? "Press again" : "Press";
            default: return {};
        }
    }

    void set_number(const Row& r, float v) {
        std::string s = fmt_num(v);
        if (r.comp >= 0) {
            auto parts = split_csv(store.get(r.key, ""));
            if ((int)parts.size() <= r.comp) parts.resize(r.comp + 1, "0");
            parts[r.comp] = s;
            s.clear();
            for (size_t i = 0; i < parts.size(); ++i) s += (i ? "," : "") + parts[i];
        }
        store.user[r.key] = s;
        changed_key = r.key;
    }

    int change(int vis, int dir) {
        if (vis < 0 || vis >= (int)vis_.size()) return 0;
        const int ri = vis_[vis];
        const Row& r = rows[ri];
        switch (r.kind) {
            case Kind::Number: {
                if (dir == 0) return 0;
                float v = number(r) + dir * r.step;
                if (r.wrap) { const float span = r.max - r.min; while (v > r.max) v -= span; while (v < r.min) v += span; }
                v = std::clamp(v, r.min, r.max);
                v = std::round(v / r.step) * r.step;   // no drift from float steps
                set_number(r, v);
                return kChanged | kRedraw;
            }
            case Kind::Toggle: set_number(r, number(r) != 0 ? 0.f : 1.f); return kChanged | kRedraw;
            case Kind::Choice: {
                const int n = (int)r.choices.size();
                int i = (int)std::lround(number(r)) + (dir == 0 ? 1 : dir);
                i = ((i % n) + n) % n;
                set_number(r, (float)i);
                return kChanged | kRedraw;
            }
            case Kind::Link: { const std::string g = r.link; go(g, ""); return kRedraw; }
            case Kind::Back: return back();
            case Kind::Action: {
                if (dir != 0) return 0;
                action = r.action; done_row_ = ri; done_t_ = now_hint_;
                return kAction | kRedraw;
            }
            case Kind::Reset: {
                if (dir != 0) return 0;
                if (now_hint_ - reset_armed_t_ < 4000) {
                    std::map<std::string, std::string> keep;
                    for (auto& [k, v] : store.user) if (k.rfind("vrmenu_page", 0) == 0 || k.rfind("vrmenu_row", 0) == 0) keep[k] = v;
                    store.user = keep;
                    reset_armed_t_ = -1e9;
                    changed_key = "*";
                    return kChanged | kRedraw | kSaveNow;
                }
                reset_armed_t_ = now_hint_;
                return kRedraw;
            }
        }
        return 0;
    }

public:
    double now_hint_ = 0;   // host sets the clock before update/point (Action "Done" and Reset arm window)

private:
    template <class F> static void wrap_text(const std::string& s, size_t width, F out) {
        std::istringstream in(s);
        std::string w, line;
        int n = 0;
        while (in >> w) {
            if (!line.empty() && line.size() + 1 + w.size() > width) { out(n++, line); line.clear(); }
            line += (line.empty() ? "" : " ") + w;
        }
        if (!line.empty()) out(n, line);
    }
};

}  // namespace vmenu
