// typing.hpp checks (no UEVR): idle detection and the key table.
#include <cstdio>
#include <set>
#include <string>

#include "typing.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    using namespace typing;
    Idle d;
    P3 l{0, 0, 0}, r{0.3f, 0, 0};
    // still, at computer: starts after idle_s
    CHECK(d.update(0, l, r, true, false, true) == 0);
    CHECK(d.update(1000, l, r, true, false, true) == 0);
    CHECK(d.update(1600, l, r, true, false, true) == 1);
    CHECK(d.typing);
    d.s.wake_move = true;
    // small drift below wake keeps typing
    P3 l2{0.02f, 0, 0};
    CHECK(d.update(1700, l2, r, true, false, true) == 0);
    // picked up: off
    P3 l3{0.05f, 0, 0};
    CHECK(d.update(1800, l3, r, true, false, true) == -1);
    CHECK(!d.typing);
    // input resets the timer
    CHECK(d.update(2000, l3, r, true, false, true) == 0);
    CHECK(d.update(3000, l3, r, true, true, true) == 0);
    CHECK(d.update(4000, l3, r, true, false, true) == 0);
    CHECK(d.update(4600, l3, r, true, false, true) == 1);
    // leaving the computer ends it
    CHECK(d.update(4700, l3, r, true, false, false) == -1);
    // not at a computer: never starts (need_computer)
    CHECK(d.update(5000, l3, r, true, false, false) == 0);
    CHECK(d.update(9000, l3, r, true, false, false) == 0);
    d.s.need_computer = false;
    CHECK(d.update(9100, l3, r, true, false, false) == 1);
    // default (wake_move off): a pose jump (Quest hand tracking) or lost poses keep typing; input ends it
    Idle w;
    CHECK(w.update(0, l, r, true, false, true) == 0);
    CHECK(w.update(1600, l, r, true, false, true) == 1);
    P3 far{0.4f, -0.2f, 0.3f};
    CHECK(w.update(1700, far, far, true, false, true) == 0 && w.typing);
    CHECK(w.update(1800, far, far, false, false, true) == 0 && w.typing);
    CHECK(w.update(1900, far, far, true, true, true) == -1 && std::string(w.why) == "controller input");
    // slow drift above still_cm restarts the wait
    Idle e;
    CHECK(e.update(0, l, r, true, false, true) == 0);
    P3 m{0.02f, 0, 0};
    CHECK(e.update(1400, m, r, true, false, true) == 0);
    CHECK(e.update(2000, m, r, true, false, true) == 0);
    CHECK(e.update(2950, m, r, true, false, true) == 1);
    // hold: on at once at a computer, stays on through movement and input, off when leaving or hold off
    Idle hd; hd.s.hold = true;
    CHECK(hd.update(0, l, r, true, true, true) == 1);
    CHECK(hd.update(100, l3, r, true, true, true) == 0 && hd.typing);
    CHECK(hd.update(200, l3, r, true, false, false) == -1);
    CHECK(hd.update(300, l3, r, true, false, true) == 1);
    hd.s.hold = false;
    CHECK(hd.update(400, l, r, true, true, true) == -1);   // the menu is open when hold is turned off
    // key table: unique keys, sane values
    int n = 0;
    const KeyInfo* k = key_table(n);
    std::set<int> seen;
    for (int i = 0; i < n; ++i) {
        CHECK(seen.insert(k[i].vk).second);
        CHECK(k[i].col > 0 && k[i].col < 22.5f && k[i].row > 0 && k[i].row < 6.5f && k[i].side < 2 && k[i].finger < 5);
    }
    CHECK(key_info('F')->side == 0 && key_info('F')->finger == 1);
    CHECK(key_info('J')->side == 1 && key_info(0x20)->finger == 0);
    float c, rw; home(0, 4, c, rw);
    CHECK(c == key_info('A')->col && rw == key_info('A')->row);
    home(1, 4, c, rw);
    CHECK(c == key_info(0xBA)->col);
    std::printf("%s (%d keys)\n", fails ? "VERDICT FAIL" : "VERDICT PASS", n);
    return fails ? 1 : 0;
}
