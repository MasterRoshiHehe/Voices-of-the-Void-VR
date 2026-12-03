// VOTV VR: climbing with the hands, game side (UEVR calls). Logic in climb.hpp. Settings climb_* (VR settings > Climbing).
//
// climb_style VR (default):
// - The game's double-jump climb never fires: block_vanilla() clears mainPlayer_C.calClimb from on_pre_engine_tick,
//   i.e. before UGameEngine::Tick ticks the world. The PlayerController reads input (jump -> InpActEvt_jump_..._18,
//   which climbs only if calClimb, ubergraph C5F6) in its own tick, TG_PrePhysics; mainPlayer_C ticks in
//   TG_PostUpdateWork (mainPlayer.txt PrimaryActorTick) and only then sets calClimb again (processClimb, F880/FA54).
//   save_canClimb is never written (it is saved). The crosshair turns red over a ledge as before; we set it white
//   again when we clear the flag (processClimb only repaints when calClimb changes).
// - A grip with the palm on a real hold (top surface, ledge edge, or a thin part the hand wraps; climb.hpp grip_rule)
//   holds the body: MovementMode None (as the game's climb, 2682), body moved (swept) so the newest hand's palm stays
//   where it gripped; the older hand is rebased every tick (hand over hand).
// - Energy (save_sleep, the game's only stamina): needs > 15 for a grip or a climb-over (else the game's own hint
//   lib_C.addHint("I'm too tired", 0, false, 10, self) as at C6FC); hanging drains climb_cost_one/two per second,
//   a climb-over costs climb_over_cost (0.5 like the game's climb). Hands already holding keep holding.
// - Letting go of a ledge top/edge (climb_mantle): capsule swept up until its bottom is 2 cm over the top, then
//   forward towards the hold (<= 50 cm); only if both sweeps go all the way the body is moved there over climb_over_ms
//   with the game's getUpTimeline ease (1A813), MovementMode None, then Falling. Otherwise it just falls.
// climb_style Vanilla: nothing here runs; the game's own climb works as normal. Nothing is hooked.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "climb.hpp"
#include "collide_game.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "uevr/API.hpp"

namespace climbgame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using handmesh::V3;

class Glue {
public:
    climb::Settings s;
    std::function<void(const std::string&)> event;

    // Every tick, before the world ticks (on_pre_engine_tick, before any early return): VR style keeps the game's
    // double-jump climb from firing.
    void block_vanilla() {
        if (!s.on) { block_logged_ = nullptr; return; }
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr) return;
        auto* cal = pawn->get_property_data<uint8_t>(L"calClimb");
        if (cal == nullptr) return;   // not mainPlayer_C
        if (block_logged_ != pawn) {
            block_logged_ = pawn;
            say("vanilla climb blocked: calClimb cleared every tick in on_pre_engine_tick, before the PlayerController reads the jump key (TG_PrePhysics); the game sets it again in mainPlayer's tick (TG_PostUpdateWork)");
        }
        if (*cal == 0) return;
        *cal = 0;
        crosshair_white(pawn);
    }

    // p: the pad as the mapper will see it; raw: the grips still free for the hand modules (bag / busy hand masked).
    // Returns raw without the grips a climb holds, and clears them from p too.
    // blocked: menu, typing, pointer, computer, seat or sleep has the hands: let go of everything.
    uint16_t tick(votv::PadState& p, uint16_t raw, double t, bool blocked, int use_side, handmesh::HandMeshes& hands,
                  collide::Glue& coll, grabgame::GrabGlue& grab) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr || pawn->get_property_data<uint8_t>(L"calClimb") == nullptr) pawn = nullptr;   // not mainPlayer_C
        if (pawn != pawn_) { pawn_ = pawn; for (auto& h : hold_) h = climb::Hold{}; claimed_[0] = claimed_[1] = false; hanging_ = false; over_ = false; }
        const float dt = t_ > 0 ? (float)((t - t_) / 1000.0) : 0.f;
        t_ = t;
        if (pawn == nullptr) return raw;

        if (over_) over_tick(pawn, t);

        std::string why;
        const bool off = blocked || !s.on || over_ || busy(pawn, why);
        if (off && hanging_) let_go_all(pawn, blocked ? "the menu, typing, a computer or a seat took the hands" : !s.on ? "climbing switched to vanilla" : why.c_str(), false);

        V3 hd; double age = 1e9;
        const bool have_head = coll.head && coll.head(hd, age);
        for (int side = 0; side < 2; ++side) {
            const bool down = (raw & bits[side]) != 0 && (p.buttons & bits[side]) != 0;
            const bool pressed = down && !was_[side];
            was_[side] = (raw & bits[side]) != 0;
            if (!was_[side]) {
                if (hold_[side].on) let_go_hand(side, hands, coll);
                claimed_[side] = false;
            }
            if (pressed && !off && have_head && !hold_[side].on) try_grip(pawn, side, use_side, hd, hands, coll, grab);
            if (claimed_[side]) { raw &= ~bits[side]; p.buttons &= ~bits[side]; }
        }

        if (hold_[0].on || hold_[1].on) hang(pawn, dt, hands, coll);
        else if (hanging_) release(pawn, t, have_head ? hd.z : 1e9f, coll);
        return raw;
    }

    // Everything let go (focus lost, HMD off): the body falls, no throw.
    void release_all() { if (alive(pawn_) && hanging_) let_go_all(pawn_, "the controls were blocked", false); }

