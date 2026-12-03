// World notes: the page drawn on the CPU into an RGBA image (ink colour, alpha = ink coverage) and packed as a PNG,
// which the game side hands to KismetRenderingLibrary::ImportBufferAsTexture2D. No UEVR, no engine: testable offline.
//
// Why the CPU: build 2 drew with UCanvas into a render target, but canvas text never writes the alpha channel
// (run 2026-12-01 03:06: background alpha 0, box check 255 on a 255 target, and the user saw no text at all with a
// target cleared to alpha 0). A translucent quad needs alpha = ink, so the page is rasterized here with
// stb_truetype (public domain / MIT, src/third_party) from a handwriting font that ships with Windows.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "notes.hpp"

#ifndef STB_TRUETYPE_IMPLEMENTATION
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#endif
#include "../third_party/stb_truetype.h"

namespace notesraster {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};

class Font {
public:
    std::string path;
    bool load(const std::string& p) {
        std::ifstream f(p, std::ios::binary);
        if (!f) return false;
        data_.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (data_.empty() || !stbtt_InitFont(&info_, data_.data(), stbtt_GetFontOffsetForIndex(data_.data(), 0))) { data_.clear(); return false; }
        int a, d, g; stbtt_GetFontVMetrics(&info_, &a, &d, &g);
        ascent_ = a; descent_ = d; gap_ = g;
        path = p;
        return true;
    }
    bool ok() const { return !data_.empty(); }
    // Scale so that the font's ascent-descent box is `px` pixels tall.
    float scale(float px) const { return stbtt_ScaleForPixelHeight(&info_, px); }
    float width(const std::wstring& s, float sc) const {
        float x = 0;
        for (size_t i = 0; i < s.size(); ++i) {
            int adv, lsb; stbtt_GetCodepointHMetrics(&info_, (int)s[i], &adv, &lsb);
            x += adv * sc;
            if (i + 1 < s.size()) x += sc * stbtt_GetCodepointKernAdvance(&info_, (int)s[i], (int)s[i + 1]);
        }
        return x;
    }
    float line_px(float sc) const { return (ascent_ - descent_ + gap_) * sc; }
    float ascent_px(float sc) const { return ascent_ * sc; }
    // Coverage of one line into `cov` (w x h, max-combined), baseline at y.
    void draw(std::vector<uint8_t>& cov, int w, int h, const std::wstring& s, float x, float y, float sc) const {
        std::vector<uint8_t> g;
        for (size_t i = 0; i < s.size(); ++i) {
            const int cp = (int)s[i];
            int adv, lsb; stbtt_GetCodepointHMetrics(&info_, cp, &adv, &lsb);
            const float sx = x - std::floor(x);
            int x0, y0, x1, y1;
            stbtt_GetCodepointBitmapBoxSubpixel(&info_, cp, sc, sc, sx, 0, &x0, &y0, &x1, &y1);
            const int gw = x1 - x0, gh = y1 - y0;
            if (gw > 0 && gh > 0) {
                g.assign((size_t)gw * gh, 0);
                stbtt_MakeCodepointBitmapSubpixel(&info_, g.data(), gw, gh, gw, sc, sc, sx, 0, cp);
                const int ox = (int)std::floor(x) + x0, oy = (int)std::lround(y) + y0;
                for (int r = 0; r < gh; ++r) {
                    const int py = oy + r;
                    if (py < 0 || py >= h) continue;
                    for (int c = 0; c < gw; ++c) {
                        const int px = ox + c;
                        if (px < 0 || px >= w) continue;
                        uint8_t& d = cov[(size_t)py * w + px];
                        d = std::max(d, g[(size_t)r * gw + c]);
                    }
                }
            }
            x += adv * sc;
            if (i + 1 < s.size()) x += sc * stbtt_GetCodepointKernAdvance(&info_, cp, (int)s[i + 1]);
        }
    }
private:
    std::vector<unsigned char> data_;
    stbtt_fontinfo info_{};
    int ascent_ = 0, descent_ = 0, gap_ = 0;
};

struct Result { Image img; int lines = 0; float used_cm = 0; };

