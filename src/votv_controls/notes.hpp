// World notes, the logic (no UEVR): where the text sits on a note's mesh and how a page wraps into lines.
// Game side and the why: notes_game.hpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace notes {

struct V { float x = 0, y = 0, z = 0; };
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float comp(V v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
inline V axis(int i, float s = 1) { V v; (i == 0 ? v.x : i == 1 ? v.y : v.z) = s; return v; }

struct Settings {
    bool on = true;
    float text_cm = 0.95f;     // letter height (world cm)
    float min_text_cm = 0.3f; // shrink long pages down to this
    bool fit = true;          // shrink a long page to fit
    float margin = 0.08f;     // side margins, share of the page width
    float top = 0.10f;        // top margin, share of the page height (clipboard clip)
    int turn = 0;             // text turned in 90 degree steps on the page
    bool mirror = false;      // swap left and right (text read from the wrong side)
    bool flip = false;        // the other face of the paper
    bool both_faces = false;  // the page on the back face too, reading from that side (user 2026-12-01: off, like real paper)
    bool upright = true;      // a standing/hanging page whose up points down is turned 180 deg (wall notes)
    float lift_cm = 0.05f;    // above the paper surface
    float ink = 0.18f;        // ink brightness (0 black)
    float range_cm = 200;     // notes this close to the head show their text without being held
    int max_shown = 6;        // at most this many notes printed at once (nearest first; the held one always)
    bool log = true;
};

// The page frame in the mesh's own space: thinnest bounds axis = paper normal; "up" on the page = the longer of the
// other two (portrait paper), "right" so that the text reads unmirrored from the face we draw on. UE is left-handed:
// seen from outside the face, right x up points INTO the paper (headset run 2026-12-01 02:25: right x up = out read
// mirrored on prop_notebook_paper_u, the user fixed it with Mirror).
struct Frame {
    int n_axis = 2; float n_sign = 1;
    V centre, right, up;   // unit axes (local)
    float w = 0, h = 0;    // local units along right and up (full size, before margins)
};

inline Frame frame(V mn, V mx, const Settings& s) {
    Frame f;
    const V ext = mx - mn;
    int n = 0;
    for (int i = 1; i < 3; ++i) if (comp(ext, i) < comp(ext, n)) n = i;
    const int a = (n + 1) % 3, b = (n + 2) % 3;
    const int up_i = comp(ext, a) >= comp(ext, b) ? a : b, rt_i = up_i == a ? b : a;
    f.n_axis = n; f.n_sign = s.flip ? -1.f : 1.f;
    const V out = axis(n, f.n_sign);
    V up = axis(up_i), right = axis(rt_i);
    float w = comp(ext, rt_i), h = comp(ext, up_i);
    if (dot(cross(right, up), out) > 0) right = right * -1;
    for (int k = 0; k < (((s.turn % 4) + 4) % 4); ++k) {   // turn 90 degrees in the page plane, keeping right x up = out
        const V r = right; right = up * -1; up = r; std::swap(w, h);
    }
    if (s.mirror) right = right * -1;
    f.right = right; f.up = up; f.w = w; f.h = h;
    f.centre = (mn + mx) * 0.5f;
    return f;
}

// Word wrap: '\n' breaks, words over the width are cut. width(s) = drawn width of s in the same unit as max_w.
inline std::vector<std::wstring> wrap(const std::wstring& text, float max_w, const std::function<float(const std::wstring&)>& width) {
    std::vector<std::wstring> out;
    size_t p = 0;
    while (p <= text.size()) {
        size_t e = text.find(L'\n', p);
        if (e == std::wstring::npos) e = text.size();
        std::wstring para = text.substr(p, e - p);
        if (!para.empty() && para.back() == L'\r') para.pop_back();
        std::wstring line;
        size_t i = 0;
        if (para.empty()) out.push_back(L"");
        while (i < para.size()) {
            size_t j = para.find(L' ', i);
            if (j == std::wstring::npos) j = para.size();
            std::wstring word = para.substr(i, j - i);
            std::wstring cand = line.empty() ? word : line + L" " + word;
            if (width(cand) <= max_w || line.empty()) {
                if (line.empty() && width(word) > max_w) {   // one word wider than the page: cut it
                    std::wstring part;
                    for (wchar_t c : word) { if (!part.empty() && width(part + c) > max_w) { out.push_back(part); part.clear(); } part += c; }
                    line = part;
                } else line = cand;
            } else { out.push_back(line); line = word; }
            i = j + 1;
            if (j == para.size()) break;
        }
        if (!line.empty()) out.push_back(line);
        if (e == text.size()) break;
        p = e + 1;
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}

}  // namespace notes