private:
    climb::Hold hold_[2];
    bool claimed_[2] = {false, false}, was_[2] = {false, false};
    climb::Rule rule_[2] = {climb::Rule::None, climb::Rule::None};
    V3 ledge_[2]{};                        // top surface point of a top/edge hold
    std::string what_[2];                  // what it holds (for the log)
    int seq_ = 0;
    API::UObject* pawn_ = nullptr;
    API::UObject* block_logged_ = nullptr;
    bool hanging_ = false;
    double t_ = 0, hang_t_ = 0;
    climb::Speed speed_;
    V3 start_{};
    float energy0_ = 0, spent_ = 0;
    // last hand to let go (climb-over uses it)
    climb::Rule last_rule_ = climb::Rule::None;
    V3 last_ledge_{};
    std::string last_what_;
    // climb-over in progress
    bool over_ = false;
    double over_t0_ = 0;
    climb::V over_a_, over_b_;

    static const char* hand(int side) { return side ? "right" : "left"; }
    static climb::V cv(V3 v) { return {v.x, v.y, v.z}; }
    static V3 vc(climb::V v) { return {v.x, v.y, v.z}; }
    static float len(V3 v) { return std::sqrt(v.dot(v)); }
    void say(const std::string& m) { if (s.log && event) event("climb: " + m); }

    static bool flag(API::UObject* o, const wchar_t* n) { auto* b = o->get_property_data<uint8_t>(n); return b != nullptr && *b != 0; }
    static API::UObject* obj(API::UObject* o, const wchar_t* n) { return alive(o) ? grabgame::GrabGlue::obj_prop_pub(o, n) : nullptr; }
    static float energy(API::UObject* pawn) { auto* f = pawn->get_property_data<float>(L"save_sleep"); return f ? *f : -1.f; }
    static API::UObject* cmc(API::UObject* pawn) { return obj(pawn, L"CharacterMovement"); }
    static int mode(API::UObject* pawn) {
        API::UObject* c = cmc(pawn);
        auto* m = alive(c) ? c->get_property_data<uint8_t>(L"MovementMode") : nullptr;
        return m ? *m : -1;
    }
    static void set_mode(API::UObject* pawn, uint8_t m) {
        API::UObject* c = cmc(pawn);
        if (!alive(c)) return;
        Call sm(c, L"SetMovementMode");
        uint8_t custom = 0;
        sm.set(L"NewMovementMode", m) && sm.set(L"NewCustomMode", custom) && sm.run();
    }
    static V3 loc(API::UObject* pawn) { V3 a; handmesh::HandMeshes::vec_call(pawn, L"K2_GetActorLocation", a); return a; }
    static void place(API::UObject* pawn, V3 at) {
        Call m(pawn, L"K2_SetActorLocation");
        bool f = false, tp = true;
        m.set(L"NewLocation", at) && m.set(L"bSweep", f) && m.set(L"bTeleport", tp) && m.run();
    }
    static float capsule(API::UObject* pawn, const wchar_t* fn) {
        API::UObject* c = obj(pawn, L"CapsuleComponent");
        float v = 0;
        if (alive(c)) { Call g(c, fn); if (g.run()) g.get(L"ReturnValue", v); }
        return v;
    }
    static bool is_door(API::UObject* a) {
        if (!alive(a) || a->get_class() == nullptr) return false;
        std::wstring w = a->get_class()->get_fname()->to_string();
        for (auto& ch : w) ch = (wchar_t)std::tolower(ch);
        return w.find(L"door") != std::wstring::npos;
    }

    // The game's own hint, as the vanilla climb shows it (mainPlayer C6FC).
    struct FStr { const wchar_t* data; int32_t num, max; };
    struct FTextRaw { uint8_t b[24]; };
    void too_tired(API::UObject* pawn) {
        static API::UObject* ktl = nullptr;
        static API::UObject* lib = nullptr;
        auto cdo = [](API::UObject*& slot, const wchar_t* path) {
            if (slot == nullptr) { auto* c = API::get()->find_uobject<API::UClass>(path); if (c) slot = c->get_class_default_object(); }
            return slot;
        };
        if (!cdo(ktl, L"Class /Script/Engine.KismetTextLibrary") || !cdo(lib, L"BlueprintGeneratedClass /Game/main/lib.lib_C")) { say("hint: lib_C or KismetTextLibrary not found"); return; }
        static const wchar_t msg[] = L"I'm too tired";
        Call st(ktl, L"Conv_StringToText");
        FTextRaw txt{};
        if (!(st.set(L"inString", FStr{msg, (int32_t)(sizeof msg / sizeof msg[0]), (int32_t)(sizeof msg / sizeof msg[0])}) && st.run() && st.get(L"ReturnValue", txt))) return;
        Call h(lib, L"addHint");
        uint8_t type = 0; bool dbg = false; float dur = 10;
        if (!(h.set(L"InText", txt) && h.set(L"Type", type) && h.set(L"debug", dbg) && h.set(L"Duration", dur) && h.set(L"__WorldContext", pawn) && h.run()))
            say("hint: addHint call failed");
    }

    static void crosshair_white(API::UObject* pawn) {
        // FName text is "GameMode" (SDK dump AmainPlayer_C; the blueprint dump shows "gamemode"); get_property_data matches case.
        API::UObject* ui = obj(obj(pawn, L"GameMode"), L"playerInterface");
        if (!alive(ui)) return;
        const float white[4] = {1, 1, 1, 1};
        for (const wchar_t* n : {L"cur_7_c", L"cur_4_c", L"cur_1_c"}) {
            API::UObject* img = obj(ui, n);
            if (!alive(img)) continue;
            Call c(img, L"SetColorAndOpacity");
            c.set(L"InColorAndOpacity", white) && c.run();
        }
    }

    // The game has the body for something else: no new grips, and holding hands let go.
    bool busy(API::UObject* pawn, std::string& why) {
        if (flag(pawn, L"isClimbing")) { why = "the game's own climb is running"; return true; }
        if (flag(pawn, L"isRagdoll")) { why = "ragdoll"; return true; }
        if (flag(pawn, L"isInFPBanimation")) { why = "a body animation is playing"; return true; }
        if (alive(obj(pawn, L"ladder"))) { why = "on a ladder"; return true; }
        if (alive(obj(pawn, L"sittingOn"))) { why = "sitting"; return true; }
        if (alive(obj(pawn, L"activeInterface"))) { why = "a screen or panel has the controls"; return true; }
        return false;
    }

    void try_grip(API::UObject* pawn, int side, int use_side, V3 hd, handmesh::HandMeshes& hands, collide::Glue& coll, grabgame::GrabGlue& grab) {
        if (grab.hand_engaged(side)) return;   // it holds or pulls something: that grip is hand pickup's
        V3 palm;
        if (!coll.tracked_palm(side, hands, palm)) return;
        if (grab.pickup_at(pawn, palm)) { say(std::string(hand(side)) + " grip: something to pick up at the palm, not climbing"); return; }
        std::vector<collide::Glue::Surface> found;
        coll.surfaces_at(pawn, hd, palm, s.reach, grab.pull_target(), found);   // fixed parts only (simulating skipped)
        char b[400];
        if (found.empty()) return;
        // first surface (nearest) that a rule takes; the log names the rule or why the nearest was refused
        climb::Rule rule = climb::Rule::None;
        collide::Glue::Surface pick, edge;
        float edge_cm = -1, back = 1;
        std::string refused;
        for (auto& f : found) {
            bool same = false, thin = false;
            const bool door = is_door(f.actor);
            const bool flat_top = f.normal.z >= s.top_z;
            const bool has_edge = !door && !flat_top && s.edge > 0 && coll.edge_top(pawn, f, palm, s.edge, s.top_z, grab.pull_target(), edge);
            if (!door && !flat_top && !has_edge) { float bd = 1; coll.thin_at(pawn, f, s.thin, grab.pull_target(), same, bd); thin = climb::thin_back(bd, same); back = bd; }
            const climb::Rule r = climb::grip_rule(s, f.normal.z, door, false, has_edge, thin);
            if (r == climb::Rule::Top || r == climb::Rule::Edge || r == climb::Rule::Thin) {
                rule = r;
                pick = r == climb::Rule::Edge ? edge : f;
                if (r == climb::Rule::Edge) edge_cm = edge.at.z - palm.z;
                break;
            }
            if (refused.empty()) {
                snprintf(b, sizeof b, "%s on %s (%.1f cm from the palm, faces %.0f deg from up; tops up to %.0f deg, edge reach %.0f cm, thin up to %.0f cm%s)",
                         climb::rule_name(r), grab.name_pub(f.actor).c_str(), f.dist, std::acos(std::clamp(f.normal.z, -1.f, 1.f)) * 57.2958f,
                         std::acos(s.top_z) * 57.2958f, s.edge, s.thin, same ? ", back side found but not facing away" : "");
                refused = b;
            }
        }
        if (rule == climb::Rule::None) { say(std::string(hand(side)) + " grip " + refused); return; }
        if (side == use_side) {   // the Use hand: the game's E wins where it would act (its look hit at the palm, a usable thing)
            float d = 1e9f;
            API::UObject* la = obj(pawn, L"lookAtActor");
            if (alive(la) && grab.usable_pub(la) && use_hit(pawn, palm, d) && d <= grab.m.s.use_reach_cm) {
                snprintf(b, sizeof b, "%s grip goes to the game's Use: looking at %s %.0f cm from the palm (use reach %.0f cm)", hand(side), grab.name_pub(la).c_str(), d, grab.m.s.use_reach_cm);
                say(b);
                return;
            }
        }
        const float e = energy(pawn);
        if (!climb::can_grip(e)) {
            snprintf(b, sizeof b, "%s grip refused: energy %.1f, needs over %.0f (the game's \"I'm too tired\" hint shown)", hand(side), e, climb::kMinEnergy);
            say(b);
            too_tired(pawn);
            return;
        }
        hold_[side].on = true;
        hold_[side].anchor = cv(palm);
        hold_[side].seq = ++seq_;
        rule_[side] = rule;
        ledge_[side] = pick.at;
        what_[side] = grab.name_pub(pick.actor);
        claimed_[side] = true;
        if (rule == climb::Rule::Edge)
            snprintf(b, sizeof b, "%s hand grips %s: rule ledge edge, top %.1f cm above the palm (edge reach %.0f cm), energy %.1f", hand(side), what_[side].c_str(), edge_cm, s.edge, e);
        else if (rule == climb::Rule::Thin)
            snprintf(b, sizeof b, "%s hand grips %s: rule thin part, %.1f cm from the palm, back side within %.0f cm (normals dot %.2f), energy %.1f", hand(side), what_[side].c_str(), pick.dist, s.thin, back, e);
        else
            snprintf(b, sizeof b, "%s hand grips %s: rule top surface, %.1f cm from the palm, faces %.0f deg from up, energy %.1f", hand(side), what_[side].c_str(), pick.dist,
                     std::acos(std::clamp(pick.normal.z, -1.f, 1.f)) * 57.2958f, e);
        say(b);
        const int other = 1 - side;
        if (hold_[other].on) { snprintf(b, sizeof b, "%s hand leads now, %s hand follows (rebased every tick)", hand(side), hand(other)); say(b); }
        if (!hanging_) {
            hanging_ = true;
            hang_t_ = t_;
            start_ = loc(pawn);
            speed_.reset();
            energy0_ = e;
            spent_ = 0;
            API::UObject* c = cmc(pawn);
            if (alive(c)) { Call st(c, L"StopMovementImmediately"); st.run(); }
            const int m0 = mode(pawn);
            set_mode(pawn, 0);
            snprintf(b, sizeof b, "body held by the hands (movement mode %d -> none, as the game's own climb)", m0);
            say(b);
        }
    }

    // A hand opens: remember what it held (climb-over), rebase the other hand at its palm (no body jump).
    void let_go_hand(int side, handmesh::HandMeshes& hands, collide::Glue& coll) {
        hold_[side].on = false;
        last_rule_ = rule_[side]; last_ledge_ = ledge_[side]; last_what_ = what_[side];
        const int o = 1 - side;
        V3 pw;
        if (hold_[o].on && coll.tracked_palm(o, hands, pw)) {
            hold_[o].anchor = cv(pw);
            say(std::string(hand(side)) + " hand lets go; " + hand(o) + " hand holds alone (rebased at its palm)");
        } else {
            say(std::string(hand(side)) + " hand lets go");
        }
    }

    static bool use_hit(API::UObject* pawn, V3 palm, float& d) {
        const uint8_t* hr = pawn->get_property_data<uint8_t>(L"HitResult");
        if (hr == nullptr || !(hr[0x5D] & 1)) return false;   // FHitResult.bBlockingHit, ImpactPoint at 0x18
        float ip[3]; std::memcpy(ip, hr + 0x18, sizeof ip);
        d = len(V3{ip[0] - palm.x, ip[1] - palm.y, ip[2] - palm.z});
        return true;
    }

    // Holding: move the body so the leading palm stays where it gripped; drain energy.
    void hang(API::UObject* pawn, float dt, handmesh::HandMeshes& hands, collide::Glue& coll) {
        climb::V palm[2];
        for (int side = 0; side < 2; ++side) {
            if (!hold_[side].on) continue;
            V3 pw;
            if (!coll.tracked_palm(side, hands, pw)) { let_go_hand(side, hands, coll); say(std::string(hand(side)) + " hand lost (no hand pose)"); continue; }
            palm[side] = cv(pw);
            const float gap = climb::len(hold_[side].anchor - palm[side]);
            if (gap > s.let_go) {
                char b[200]; snprintf(b, sizeof b, "%s hand loses its grip: %.0f cm from where it holds (body blocked; let go at %.0f cm)", hand(side), gap, s.let_go);
                say(b);
                let_go_hand(side, hands, coll);
            }
        }
        const int n = (hold_[0].on ? 1 : 0) + (hold_[1].on ? 1 : 0);
        if (n > 0 && dt > 0 && dt < 0.25f) {
            if (auto* e = pawn->get_property_data<float>(L"save_sleep")) {
                const float c = climb::cost_per_s(s, n) * dt;
                *e = std::max(0.f, *e - c);
                spent_ += c;
            }
        }
        climb::V d;
        if (!climb::body_delta(hold_, palm, d)) return;
        if (mode(pawn) != 0) set_mode(pawn, 0);   // something set walking/falling again
        const V3 moved = move(pawn, vc(d));
        speed_.step(cv(moved), dt);
    }

    // Swept move; what the sweep stops is tried again as up/down and sideways alone, so the body slides along walls.
    V3 move(API::UObject* pawn, V3 d) {
        if (d.dot(d) < 1e-4f) return {};
        const V3 a0 = loc(pawn);
        auto step = [&](V3 v) {
            if (v.dot(v) < 1e-4f) return;
            Call m(pawn, L"K2_AddActorWorldOffset");
            bool sweep = true;
            m.set(L"DeltaLocation", v) && m.set(L"bSweep", sweep) && m.run();
        };
        step(d);
        V3 rest = d - (loc(pawn) - a0);
        if (rest.dot(rest) > 0.04f) { step(V3{0, 0, rest.z}); rest = d - (loc(pawn) - a0); step(V3{rest.x, rest.y, 0}); }
        return loc(pawn) - a0;
    }

    // Both hands open.
    void release(API::UObject* pawn, double t, float head_z, collide::Glue& coll) {
        const V3 now = loc(pawn);
        char b[400];
        const float e = energy(pawn);
        snprintf(b, sizeof b, "let go of everything after %.1f s: body moved %.0f cm up, %.0f cm sideways; speed %.0f cm/s; energy %.1f -> %.1f (hanging cost %.2f)",
                 (t - hang_t_) / 1000.0, now.z - start_.z, len(V3{now.x - start_.x, now.y - start_.y, 0}), climb::len(speed_.v), energy0_, e, spent_);
        say(b);
        hanging_ = false;
        const bool ledge = last_rule_ == climb::Rule::Top || last_rule_ == climb::Rule::Edge;
        const float half = capsule(pawn, L"GetScaledCapsuleHalfHeight"), rad = capsule(pawn, L"GetScaledCapsuleRadius");
        const float top = last_ledge_.z, bottom = now.z - half;
        if (!s.mantle || !ledge) { fall(pawn, true); return; }
        if (half <= 0) { say("climb-over: no capsule size, falling"); fall(pawn, true); return; }
        if (!climb::over_try(s, ledge, top, head_z, bottom, 1e9f)) {
            snprintf(b, sizeof b, "no climb-over: %s top at %.0f, head %.0f, feet %.0f (needs top not above the head and feet under top + 2): falling",
                     last_what_.c_str(), top, head_z, bottom);
            say(b); fall(pawn, true); return;
        }
        if (!climb::can_grip(e)) {
            snprintf(b, sizeof b, "no climb-over: energy %.1f, needs over %.0f (\"I'm too tired\" shown): falling", e, climb::kMinEnergy);
            say(b); too_tired(pawn); fall(pawn, true); return;
        }
        // try the path: up until the feet are 2 cm over the top, then towards the hold (up to 50 cm)
        const float up = top + 2.f + half - now.z;
        const float got_up = coll.body_sweep(pawn, V3{0, 0, up});
        const V3 mid = loc(pawn);
        V3 fw{last_ledge_.x - mid.x, last_ledge_.y - mid.y, 0};
        const float h = len(fw);
        const float want = h > 1 ? std::min(50.f, h + rad) : 0.f;
        float got_f = 0;
        if (got_up >= up - 0.5f && want > 0) got_f = coll.body_sweep(pawn, fw * (want / h));
        const V3 end = loc(pawn);
        place(pawn, now);   // back where it hung; the path is replayed eased below
        if (got_up < up - 0.5f || got_f < want - 0.5f) {
            snprintf(b, sizeof b, "no climb-over onto %s: no room (up %.0f of %.0f cm, forward %.0f of %.0f cm; top %.0f, feet %.0f, head %.0f): falling",
                     last_what_.c_str(), got_up, up, got_f, want, top, bottom, head_z);
            say(b); fall(pawn, true); return;
        }
        if (auto* ep = pawn->get_property_data<float>(L"save_sleep")) *ep = std::max(0.f, *ep - s.over_cost);
        snprintf(b, sizeof b, "climb-over onto %s: top %.0f cm over the feet, %.0f under the head; up %.0f cm, forward %.0f cm in %.0f ms; energy %.1f -> %.1f",
                 last_what_.c_str(), top - bottom, head_z - top, up, want, s.over_ms, e, energy(pawn));
        say(b);
        over_ = true;
        over_t0_ = t;
        over_a_ = cv(now);
        over_b_ = cv(end);
        speed_.reset();
        set_mode(pawn, 0);
    }

    // shortcut: the eased path (Z ahead of XY, like the game's) is not swept itself, only the up-then-forward path was;
    // a corner may clip for a frame. Upgrade to per-step sweeps if the headset shows snagging.
    void over_tick(API::UObject* pawn, double t) {
        const float a = s.over_ms > 0 ? (float)((t - over_t0_) / s.over_ms) : 1.f;
        place(pawn, vc(climb::over_pos(over_a_, over_b_, a)));
        if (mode(pawn) != 0 && a < 1) set_mode(pawn, 0);
        if (a >= 1) { over_ = false; set_mode(pawn, 3); say("climb-over done (movement mode -> falling, as the game's climb ends)"); }
    }

    void let_go_all(API::UObject* pawn, const char* why, bool throw_body) {
        for (int side = 0; side < 2; ++side) hold_[side].on = false;
        hanging_ = false;
        char b[300];
        snprintf(b, sizeof b, "let go of everything: %s (energy %.1f -> %.1f, hanging cost %.2f)", why, energy0_, energy(pawn), spent_);
        say(b);
        fall(pawn, throw_body);
    }

    void fall(API::UObject* pawn, bool throw_body) {
        set_mode(pawn, 3);   // Falling, as the game's climb ends
        const climb::V v = climb::fling(s, speed_.v);
        if (throw_body && climb::len(v) > 30) {
            Call l(pawn, L"LaunchCharacter");
            bool o = true;
            l.set(L"LaunchVelocity", vc(v)) && l.set(L"bXYOverride", o) && l.set(L"bZOverride", o) && l.run();
            char b[160]; snprintf(b, sizeof b, "body keeps its speed: %.0f cm/s (%.0f up)", climb::len(v), v.z);
            say(b);
        }
        speed_.reset();
    }
};

}  // namespace climbgame
