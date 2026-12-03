// Offline test of world notes logic (notes.hpp): page frame on a mesh's bounds and word wrap.
#include <cstdio>
#include "notes.hpp"
#include "notes_raster.hpp"
using namespace notes;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool eq(V a, V b) { return std::fabs(a.x - b.x) < 1e-4f && std::fabs(a.y - b.y) < 1e-4f && std::fabs(a.z - b.z) < 1e-4f; }
int main() {
    Settings s;
    // flat paper 21 x 29.7 x 0.1: normal Z, up = the longer Y, right x up = +Z
    Frame f = frame({-10.5f, -14.85f, 0}, {10.5f, 14.85f, 0.1f}, s);
    CHECK(f.n_axis == 2 && f.n_sign > 0);
    CHECK(eq(f.up, {0, 1, 0}));
    CHECK(eq(cross(f.right, f.up), {0, 0, -1}));
    CHECK(std::fabs(f.w - 21) < 1e-3f && std::fabs(f.h - 29.7f) < 1e-3f);
    // other side: right x up = +Z (into the paper from below)
    s.flip = true; f = frame({-10.5f, -14.85f, 0}, {10.5f, 14.85f, 0.1f}, s);
    CHECK(eq(cross(f.right, f.up), {0, 0, 1}));
    s.flip = false;
    // turn 90: still readable from +Z, sizes swap
    s.turn = 1; f = frame({-10.5f, -14.85f, 0}, {10.5f, 14.85f, 0.1f}, s);
    CHECK(eq(cross(f.right, f.up), {0, 0, -1}));
    CHECK(std::fabs(f.w - 29.7f) < 1e-3f);
    s.turn = 0;
    // thin X axis
    f = frame({0, -5, -8}, {0.2f, 5, 8}, s);
    CHECK(f.n_axis == 0 && eq(f.up, {0, 0, 1}) && eq(cross(f.right, f.up), {-1, 0, 0}));
    // the headset case: paper_u bounds, face +Z: unmirrored = right -X up +Y (user needed Mirror on right +X)
    f = frame({-7.7f, -12.3f, 0.3f}, {7.7f, 12.3f, 0.3001f}, s);
    CHECK(eq(f.right, {-1, 0, 0}) && eq(f.up, {0, 1, 0}));
    // wrap: width = char count
    auto w = [](const std::wstring& x) { return (float)x.size(); };
    auto l = wrap(L"hello world foo", 11, w);
    CHECK(l.size() == 2 && l[0] == L"hello world" && l[1] == L"foo");
    l = wrap(L"a\n\nb", 10, w);
    CHECK(l.size() == 3 && l[1].empty());
    l = wrap(L"abcdefghij", 4, w);
    CHECK(l.size() == 3 && l[0] == L"abcd" && l[2] == L"ij");
    l = wrap(L"line\r\nnext\n\n", 10, w);
    CHECK(l.size() == 2 && l[0] == L"line");
    // raster: a Windows font (or argv[1]) renders ink with alpha = coverage on a fully transparent page; PNG framing
    {
        notesraster::Font font;
        for (auto& p : notesraster::windows_fonts()) if (font.load(p)) break;
        if (!font.ok()) printf("notes_test: no Windows font here, raster check skipped\n");
        else {
            Settings rs;
            auto r = notesraster::render(font, L"Hello notes, this is a test page.", 15.5f, 24.5f, rs);
            CHECK(r.img.w > 100 && r.img.h > r.img.w && r.lines >= 1);
            int ink = 0, maxa = 0;
            for (size_t i = 3; i < r.img.rgba.size(); i += 4) { if (r.img.rgba[i]) ++ink; maxa = std::max<int>(maxa, r.img.rgba[i]); }
            CHECK(ink > 200 && maxa > 200);
            CHECK(r.img.rgba[3] == 0);   // top-left corner: paper shows through
            auto png = notesraster::png(r.img);
            CHECK(png.size() > (size_t)r.img.w * r.img.h * 4 && png[1] == 'P' && png[12] == 'I' && png[13] == 'H');
            printf("notes_test: font %s, %dx%d px, %d ink pixels\n", font.path.c_str(), r.img.w, r.img.h, ink);
        }
    }
    printf("notes_test: %d failures\n", fails);
    return fails ? 1 : 0;
}