// One page: wc x hc world cm, at px_per_cm (the longer side capped at max_px). Same margins, wrap and shrink-to-fit
// rules as the settings (notes::Settings).
inline Result render(const Font& font, const std::wstring& text, float wc, float hc, const notes::Settings& s, float px_per_cm = 48, int max_px = 1024) {
    Result r;
    float ppc = px_per_cm;
    if (std::max(wc, hc) * ppc > max_px) ppc = max_px / std::max(wc, hc);
    r.img.w = std::max(8, (int)std::lround(wc * ppc));
    r.img.h = std::max(8, (int)std::lround(hc * ppc));
    std::vector<uint8_t> cov((size_t)r.img.w * r.img.h, 0);
    const float W = (float)r.img.w, H = (float)r.img.h;
    const float x0 = W * s.margin, max_w = W * (1 - 2 * s.margin);
    const float y0 = H * s.top, max_h = H * (1 - s.top) - W * s.margin;
    std::vector<std::wstring> lines;
    float sc = 1, lh = 0;
    for (float cm = s.text_cm;; cm *= 0.9f) {
        r.used_cm = cm;
        sc = font.scale(cm * ppc);
        lh = font.line_px(sc) * 1.05f;
        lines = notes::wrap(text, max_w, [&](const std::wstring& w) { return font.width(w, sc); });
        if (!s.fit || lines.size() * lh <= max_h || cm * 0.9f < s.min_text_cm) break;
    }
    for (size_t i = 0; i < lines.size(); ++i) {
        const float top = y0 + i * lh;
        if (top + lh > H) break;
        if (!lines[i].empty()) font.draw(cov, r.img.w, r.img.h, lines[i], x0, top + font.ascent_px(sc), sc);
        ++r.lines;
    }
    const uint8_t ink = (uint8_t)std::lround(std::clamp(s.ink, 0.f, 1.f) * 255);
    r.img.rgba.resize(cov.size() * 4);
    for (size_t i = 0; i < cov.size(); ++i) {
        uint8_t* p = &r.img.rgba[i * 4];
        p[0] = ink; p[1] = ink; p[2] = (uint8_t)std::min(255, ink + ink / 10); p[3] = cov[i];
    }
    return r;
}

// Minimal PNG writer: RGBA8, filter 0, zlib "stored" blocks (no compression). Read by UE's PNG image wrapper.
inline uint32_t crc32(const uint8_t* d, size_t n, uint32_t c = 0) {
    static uint32_t t[256]; static bool init = false;
    if (!init) { for (uint32_t i = 0; i < 256; ++i) { uint32_t k = i; for (int j = 0; j < 8; ++j) k = (k & 1) ? 0xEDB88320u ^ (k >> 1) : k >> 1; t[i] = k; } init = true; }
    c = ~c;
    for (size_t i = 0; i < n; ++i) c = t[(c ^ d[i]) & 255] ^ (c >> 8);
    return ~c;
}
inline std::vector<uint8_t> png(const Image& img) {
    std::vector<uint8_t> raw;
    raw.reserve((size_t)(img.w * 4 + 1) * img.h);
    for (int y = 0; y < img.h; ++y) { raw.push_back(0); raw.insert(raw.end(), img.rgba.begin() + (size_t)y * img.w * 4, img.rgba.begin() + (size_t)(y + 1) * img.w * 4); }
    std::vector<uint8_t> z{0x78, 0x01};
    for (size_t p = 0; p < raw.size() || p == 0;) {
        const size_t n = std::min<size_t>(65535, raw.size() - p);
        const bool last = p + n >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
        z.insert(z.end(), raw.begin() + p, raw.begin() + p + n);
        p += n;
        if (last) break;
    }
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    const uint32_t adler = (b << 16) | a;
    for (int i = 3; i >= 0; --i) z.push_back((adler >> (i * 8)) & 255);
    std::vector<uint8_t> out{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    auto be = [&](uint32_t v) { for (int i = 3; i >= 0; --i) out.push_back((v >> (i * 8)) & 255); };
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        be((uint32_t)data.size());
        const size_t start = out.size();
        out.insert(out.end(), type, type + 4);
        out.insert(out.end(), data.begin(), data.end());
        be(crc32(out.data() + start, out.size() - start));
    };
    std::vector<uint8_t> ihdr;
    auto be_to = [](std::vector<uint8_t>& v, uint32_t x) { for (int i = 3; i >= 0; --i) v.push_back((x >> (i * 8)) & 255); };
    be_to(ihdr, (uint32_t)img.w); be_to(ihdr, (uint32_t)img.h);
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});   // 8-bit, RGBA, deflate, filter 0, no interlace
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});
    return out;
}

// Handwriting fonts that ship with Windows, then plain ones.
inline std::vector<std::string> windows_fonts() {
    std::string dir = "C:\\Windows\\Fonts\\";
    if (const char* w = std::getenv("WINDIR")) dir = std::string(w) + "\\Fonts\\";
    std::vector<std::string> v;
    for (const char* f : {"Inkfree.ttf", "segoepr.ttf", "segoesc.ttf", "segoeui.ttf", "arial.ttf"}) v.push_back(dir + f);
    return v;
}

}  // namespace notesraster
