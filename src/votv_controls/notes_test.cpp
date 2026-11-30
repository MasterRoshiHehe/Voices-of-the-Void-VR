// Offline test of world notes logic (notes.hpp): page frame on a mesh's bounds and word wrap.
#include <cstdio>
#include "notes.hpp"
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
    CHECK(eq(cross(f.right, f.up), {0, 0, 1}));
    CHECK(std::fabs(f.w - 21) < 1e-3f && std::fabs(f.h - 29.7f) < 1e-3f);
    // other side: right x up = -Z
    s.flip = true; f = frame({-10.5f, -14.85f, 0}, {10.5f, 14.85f, 0.1f}, s);
    CHECK(eq(cross(f.right, f.up), {0, 0, -1}));
    s.flip = false;
    // turn 90: still readable from +Z, sizes swap
    s.turn = 1; f = frame({-10.5f, -14.85f, 0}, {10.5f, 14.85f, 0.1f}, s);
    CHECK(eq(cross(f.right, f.up), {0, 0, 1}));
    CHECK(std::fabs(f.w - 29.7f) < 1e-3f);
    s.turn = 0;
    // thin X axis
    f = frame({0, -5, -8}, {0.2f, 5, 8}, s);
    CHECK(f.n_axis == 0 && eq(f.up, {0, 0, 1}) && eq(cross(f.right, f.up), {1, 0, 0}));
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
    printf("notes_test: %d failures\n", fails);
    return fails ? 1 : 0;
}
