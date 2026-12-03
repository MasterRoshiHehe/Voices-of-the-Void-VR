// Offline test of the in-headset settings menu (settings_menu.hpp + settings_rows.hpp). Built and run by
// scripts\build-controls.ps1 next to mapper_test. Exit code = number of failures.
#include <cstdio>
#include <string>

#include "settings_rows.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

using namespace vmenu;

static int count_rows(const Menu& m, const std::string& g) { int n = 0; for (auto& r : m.rows) if (r.group == g && r.kind != Kind::Back) ++n; return n; }

int main() {
    Menu m;
    build_rows(m);
    // table rules
    for (auto& p : m.pages) {
        if (!p.parent.empty()) CHECK(count_rows(m, p.group) <= 11);
        if (!p.parent.empty()) { bool linked = false; for (auto& r : m.rows) if (r.kind == Kind::Link && r.link == p.group) linked = true; CHECK(linked); }
    }
    for (auto& r : m.rows) {
        CHECK(!r.tip.empty());
        if (r.kind == Kind::Link) { bool found = false; for (auto& p : m.pages) if (p.group == r.link) found = true; CHECK(found); }
        if (r.kind == Kind::Number) { CHECK(r.min < r.max); CHECK(r.step > 0); CHECK(r.def >= r.min && r.def <= r.max); }
    }

    m.store.load("# head\nhands_x=-8\nhands_y=2\nhandsp_hold_index=35,55,50\nhands_x=99\n", "");
    CHECK(m.store.get("hands_x") == "-8");   // first wins
    double t = 1000;
    m.open(t);
    CHECK(m.is_open());
    CHECK(m.page() == "main");
    CHECK(m.selected() && m.selected()->action == kActMaxFood);   // cheats sit at the top
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.selected() && m.selected()->action == kActMaxSleep);
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.selected() && m.selected()->action == kActFlashBattery);
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.selected() && m.selected()->link == "hands");
    // A on "Hand placement" opens it
    int f = m.update(0, 0, true, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.page() == "hands");
    // row 0 = Back, 1 = Show hands, 2 = Forward/back (hands_x)
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.selected() && m.selected()->key == "hands_x");
    f = m.update(1, 0, false, t += 16);
    CHECK(f & kChanged);
    CHECK(m.changed_key == "hands_x");
    CHECK(m.store.user["hands_x"] == "-7.5");
    m.update(0, 0, false, t += 16);
    // repeat: held right steps again after 400 ms
    m.update(1, 0, false, t += 16);
    m.update(1, 0, false, t += 450);
    CHECK(m.store.user["hands_x"] == "-6.5");
    m.update(0, 0, false, t += 16);
    // merged text: user value in place, one line per key
    std::string mt = m.store.merged();
    CHECK(mt.find("hands_x=-6.5\n") != std::string::npos);
    CHECK(mt.find("hands_x=99") == std::string::npos);
    CHECK(mt.find("# head") != std::string::npos);
    // back to main, then into poses > grip index (component rows)
    CHECK(m.back() == kRedraw);
    CHECK(m.page() == "main");
    CHECK(m.selected() && m.selected()->link == "hands");   // returns to the link it came from
    // laser: point at the "Hand poses" row (sixth row, after the three cheats) and click
    const float v_row2 = (kListTop + kRowH * 5 + kRowH / 2.f) / kH;
    m.point(0.2f, v_row2, false);
    f = m.point(0.2f, v_row2, true); m.point(0.2f, v_row2, false);
    CHECK(m.page() == "poses");
    // find the index grip link and follow it with A
    for (int i = 0; i < 8 && !(m.selected() && m.selected()->link == "hold_im"); ++i) { m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16); }
    CHECK(m.selected() && m.selected()->link == "hold_im");
    m.update(0, 0, true, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.page() == "hold_im");
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);
    m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16);   // Index middle (comp 1)
    CHECK(m.selected() && m.selected()->comp == 1);
    // right arrow by laser on the selected row
    const float v_row2b = (kListTop + kRowH * 2 + kRowH / 2.f) / kH;
    const float u_right = (kValR - kArrowW / 2.f) / kW;
    m.point(u_right, v_row2b, false);
    f = m.point(u_right, v_row2b, true); m.point(u_right, v_row2b, false);
    CHECK(f & kChanged);
    CHECK(m.store.user["handsp_hold_index"] == "35,60,50");
    // Close row: up past the first row
    for (int i = 0; i < 5; ++i) { m.update(0, 1, false, t += 16); m.update(0, 0, false, t += 16); }
    CHECK(m.selected_index() == kCloseRow);
    f = m.update(0, 0, true, t += 16); m.update(0, 0, false, t += 16);
    CHECK(f & kCloseRequested);
    CHECK(m.store.user["vrmenu_page"] == "hold_im");
    m.close();
    // reopen remembers the page
    m.open(t);
    CHECK(m.page() == "hold_im");
    // back twice to main, back once more closes
    m.back(); m.back();
    CHECK(m.page() == "main");
    CHECK(m.back() & kCloseRequested);
    // reset: last row on main, press twice
    m.open(t);
    m.back(); m.back();   // to main (from hold_im)
    for (int i = 0; i < 40; ++i) { m.update(0, -1, false, t += 16); m.update(0, 0, false, t += 16); }
    CHECK(m.selected() && m.selected()->kind == Kind::Reset);
    m.update(0, 0, true, t += 16); m.update(0, 0, false, t += 16);
    CHECK(m.store.user.count("hands_x") == 1);
    f = m.update(0, 0, true, t += 500); m.update(0, 0, false, t += 16);
    CHECK(f & kChanged);
    CHECK(m.store.user.count("hands_x") == 0);
    CHECK(m.store.user.count("vrmenu_page") == 1);
    // uevr./marks. keys never go into the controls file text
    m.store.user["uevr.UI_X_Offset"] = "0.2"; m.store.user["marks.mark_haptic"] = "0";
    mt = m.store.merged();
    CHECK(mt.find("uevr.") == std::string::npos && mt.find("marks.") == std::string::npos);
    // user file round trip
    Store s2; s2.load("", m.store.user_text());
    CHECK(s2.user == m.store.user);
    // draw list fits the panel
    auto ops = m.draw(t);
    CHECK(!ops.empty());
    for (auto& o : ops) CHECK(o.x >= -8 && o.x <= kW + 8 && o.y >= -8 && o.y <= kH + 8);
    CHECK(fmt_num(0.1f + 0.2f) == "0.3");
    CHECK(fmt_num(-6.f) == "-6");

    printf("settings_menu_test: %zu rows, %zu pages, %d failures\n", m.rows.size(), m.pages.size(), fails);
    return fails;
}
