// VOTV VR: hand pickup + Alyx-style pull, game side (UEVR calls). Logic and the why: grab.hpp.
//
// Each tick, before the key mapper: reads mainPlayer_C (grabbing_component, lookAtActor/lookAtComponent, grabsHeavy,
// grabLen, grabrot), finds props at the palm (KismetSystemLibrary::SphereOverlapComponents with the game's own
// physics object type, lib_obj_C.obj_phys = [3], the way mainPlayer_C.makeHighlighted finds props), steps the
// grab::Machine and applies its output: hides the use grip from the mapper, taps the game's use key, aims the
// game's look ray at the target (votv_aim Lua event -> votv_hand_aim.lua), and while a prop is in the hand
// writes grabLen + grabrot/grabTargetRotation, which the game's own carry tick feeds to its grabHandle.
// A prop counts only if the game itself would pick it up with E: a prop_C with a physics-simulating component,
// not propData.heavy (those keep the game's drag) and not propData.ignoreInteractions (the game refuses those).
#pragma once
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <functional>
#include <string>
#include <vector>

#include "grab.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "shoulder.hpp"
#include "uevr/API.hpp"

namespace grabgame {
using namespace uevr;
using handmesh::V3;

inline grab::V gv(V3 v) { return {v.x, v.y, v.z}; }

// One UFunction call with its parameter block; parameters by name (offsets from the function's properties).
class Call {
public:
    Call(API::UObject* o, const wchar_t* name) : o_(o) {
        if (o_ == nullptr) return;
        for (API::UStruct* c = o_->get_class(); c != nullptr && fn_ == nullptr; c = c->get_super()) fn_ = c->find_function(name);
        // Case-insensitive fallback, like UE's FName: an FName keeps the casing it was first made with, so a blueprint
        // function "end" is "End" when the engine's End key name came first (ui_FreeLayoutInventory.end was "not found"
        // on every bag stash, run 2026-12-02 17:22:13). A class's UField children are its functions.
        for (API::UStruct* c = o_->get_class(); c != nullptr && fn_ == nullptr; c = c->get_super())
            for (API::UField* f = c->get_children(); f != nullptr && fn_ == nullptr; f = f->get_next()) {
                auto* n = f->get_fname();
                if (n != nullptr && _wcsicmp(n->to_string().c_str(), name) == 0) fn_ = (API::UFunction*)f;
            }
        if (fn_ != nullptr) buf_.assign((size_t)std::max(256, fn_->get_properties_size() + 16), 0);
    }
    bool ok() const { return fn_ != nullptr; }
    template <class T> bool set(const wchar_t* p, const T& v) {
        auto* pr = prop(p);
        if (pr == nullptr) return false;
        std::memcpy(buf_.data() + pr->get_offset(), &v, sizeof(T));
        return true;
    }
    template <class T> bool get(const wchar_t* p, T& v) const {
        auto* pr = prop(p);
        if (pr == nullptr) return false;
        std::memcpy(&v, buf_.data() + pr->get_offset(), sizeof(T));
        return true;
    }
    bool run() { if (!ok()) return false; o_->process_event(fn_, buf_.data()); return true; }
private:
    // Parameter by name, case-insensitive like UE's FName. UEVR's find_property compares the exact text, and an FName
    // keeps the casing it was first made with: the game's actionOptionIndex params are "Player"/"Action" (SDK dump),
    // so "player" was never found (run 2026-12-01_01-05-01: "actionOptionIndex not found" on every sliding-door grip).
    API::FProperty* prop(const wchar_t* p) const {
        if (fn_ == nullptr) return nullptr;
        if (auto* pr = fn_->find_property(p)) return pr;
        for (API::FField* f = fn_->get_child_properties(); f != nullptr; f = f->get_next()) {
            auto* n = f->get_fname();
            if (n != nullptr && _wcsicmp(n->to_string().c_str(), p) == 0) return (API::FProperty*)f;
        }
        return nullptr;
    }
    API::UObject* o_ = nullptr;
    API::UFunction* fn_ = nullptr;
    std::vector<uint8_t> buf_;
};

inline bool alive(API::UObject* o) { return o != nullptr && API::UObjectHook::exists(o); }

class GrabGlue {
public:
    grab::Machine m;
    std::function<void(const std::string&)> event;
    std::function<void(bool down)> use_key;          // the game's "use" key (E), down / up
    std::function<bool(V3&)> head;                    // head position (world cm)
    std::function<bool(V3&, float&, float&)> head_rot; // head position, yaw, pitch (world cm, degrees)
    shoulder::Zones zones;                            // shoulder backpack zones (stash_* settings)
    bool log_probe = true;                            // grab_log: one line per grip press (what was found)
    std::function<bool(API::UObject*, std::string&)> handle_only;   // look target is a closed sliding door (slide_game.hpp)
    API::UObject* prefer = nullptr;   // lid_game.hpp: a lid just taken off at a palm wins the nearest-prop pick and never joins the carried box with both hands

    // p: the pad as the mapper will see it (holster / keypad masks already applied). raw: the physical buttons.
    // blocked: no new pick-ups. abort: give everything back.
    // for door_game.hpp
    static API::UObject* obj_prop_pub(API::UObject* o, const wchar_t* name) { return obj_prop(o, name); }
    static std::string name_pub(API::UObject* o) { return name_of(o); }

    // The hand the machine runs for now (it holds, pulls or was last pressed); eat and the backpack follow it.
    int active_side(int use_side) const { return side_ < 0 ? use_side : side_; }
    // collide_game.hpp: hands don't shove what is being pulled, nor the free hand's second object (the game-carried one
    // is already left out as grabbing_actor)
    API::UObject* pull_target() const { return (s2_.state() != grab::S2::Idle && s2_.state() != grab::S2::Pass && alive(s2_actor_)) ? s2_actor_ : target_actor_; }
    bool two_handed() const { return two_; }
    // climb_game.hpp: this hand's grip belongs to hand pickup (it holds, carries, pulls or catches something)
    bool hand_engaged(int side) const {
        const auto st = m.state();
        const bool main = side_ == side && st != grab::St::Idle && st != grab::St::Pass && st != grab::St::Masked && st != grab::St::Armed;
        const auto s2 = s2_.state();
        const bool second = s2_side_ == side && s2 != grab::S2::Idle && s2 != grab::S2::Pass && s2 != grab::S2::Armed;
        return main || (two_ && two_side_ == side) || second;
    }
    // climb_game.hpp: a loose object or a pile within pickup reach of the palm (a grip there picks it up, not climbs)
    bool pickup_at(API::UObject* pawn, V3 palm) {
        API::UObject* a = nullptr; API::UObject* c = nullptr; float d = 1e9f;
        if (near_prop(pawn, palm, nullptr, a, c, d) && d <= m.s.reach_cm) return true;
        return pile_at(pawn, palm, c, d) != nullptr;
    }
    bool usable_pub(API::UObject* actor) { return implements_player(actor); }   // int_player_C: the game's E does something
    // Hands holding a broom by its handle (bit 0 left, 1 right): votv_hands.lua places those hand meshes with grab_broom_hand_*.
    int broom_hands() const {
        if (!grip_.on || !grip_.broom || side_ < 0) return 0;
        return (1 << side_) | (two_ ? (1 << two_side_) : 0);
    }
    // New control scheme (physmod.hpp, user 2026-12-03): a plain grip on the Use hand is the game's E. The rules the hand
    // pick-up applied to a grip it passed on to the game still hold (closed sliding door, single-page note, touch reach),
    // plus: a loose object the hand could take is not lifted by the game's flat E (that is grip+trigger; the game's E on
    // it would only make a floating carry that gets dropped). Chairs and couches (a seat child) keep the E: it sits.
    // layer: the other grip is held (plain E, as before). Returns why the E is kept from the game, "" = send it.
    std::string interact_veto(int side, bool layer, handmesh::HandMeshes& hands) {
        if (!m.s.on || layer) return "";
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr || !is_player(pawn)) return "";
        if (alive(obj_prop(pawn, L"grabbing_component"))) return "";   // carrying: E is the game's own drop/use
        API::UObject* la = obj_prop(pawn, L"lookAtActor");
        std::string n;
        if (handle_only && alive(la)) { handle_only(la, n); if (!n.empty()) return "its target is the closed sliding door " + n + ": grip+trigger on the red handle opens it"; }
        if (m.s.note_pickup && alive(la)) { const int pg = note_pages(la); if (pg >= 0 && pg <= 1) return "single-page note " + name_of(la) + ": no reading menu (grip+trigger picks it up)"; }
        V3 palm, fx, fy, fz;
        const uint8_t* hr = pawn->get_property_data<uint8_t>(L"HitResult");
        if (!m.s.far_use && hr != nullptr && (hr[0x5D] & 1) && hands.palm_world(side, palm, fx, fy, fz)) {
            float ip[3]; std::memcpy(ip, hr + 0x18, sizeof ip);
            const V3 d{ip[0] - palm.x, ip[1] - palm.y, ip[2] - palm.z};
            const float use_d = std::sqrt(d.dot(d));
            if (use_d > m.s.use_reach_cm) {
                char b[160]; snprintf(b, sizeof b, "its target is %.0f cm from the palm, touch reach %.0f cm: not used from afar", use_d, m.s.use_reach_cm);
                return b;
            }
        }
        std::string why;
        if (alive(la) && !seat_child(la) && loose_prop(la, why)) {
            API::UObject* root = nullptr;
            Call r(la, L"K2_GetRootComponent");
            if (r.run()) r.get(L"ReturnValue", root);
            if (simulating(root)) return name_of(la) + " is a loose object: grip+trigger picks it up (plain grip would only make the game lift it from afar)";
        }
        return "";
    }

    // use_side: the dominant hand (1 = right, 0 when left-handed): its grip is the game's E, the other grip the
    // layer. With grab_either_hand the other hand picks up and pulls too: the machine moves to whichever hand
    // pressed its grip while it was idle (the dominant one on a tie). Only one hand at a time (the game carries
    // one loose object); the other hand can join the held object (two hands) and take it over (swap).
    void tick(votv::PadState& p, uint16_t raw, double t, int use_side, bool blocked, bool abort, handmesh::HandMeshes& hands) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        const int dom = use_side ? 1 : 0, off = 1 - dom;
        const bool rawg[2] = {(raw & bits[0]) != 0, (raw & bits[1]) != 0};
        const bool pressed[2] = {rawg[0] && !raw_was_[0], rawg[1] && !raw_was_[1]};
        raw_was_[0] = rawg[0]; raw_was_[1] = rawg[1];
        for (int s = 0; s < 2; ++s) if (pressed[s] || !rawg[s]) join_tried_[s] = false;
        pins_restore(hands);   // hands stuck on a cart handle go back on their controllers first (true palms below)
        if (side_ < 0) side_ = dom;
        if (!m.s.either_hand && side_ != dom && (m.state() == grab::St::Idle || m.state() == grab::St::Pass || m.state() == grab::St::Masked)) {
            side_ = dom; m.new_hand(); have_prev_ = false;
        }
        if (m.state() == grab::St::Idle && !abort) {   // a new grip press picks the hand
            int s = side_;
            if (pressed[dom]) s = dom;
            else if (pressed[off] && m.s.either_hand && !rawg[dom]) s = off;
            if (s != side_) { side_ = s; m.new_hand(); have_prev_ = false; grip_was_ = false; }
        }

        API::UObject* pawn = abort ? nullptr : API::get()->get_local_pawn(0);
        if (pawn != nullptr && !is_player(pawn)) pawn = nullptr;
        if (pawn != pawn_) { pawn_ = pawn; target_actor_ = target_comp_ = nullptr; two_ = false; }
        API::UObject* grabbing = pawn ? obj_prop(pawn, L"grabbing_component") : nullptr;
        const bool carrying = alive(grabbing);

        // ---- two hands: join, swap, let go (before the machine, so it sees the hand that now holds) ----
        bool rebind = false;
        {
            const int sec = 1 - side_;
            if (two_) {
                if (!carrying || m.state() != grab::St::Hold || abort || blocked) {
                    two_ = false; if (event) event("grab: two hands -> one (no longer held)");
                } else if (!rawg[side_] && rawg[sec]) {
                    if (event) event(std::string("grab: two hands -> ") + (sec ? "right" : "left") + " hand only (swapped hands)");
                    two_ = false; side_ = sec; rebind = true; have_prev_ = false;
                } else if (!rawg[sec]) {
                    if (event) event(std::string("grab: two hands -> ") + (side_ ? "right" : "left") + " hand only (other hand let go)");
                    two_ = false; rebind = true;
                }
            } else if (m.s.two_hand && (pressed[sec] || (rawg[sec] && !join_tried_[sec] && grabs_heavy(pawn) && (s2_.state() == grab::S2::Idle || s2_.state() == grab::S2::Pass))) && prefer == nullptr
                       && m.state() == grab::St::Hold && carrying && pawn != nullptr && !blocked && (p.buttons & bits[sec]) != 0) {
                // heavy props: a second grip pressed while the first was still taking it (both grips at once, run
                // 2026-12-03 37719039: right grip 0 ms after the left, before Hold) joins once Hold starts
                join_tried_[sec] = true;
                V3 pa, ax, ay, az, pb, bx, by, bz, o, e; float r;
                if (hands.palm_world(side_, pa, ax, ay, az) && hands.palm_world(sec, pb, bx, by, bz) && bounds(grabbing, o, e, r)) {
                    const float d = grab::box_dist(gv(pb), gv(o), gv(e));
                    char b[200];
                    // a different loose object or a pile closer to this palm than the held one: the free hand takes that
                    // (run 2026-12-03 01:23:48: grips at a chip pile beside the held clump joined the clump instead)
                    API::UObject* oa = nullptr; API::UObject* oc = nullptr; API::UObject* opc = nullptr; float od = 1e9f, opd = 1e9f;
                    const bool other = m.s.second && d > 0.5f
                                       && ((near_prop(pawn, pb, obj_prop(pawn, L"grabbing_actor"), oa, oc, od) && od < d)
                                           || (m.s.piles && (oa = pile_at(pawn, pb, opc, opd)) != nullptr && (od = opd) < d));
                    if (other) {
                        snprintf(b, sizeof b, "grab: %s grip: %s is closer (%.1f cm) than the held object (%.1f cm): second object, not joined", sec ? "right" : "left", name_of(oa).c_str(), od, d);
                    } else if (d <= m.s.two_reach_cm && two_begin(grabbing, pa, ax, pb, bx)) {
                        two_ = true; two_side_ = sec;
                        snprintf(b, sizeof b, "grab: %s hand joins: held with both hands (%.1f cm from the object, limit %.0f cm)", sec ? "right" : "left", d, m.s.two_reach_cm);
                        if (m.s.haptic) buzz(sec, m.s.haptic_amp);
                    } else snprintf(b, sizeof b, "grab: %s grip %.0f cm from the held object (limit %.0f cm): not joined", sec ? "right" : "left", d, m.s.two_reach_cm);
                    if (event) event(b);
                }
            }
            // the dominant grip (E) pressed while the other hand runs the machine: kept from the game (E while carrying
            // is the game's drop, and the game can't take a second object)
            for (int s = 0; s < 2; ++s) {
                if (pressed[s] && s == dom && side_ != dom && m.state() != grab::St::Idle && m.state() != grab::St::Pass) kill_[s] = true;
                if (!rawg[s]) kill_[s] = false;
            }
        }
        const int side = side_, sec = 1 - side_;
        const uint16_t use_bit = bits[side], layer_bit = bits[sec];

        // ---- second object in the free hand (the mod's own physics handle, see second_*) ----
        const bool s2_busy = s2_.state() != grab::S2::Idle && s2_.state() != grab::S2::Pass;
        if (!s2_busy) s2_side_ = sec;
        const int fh = s2_side_;   // the free hand
        V3 fpalm, ffx, ffy, ffz;
        const bool have_free = pawn != nullptr && hands.palm_world(fh, fpalm, ffx, ffy, ffz);
        const bool game_hand_busy = m.state() == grab::St::Hold || m.state() == grab::St::Pull || m.state() == grab::St::Catch;
        grab::In2 in2;
        in2.t = t;
        in2.grip = rawg[fh];
        in2.allowed = m.s.on && m.s.second && pawn != nullptr && !blocked && !abort && have_free && carrying && game_hand_busy && !two_ && fh != side
                      && (p.buttons & bits[fh]) != 0;
        bool s2_scan = in2.allowed && m.s.pull && m.s.pull_palm && s2_.state() == grab::S2::Idle && (!rawg[fh] || pressed[fh]);
        if (s2_scan) { V3 hd2; scan_skip_ = obj_prop(pawn, L"grabbing_actor"); scan(fh, pawn, fpalm, ffz, t, (head && head(hd2)) ? &hd2 : nullptr); scan_skip_ = nullptr; }
        if (pressed[fh] && in2.allowed && s2_.state() == grab::S2::Idle) {
            API::UObject* ca = nullptr; API::UObject* cc = nullptr; float d = 0;
            std::string why;
            // Piles (chip/trash) hand out one item each: take_from_pile() at the grab (run 2026-12-03 01:23-01:24: the free
            // hand gripped at chip piles while carrying a clump, "nothing at this palm" every time: piles were skipped).
            const bool cand_ok = alive(cand_a_[fh]) && alive(cand_c_[fh]);
            const bool cand_prop = cand_ok && simulating(cand_c_[fh]);
            const bool cand_pile = cand_ok && !cand_prop && m.s.piles && pile_kind(cand_a_[fh]) != 0;
            API::UObject* pc = nullptr; float pd = 1e9f; API::UObject* pile = nullptr;
            s2_pile_ = nullptr;
            if (near_prop(pawn, fpalm, obj_prop(pawn, L"grabbing_actor"), ca, cc, d)) { in2.at_palm = true; s2_actor_ = ca; s2_comp_ = cc; }
            else if (m.s.piles && (pile = pile_at(pawn, fpalm, pc, pd)) != nullptr) { in2.at_palm = true; s2_pile_ = s2_actor_ = ca = pile; s2_comp_ = pc; }
            else if (m.s.catch_on && !cand_prop && !cand_pile) in2.incoming = incoming(pawn, fpalm, obj_prop(pawn, L"grabbing_actor"), fh, t);
            else if (cand_prop) { in2.at_cand = true; s2_actor_ = cand_a_[fh]; s2_comp_ = cand_c_[fh]; }
            else if (cand_pile) { in2.at_cand = true; s2_pile_ = s2_actor_ = cand_a_[fh]; s2_comp_ = cand_c_[fh]; }
            if (log_probe && event) {
                char b[240];
                const std::string what = in2.at_palm ? (s2_pile_ ? "pile " + name_of(ca) + " at the palm: one item out of it" : "second object " + name_of(ca) + " at the palm")
                                       : in2.at_cand ? ("palm aims at " + std::string(s2_pile_ ? "pile " : "") + name_of(s2_actor_) + " (pull)") : std::string("nothing at this palm");
                snprintf(b, sizeof b, "grab2: %s grip while the %s hand carries: %s", fh ? "right" : "left", side ? "right" : "left", what.c_str());
                event(b);
            }
        }
        if (s2_.state() == grab::S2::Seek && pawn != nullptr && have_free) {
            API::UObject* ca = nullptr; API::UObject* cc = nullptr; float d = 0;
            if (catch_probe(pawn, fpalm, obj_prop(pawn, L"grabbing_actor"), ca, cc, d)) {
                in2.at_palm = true; s2_actor_ = ca; s2_comp_ = cc;
                if (event) { char b[200]; snprintf(b, sizeof b, "grab2: catch: %s reached the %s palm (%.1f cm)", name_of(ca).c_str(), fh ? "right" : "left", d); event(b); }
            }
        }
        if (s2_.state() == grab::S2::Armed) in2.target_ok = alive(s2_actor_) && alive(s2_comp_);
        in2.held_ok = alive(s2_actor_) && alive(s2_comp_) && pawn != nullptr && !abort && handle2_pawn_ == pawn;
        {
            V3 hd2;
            s2_motion_.update(t, have_free && head && head(hd2), fpalm, ffx, ffy, ffz, hd2);
            in2.turn_dps = s2_motion_.turn; in2.close_cms = s2_motion_.close;
        }
        const grab::Out2 o2 = s2_.step(in2, m.s);
        if (!o2.event.empty() && event) event(o2.event + (fh ? " [right hand]" : " [left hand]"));
        second_apply(o2, pawn, t, fh, have_free, fpalm, ffx, ffy, ffz, hands);
        if (o2.mask) p.buttons &= ~bits[fh];
        if (o2.haptic > 0) buzz(fh, o2.haptic);
        const bool s2_holds = s2_.state() != grab::S2::Idle && s2_.state() != grab::S2::Pass;


        grab::In in;
        in.t = t;
        in.grip = rawg[side];
        in.other_mask = in.grip && !(p.buttons & use_bit);
        in.layer = rawg[sec] && !two_ && !(s2_holds && s2_side_ == sec);
        in.blocked = blocked;
        in.abort = abort;
        if (pawn == nullptr) in.abort = true;
        in.grabbing = carrying;
        in.heavy = in.grabbing && pawn->get_bool_property(L"grabsHeavy");

        V3 palm, fx, fy, fz, hd;
        const bool have_hand = pawn != nullptr && hands.palm_world(side, palm, fx, fy, fz);
        const bool have_head = have_hand && head && head(hd);
        if (!have_hand) in.blocked = true;
        motion(t, have_hand && have_head, palm, fx, fy, fz, hd, in);
        in.at_shoulder = !two_ && !in.heavy && shoulder_zone(pawn, t, have_hand, palm, side);   // a dragged cart never goes in the backpack
        float carry_d = -1;   // the game's carried component: its bounds' distance from the palm
        if (in.grabbing && have_hand) {
            V3 o, e; float r;
            if (bounds(grabbing, o, e, r)) carry_d = grab::box_dist(gv(palm), gv(o), gv(e));
        }
        in.foreign_near = carry_d >= 0 && carry_d <= m.s.adopt_cm;

        // palm aim (pull candidates) while idle, for each hand that may pull and isn't gripping
        bool can_scan[2] = {false, false};
        for (int s = 0; s < 2; ++s) {
            V3 sp, sx, sy, sz;
            // (!rawg || pressed): the press tick still scans and keeps the candidate for probe(); the both-hands build
            // used !rawg alone, which cleared it on every press (run 2026-12-01_01-05-01: 0 pulls, "not aimed with the palm")
            can_scan[s] = m.s.pull && m.s.pull_palm && m.state() == grab::St::Idle && (!rawg[s] || pressed[s]) && !in.blocked && !in.abort && !in.grabbing
                          && (s == dom || m.s.either_hand) && pawn != nullptr && hands.palm_world(s, sp, sx, sy, sz);
            if (can_scan[s]) scan(s, pawn, sp, sz, t, have_head ? &hd : nullptr);
            // keeps the free hand's candidate from the second-object scan above (run 2026-12-02_01-10-26: this line cleared
            // it every tick, so every free-hand pull grip found "nothing at this palm" while touch pick-ups worked)
            else if (!(m.state() == grab::St::Armed && s == side) && !(s2_scan && s == fh)) cand_a_[s] = cand_c_[s] = nullptr;
        }
        const bool cand_seen = alive(cand_a_[side]) && alive(cand_c_[side]);   // scan() only keeps one the palm can see (clear line)

        if (in.grip && !grip_was_ && m.state() == grab::St::Idle && !in.blocked && !in.abort && !in.layer && !in.other_mask && !in.grabbing) {
            probe(pawn, palm, in, cand_seen, side, side == dom);
            if (!in.at_palm && !in.at_ray && m.s.catch_on) in.incoming = incoming(pawn, palm, s2_actor_, side, t);
        }
        if (m.state() == grab::St::Seek && pawn != nullptr && have_hand && !in.grabbing) {
            API::UObject* ca = nullptr; API::UObject* cc = nullptr; float d = 0;
            if (catch_probe(pawn, palm, s2_actor_, ca, cc, d)) {
                in.at_palm = true; target_actor_ = ca; target_comp_ = cc;
                if (event) { char b[200]; snprintf(b, sizeof b, "grab: catch: %s reached the %s palm (%.1f cm)", name_of(ca).c_str(), side ? "right" : "left", d); event(b); }
            }
        }
        if (in.grip && !grip_was_ && m.state() == grab::St::Idle && pawn != nullptr && have_hand) {
            // where the game's E would act: its look hit (HitResult, updated from the hand ray each tick)
            const uint8_t* hr = pawn->get_property_data<uint8_t>(L"HitResult");
            if (hr != nullptr && (hr[0x5D] & 1)) {   // FHitResult.bBlockingHit (bit 0 at 0x5D), ImpactPoint at 0x18
                float ip[3]; std::memcpy(ip, hr + 0x18, sizeof ip);
                const V3 d{ip[0] - palm.x, ip[1] - palm.y, ip[2] - palm.z};
                in.use_d = std::sqrt(d.dot(d));
            }
            if (handle_only) handle_only(obj_prop(pawn, L"lookAtActor"), in.handle_only);   // slide_game.hpp
            if (m.s.note_pickup) {   // E on a single-page note is Read; the user wants no reading menu for those
                API::UObject* la = obj_prop(pawn, L"lookAtActor");
                const int pg = note_pages(la);
                if (pg >= 0 && pg <= 1) in.no_read = name_of(la);
            }
        }
        grip_was_ = in.grip;
        if (m.state() == grab::St::Armed) in.target_ok = alive(target_actor_) && alive(target_comp_);

        const grab::Out o = m.step(in);
        if (!o.event.empty() && event) event(o.event + (side != dom ? (side ? " [right hand]" : " [left hand]") : ""));
        if (m.state() != grab::St::Hold) two_ = false;
        if (o.stash) {
            const bool ok = stash(pawn, palm);
            const std::string e = m.stash_done(ok, t);
            if (!e.empty() && event) event(e);
            if (ok && m.s.haptic) buzz(side, m.s.haptic_amp);
        }
        if (o.drop_now && pawn != nullptr) {
            Call d(pawn, L"dropGrabObject");   // the game's own drop (ReleaseComponent, heavy constraints, objectDropped)
            const bool ok = d.run();
            if (event) {
                char b[200];
                snprintf(b, sizeof b, "grab: dropped %s (%.0f cm from the palm, heavy %d)%s", name_of(obj_prop(pawn, L"grabbing_actor")).c_str(), carry_d, in.heavy ? 1 : 0, ok ? "" : " - dropGrabObject not found");
                event(b);
            }
        }
        if (o.mask) p.buttons &= ~use_bit;
        if (two_) p.buttons &= ~layer_bit;   // the joined hand's grip stays the mod's (no layer, no E)
        for (int s = 0; s < 2; ++s) if (kill_[s]) p.buttons &= ~bits[s];
        if (direct_ && (o.e_down || o.e_up)) {
            // seat props: the game's pick-up without the E (see seat_child); the machine still waits for the carry
            if (o.e_up && pawn != nullptr && alive(target_actor_) && alive(target_comp_)) {
                Call k(pawn, L"pickupObjectDirect");
                const bool ok = k.set(L"actor", target_actor_) && k.set(L"component", target_comp_) && k.run();
                if (event) event(std::string("grab: ") + name_of(target_actor_) + " has a seat: picked up with the game's pickupObjectDirect instead of E (E on the seat sits)" + (ok ? "" : " - call failed"));
            }
            if (o.e_up) direct_ = false;
        } else {
            if (o.e_down && use_key) use_key(true);
            if (o.e_up && use_key) use_key(false);
        }
        if (o.haptic > 0) buzz(side, o.haptic);

        // in the hand / in flight: the game's carry reads grabLen and grabTargetRotation on its next tick
        const bool heavy = pawn != nullptr && pawn->get_bool_property(L"grabsHeavy");
        bool locked = false;
        V3 lock_s, lock_t;
        // The game's carry target is the look ray's end (camera + forward x grabLen); votv_hand_aim.lua drives that ray
        // from the right controller. Any other hand (and both hands) aims the ray at its own target instead.
        auto lock_on = [&](V3 T) {
            V3 d = T - hd;
            float dl = std::sqrt(d.dot(d));
            const V3 dir = dl > 5.f ? d * (1.f / dl) : fx;
            const float L = std::max(dl, 20.f);
            lock_s = T - dir * L; lock_t = T; locked = true;
            set_len(pawn, L);
        };
        if (pawn != nullptr && in.grabbing && !heavy) {
            if (o.pull == 0) {
                begin_carry(pawn, grabbing, true);
                V3 bo, be; float br;
                pull_from_ = bounds(grabbing, bo, be, br) ? bo : palm;
            }
            if (o.hold_begin || rebind) {
                if (o.hold_begin) begin_carry(pawn, grabbing, false);
                capture_rel(pawn, fx, fy, fz);
                if (have_hand) setup_grip(pawn, grabbing, side, palm, fx, fy, fz, hands);
            }
            if (o.pull > 0) {
                if (side == kRaySide || !have_head) set_len(pawn, pull_d0_ + (hold_len_ - pull_d0_) * o.pull);
                else lock_on(pull_from_ + ((palm + fx * hold_len_) - pull_from_) * o.pull);
            }
            if (o.hold && two_) {
                V3 pb, bx, by, bz, T;
                if (have_hand && have_head && hands.palm_world(two_side_, pb, bx, by, bz) && two_target(pawn, palm, fx, pb, bx, T)) lock_on(T);
            } else if (o.hold) {
                ctl_ = grab::M{gv(fx), gv(fy), gv(fz)};
                { V3 cx, cy, cz; if (have_hand && hands.frame_axes(side, cx, cy, cz)) ctl_ = grab::M{gv(cx), gv(cy), gv(cz)}; }
                if (have_hand && grip_.broom) broom_place(side, fx, fy, fz, hands);   // Broom > Placement values apply live
                if (have_hand) turn_with_hand(pawn, side, fx, fy, fz);
                V3 T;
                if (have_hand && have_head && hold_spot(side, palm, fx, fy, fz, hands, T)) lock_on(T);   // aimed from the head side
                else if (have_hand && have_head && side != kRaySide) lock_on(palm + fx * hold_len_);
                else set_len(pawn, hold_len_);
            }
        } else if (pawn != nullptr && in.grabbing && heavy && hv_.on) {
            heavy_hold(pawn, grabbing, o, rebind, have_hand, palm, hands);
        } else grip_ = {};
        if (lift_own_ && !(pawn != nullptr && in.grabbing && heavy && hv_.on && m.state() == grab::St::Hold)) {
            lift_own_ = false;
            if (alive(handle2_)) { Call c(handle2_, L"ReleaseComponent"); c.run(); }
            if (event) event("grab: heavy lift: let go (the mod's handle released)");
        }
        if (speed_set_ && !(pawn != nullptr && in.grabbing && heavy && hv_.on)) {   // let go: the game's own speed again
            speed_set_ = false;
            if (pawn != nullptr) { Call u(pawn, L"updateSpeed"); u.run(); }
        }
        // heavy grip tap: the game's Shift+E (corner) or plain E (drag / cart handle) decides on the E release from input_run
        const bool hv_tap = pawn != nullptr && hv_.on && m.state() == grab::St::Tap;
        if (hv_tap) { pawn->set_bool_property(L"input_run", hv_.corner); run_forced_ = true; }
        else if (run_forced_) { if (pawn != nullptr) pawn->set_bool_property(L"input_run", false); run_forced_ = false; }
        follow(pawn, pawn != nullptr && in.grabbing && !heavy && o.hold && m.s.exact);
        if (!o.hold) grip_.on = grip_.on && in.grabbing;
        // The look ray is no longer locked on an idle candidate (user 2026-11-30: the HUD bracket it produced is
        // misaligned; it also kept the look ray off where the hand points). The candidate is marked in the world.
        if (hv_tap) aim(false, false, nullptr, palm, hd, have_head, &hv_.aim_s, &hv_.aim_t);   // look hit = the palm's contact point
        else aim(o.aim, m.far_target(), target_comp_, palm, hd, have_head, locked ? &lock_s : nullptr, &lock_t);
        highlight(false, t);   // keep the game's flat HUD bracket hidden
        API::UObject* glow_a = nullptr; API::UObject* glow_c = nullptr;
        if (m.s.pull_hl && pawn != nullptr) {
            if (m.state() == grab::St::Armed && m.far_target()) { glow_a = target_actor_; glow_c = target_comp_; }
            else for (int s : {dom, off}) if (can_scan[s] && alive(cand_a_[s]) && alive(cand_c_[s])) { glow_a = cand_a_[s]; glow_c = cand_c_[s]; break; }
            else if (s2_.state() == grab::S2::Armed) { glow_a = s2_actor_; glow_c = s2_comp_; }
            else if (s2_scan && alive(cand_a_[fh]) && alive(cand_c_[fh])) { glow_a = cand_a_[fh]; glow_c = cand_c_[fh]; }
        }
        world_glow(pawn, glow_a, glow_c, t);
        pose(hands, side, o.pose);
        if (two_) pose(hands, two_side_, grab::Pose::Grab);
        else if (s2_.state() == grab::S2::Hold && s2_side_ == sec) second_pose(hands, sec);
        else if (o2.pose == grab::Pose::Open && s2_side_ == sec) pose(hands, sec, grab::Pose::Open);
        else hands.set_override(sec, false, nullptr);
        if (m.state() == grab::St::Idle || m.state() == grab::St::Pass) { target_actor_ = target_comp_ = nullptr; hv_.on = false; direct_ = false; }
    }

private:
    static constexpr int kRaySide = 1;   // votv_hand_aim.lua: the game's look ray follows the right controller
    int side_ = -1;                      // the hand the machine runs for (0 left, 1 right), -1 = not chosen yet
    bool raw_was_[2] = {false, false};
    bool kill_[2] = {false, false};      // that grip is kept from the game until released (see tick)
    bool two_ = false;                   // held with both hands
    int two_side_ = 0;                   // the joined hand
    grab::TwoHold two_hold_;
    V3 pull_from_{};                     // where a pulled object started (off-hand pulls fly from here to the palm)

    // ---- second object (free hand) ----
    struct Motion {   // hand turn speed and closing speed towards the head, lightly smoothed (as motion())
        bool have = false; double t0 = 0; grab::M rot; float head_d = 0, turn = 0, close = 0;
        void update(double t, bool ok, V3 palm, V3 fx, V3 fy, V3 fz, V3 hd) {
            if (!ok) { have = false; turn = close = 0; return; }
            const grab::M r{gv(fx), gv(fy), gv(fz)};
            const float hdist = grab::len(grab::sub(gv(palm), gv(hd)));
            if (have) {
                const double dt = (t - t0) / 1000.0;
                if (dt > 0.002 && dt < 0.1) {
                    turn += (grab::angle_between(rot, r) / (float)dt - turn) * 0.5f;
                    close += ((head_d - hdist) / (float)dt - close) * 0.5f;
                }
            }
            rot = r; head_d = hdist; t0 = t; have = true;
        }
    };
    grab::Second s2_;
    int s2_side_ = 0;
    API::UObject* s2_actor_ = nullptr;
    API::UObject* s2_comp_ = nullptr;
    API::UObject* handle2_ = nullptr;   // the mod's PhysicsHandleComponent on the pawn
    API::UObject* handle2_pawn_ = nullptr;
    API::UObject* scan_skip_ = nullptr; // scan(): leave this actor out (the one already carried)
    Motion s2_motion_;
    grab::M s2_rel_;                    // object rotation in the hand frame
    grab::V s2_off_;                    // centre of mass in the hand frame
    V3 s2_from_{};                      // where a pulled second object started
    float s2_len_ = 10, s2_curl_ = 0.8f, s2_size_ = 5;
    API::UObject* s2_pile_ = nullptr;   // the pile the free hand takes its item from (take_from_pile at the grab)

    // ---- catching (St::Seek / S2::Seek) ----
    static bool lin_vel(API::UObject* comp, V3& v) {
        Call c(comp, L"GetPhysicsLinearVelocity");   // BoneName None (zeroed)
        return c.ok() && c.run() && c.get(L"ReturnValue", v);
    }
    // Loose simulating props (the game's rules) overlapping a sphere at the palm, leaving out skip.
    template <class F> void loose_near(API::UObject* pawn, V3 palm, float radius, API::UObject* skip, F&& each) {
        Call c(ksl(), L"SphereOverlapComponents");
        static uint8_t types[1] = {3};   // lib_obj_C.obj_phys
        handmesh::TArr<uint8_t> ta{types, 1, 1};
        API::UObject* ign[1] = {pawn};
        handmesh::TArr<API::UObject*> ia{ign, 1, 1};
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        API::UObject* none = nullptr;
        if (!(c.ok() && c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", palm) && c.set(L"SphereRadius", radius)
              && c.set(L"ObjectTypes", ta) && c.set(L"ComponentClassFilter", none) && c.set(L"ActorsToIgnore", ia) && c.set(L"OutComponents", out)
              && c.run() && c.get(L"OutComponents", out))) return;
        API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        for (int i = 0; i < out.num; ++i) {
            API::UObject* comp = out.data[i];
            if (!simulating(comp)) continue;
            Call g(comp, L"GetOwner");
            API::UObject* actor = nullptr;
            std::string why;
            if (!g.run() || !g.get(L"ReturnValue", actor) || actor == skip || !loose_prop(actor, why)) continue;
            each(actor, comp);
        }
    }
    // At a grip press with nothing at the palm: is a loose prop flying at this hand? (within catch_look_cm, faster than
    // catch_speed_cms, and closing in on the palm)
    bool incoming(API::UObject* pawn, V3 palm, API::UObject* skip, int side, double t) {
        bool found = false; std::string nm; float sp = 0, dist = 0;
        loose_near(pawn, palm, m.s.catch_look_cm, skip, [&](API::UObject* a, API::UObject* c) {
            if (found) return;
            V3 v, o, e; float r;
            if (!lin_vel(c, v) || !bounds(c, o, e, r)) return;
            const float speed = std::sqrt(v.dot(v));
            const V3 to = palm - o;
            if (speed < m.s.catch_speed_cms || v.dot(to) <= 0) return;   // too slow, or moving away from the palm
            found = true; nm = name_of(a); sp = speed; dist = std::sqrt(to.dot(to));
        });
        if (event && log_probe) {
            char b[200];
            if (found) snprintf(b, sizeof b, "grab: catch: %s flies at the %s hand (%.0f cm/s, %.0f cm away): waiting up to %.0f ms", nm.c_str(), side ? "right" : "left", sp, dist, m.s.catch_seek_ms);
            else snprintf(b, sizeof b, "grab: catch: nothing flying at the %s hand within %.0f cm", side ? "right" : "left", m.s.catch_look_cm);
            event(b);
        }
        (void)t;
        return found;
    }
    // While seeking: a loose prop within reach of the palm now, or within catch_ahead_ms along its own velocity
    // (a fast object can cross the reach sphere between two frames).
    bool catch_probe(API::UObject* pawn, V3 palm, API::UObject* skip, API::UObject*& best_a, API::UObject*& best_c, float& best) {
        best = 1e9f; best_a = best_c = nullptr;
        loose_near(pawn, palm, m.s.catch_look_cm, skip, [&](API::UObject* a, API::UObject* c) {
            V3 v{}, o, e; float r;
            if (!bounds(c, o, e, r)) return;
            lin_vel(c, v);
            float d = 1e9f;
            for (int k = 0; k <= 4; ++k) {   // now and 4 steps ahead over catch_ahead_ms
                const V3 ok = o + v * (m.s.catch_ahead_ms * 0.001f * (float)k / 4.f);
                d = std::min(d, grab::box_dist(gv(palm), gv(ok), gv(e)));
            }
            if (d <= m.s.reach_cm && d < best) { best = d; best_a = a; best_c = c; }
        });
        return best_c != nullptr;
    }
    // A loose prop (the game's rules, loose_prop) within reach of this palm, nearest by its bounds, leaving out skip.
    bool near_prop(API::UObject* pawn, V3 palm, API::UObject* skip, API::UObject*& best_a, API::UObject*& best_c, float& best) {
        best = 1e9f; best_a = best_c = nullptr;
        Call c(ksl(), L"SphereOverlapComponents");
        static uint8_t types[1] = {3};   // lib_obj_C.obj_phys
        handmesh::TArr<uint8_t> ta{types, 1, 1};
        API::UObject* ign[1] = {pawn};
        handmesh::TArr<API::UObject*> ia{ign, 1, 1};
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        API::UObject* none = nullptr;
        if (!(c.ok() && c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", palm) && c.set(L"SphereRadius", m.s.reach_cm)
              && c.set(L"ObjectTypes", ta) && c.set(L"ComponentClassFilter", none) && c.set(L"ActorsToIgnore", ia) && c.set(L"OutComponents", out)
              && c.run() && c.get(L"OutComponents", out))) return false;
        API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        for (int i = 0; i < out.num; ++i) {
            API::UObject* comp = out.data[i];
            if (!simulating(comp)) continue;
            Call g(comp, L"GetOwner");
            API::UObject* actor = nullptr;
            std::string why;
            if (!g.run() || !g.get(L"ReturnValue", actor) || actor == skip || !loose_prop(actor, why)) continue;
            V3 o, e; float r;
            if (!bounds(comp, o, e, r)) continue;
            const float d = actor == prefer ? -1.f : grab::box_dist(gv(palm), gv(o), gv(e));   // prefer: lid_game.hpp
            if (d < best) { best = d; best_c = comp; best_a = actor; }
        }
        return best_c != nullptr;
    }
    // The mod's physics handle, made once per pawn (Actor::AddComponentByClass).
    API::UObject* handle2(API::UObject* pawn) {
        if (handle2_pawn_ == pawn && alive(handle2_)) return handle2_;
        handle2_ = nullptr; handle2_pawn_ = pawn;
        auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.PhysicsHandleComponent");
        Call c(pawn, L"AddComponentByClass");
        struct Xf { float rot[4] = {0, 0, 0, 1}; float loc[4] = {0, 0, 0, 0}; float scale[4] = {1, 1, 1, 0}; } xf;   // FTransform (16-byte aligned)
        bool f = false;
        API::UObject* h = nullptr;
        if (cls == nullptr || !c.ok() || !c.set(L"Class", cls) || !c.set(L"bManualAttachment", f) || !c.set(L"relativeTransform", xf)
            || !c.set(L"bDeferredFinish", f) || !c.run() || !c.get(L"ReturnValue", h) || !alive(h)) {
            if (event) event(std::string("grab2: no physics handle (") + (cls == nullptr ? "PhysicsHandleComponent class not found" : "AddComponentByClass failed") + ")");
            return nullptr;
        }
        if (event) event("grab2: physics handle made on the player (AddComponentByClass)");
        handle2_ = h;
        return h;
    }
    // Grab with the mod's handle the way mainPlayer_C.pickupObject does a light carry: int_player.playerTryToGrab
    // (the object may take itself), playerGrabbed_pre (prop_C: SetLifeSpan(0), touched), then
    // GrabComponentAtLocationWithRotation(component, None, centre of mass, its rotation) and interpolation speed
    // clamp(1000 / mass, 5, 100).
    bool second_grab(API::UObject* pawn, std::string& why) {
        if (!alive(s2_actor_) || !alive(s2_comp_)) { why = "object gone"; return false; }
        {
            Call c(s2_actor_, L"playerTryToGrab");
            bool collected = false;
            if (c.ok() && c.set(L"Player", pawn) && c.run() && c.get(L"collected", collected) && collected) { why = "the object took itself (playerTryToGrab)"; return false; }
        }
        { Call c(s2_actor_, L"playerGrabbed_pre"); if (c.ok() && c.set(L"Player", pawn)) c.run(); }
        API::UObject* h = handle2(pawn);
        if (h == nullptr) { why = "no physics handle"; return false; }
        V3 com; grab::Rot rc{};
        { Call c(s2_comp_, L"GetCenterOfMass"); if (!c.run() || !c.get(L"ReturnValue", com)) { why = "no centre of mass"; return false; } }
        if (!ret(s2_comp_, L"K2_GetComponentRotation", rc)) { why = "no rotation"; return false; }
        // The same spring as the game's carry right now (grabHandle: its defaults, or the stiffer hold a hand carry uses),
        // so both hands' objects feel the same. Read at every grab: the joint is made from these values.
        float spring[5] = {0};
        if (API::UObject* gh = obj_prop(pawn, L"grabHandle"); alive(gh)) {
            const wchar_t* keys[] = {L"LinearStiffness", L"LinearDamping", L"AngularStiffness", L"AngularDamping", L"InterpolationSpeed"};
            for (int i = 0; i < 5; ++i) {
                auto* src = gh->get_property_data<float>(keys[i]);
                auto* dst = h->get_property_data<float>(keys[i]);
                if (src && dst) { *dst = *src; spring[i] = *src; }
            }
            h->set_bool_property(L"bInterpolateTarget", gh->get_bool_property(L"bInterpolateTarget"));
        }
        Call g(h, L"GrabComponentAtLocationWithRotation");
        if (!g.ok() || !g.set(L"Component", s2_comp_) || !g.set(L"Location", com) || !g.set(L"Rotation", rc) || !g.run()) { why = "GrabComponentAtLocationWithRotation failed"; return false; }
        float mass = 10;
        { Call c(s2_comp_, L"GetMass"); if (c.run()) c.get(L"ReturnValue", mass); }
        const bool interp = h->get_bool_property(L"bInterpolateTarget");
        if (interp) { Call c(h, L"SetInterpolationSpeed"); const float sp = std::clamp(1000.f / std::max(mass, 0.01f), 5.f, 100.f); if (c.set(L"NewInterpolationSpeed", sp)) c.run(); }
        { Call c(s2_actor_, L"playerGrabbed"); if (c.ok() && c.set(L"Player", pawn)) c.run(); }
        V3 o, e; float r;
        s2_size_ = bounds(s2_comp_, o, e, r) ? grab::mid_extent(gv(e)) : 5.f;
        s2_curl_ = m.curl_for(s2_size_);
        s2_len_ = m.hold_len(s2_size_);
        s2_from_ = com;
        char b[320];
        snprintf(b, sizeof b, "grab2: holding %s with the mod's handle (mass %.1f kg, size %.1f cm, curl %.2f; spring copied from the game's carry: linear %.0f/%.0f, angular %.0f/%.0f, interpolation %d)",
                 name_of(s2_actor_).c_str(), mass, s2_size_, s2_curl_, spring[0], spring[1], spring[2], spring[3], interp ? 1 : 0);
        if (event) event(b);
        return true;
    }
    void second_release(const char* why) {
        if (alive(handle2_)) { Call c(handle2_, L"ReleaseComponent"); c.run(); }
        if (event) event(std::string("grab2: let go of ") + name_of(s2_actor_) + " (" + why + ")");
        s2_actor_ = s2_comp_ = nullptr;
    }
    // The free hand's own frame (the second object is held where the hand took it, so no held-object adjust).
    static grab::M hand_frame(V3 fx, V3 fy, V3 fz) { return grab::M{gv(fx), gv(fy), gv(fz)}; }
    void second_capture(V3 palm, V3 fx, V3 fy, V3 fz) {
        V3 com; grab::Rot rc{};
        if (!alive(s2_comp_) || !ret(s2_comp_, L"K2_GetComponentRotation", rc)) return;
        { Call c(s2_comp_, L"GetCenterOfMass"); if (!c.run() || !c.get(L"ReturnValue", com)) return; }
        const grab::M H = hand_frame(fx, fy, fz);
        s2_rel_ = grab::mtm(H, grab::from_rot(rc));
        s2_off_ = grab::mtv(H, grab::sub(gv(com), gv(palm)));   // held where it is now (where the hand took it)
    }
    void second_target(V3 T, const grab::Rot& r) {
        if (!alive(handle2_)) return;
        Call c(handle2_, L"SetTargetLocationAndRotation");
        if (c.set(L"NewLocation", T) && c.set(L"NewRotation", r)) c.run();
    }
    void second_apply(const grab::Out2& o, API::UObject* pawn, double t, int side, bool have, V3 palm, V3 fx, V3 fy, V3 fz, handmesh::HandMeshes& hands) {
        (void)hands;
        if (o.grab) {
            std::string why;
            bool ok = pawn != nullptr && have;
            if (ok && s2_pile_ != nullptr) { ok = take_from_pile(pawn, s2_pile_, !s2_.far_target(), palm + fx * 12.f, why); s2_pile_ = nullptr; }
            if (!ok || !second_grab(pawn, why)) {
                std::string ev;
                s2_.fail(t, why.empty() ? "no hand" : why, ev);
                if (event) event(ev);
                s2_actor_ = s2_comp_ = nullptr;
                return;
            }
        }
        if (o.release) { second_release(o.event.empty() ? "released" : o.event.c_str()); return; }
        if (!have) return;
        if (o.hold_begin) second_capture(palm, fx, fy, fz);
        const grab::M H = hand_frame(fx, fy, fz);
        if (o.hold) {
            const grab::V d = grab::mv(H, s2_off_);
            second_target(palm + V3{d.x, d.y, d.z}, grab::to_rot(grab::mm(H, s2_rel_)));
        } else if (o.pull >= 0 && alive(s2_comp_)) {
            grab::Rot rc{};
            ret(s2_comp_, L"K2_GetComponentRotation", rc);
            const V3 end = palm + fx * s2_len_;
            second_target(s2_from_ + (end - s2_from_) * o.pull, rc);
        }
        (void)side;
    }
    void second_pose(handmesh::HandMeshes& hands, int side) {
        float curl[5];
        const int hp = m.s.hand_pose;
        const float c = hp == 2 ? m.s.hand_curl : hp == 1 ? 1.f : s2_curl_;
        for (float& f : curl) f = c;
        curl[0] = c * 0.8f;
        hands.set_override(side, true, curl, hp == 1);
    }
    void pose(handmesh::HandMeshes& hands, int side, grab::Pose ps) {
        float curl[5];
        const int hp = m.s.hand_pose;
        if (ps == grab::Pose::Grab && grip_.on && grip_.broom && m.s.broom_fingers) { hands.set_override(side, true, m.s.broom_curl[side & 1]); return; }
        if (ps == grab::Pose::Grab && hp == 2) { for (float& c : curl) c = m.s.hand_curl; curl[0] = m.s.hand_curl * 0.8f; hands.set_override(side, true, curl); }
        else if (ps == grab::Pose::Grab && (hp == 1 || (grip_.on && grip_.handle))) { for (float& c : curl) c = 1.f; hands.set_override(side, true, curl, true); }
        else if (ps == grab::Pose::Grab) { for (float& c : curl) c = curl_; curl[0] = curl_ * 0.8f; hands.set_override(side, true, curl); }
        else if (ps == grab::Pose::Open) { for (float& c : curl) c = 0.05f; hands.set_override(side, true, curl); }
        else hands.set_override(side, false, nullptr);
    }
    // Second hand joins: the object's rotation and centre of mass in the frame the two palms span (grab.hpp).
    bool two_begin(API::UObject* comp, V3 pa, V3 fa, V3 pb, V3 fb) {
        V3 com; grab::Rot rc{};
        if (!ret(comp, L"K2_GetComponentRotation", rc)) return false;
        { Call c(comp, L"GetCenterOfMass"); if (!c.run() || !c.get(L"ReturnValue", com)) return false; }
        V3 ab = pb - pa;
        if (ab.dot(ab) < 4.f) return false;   // palms closer than 2 cm: no direction between them
        const grab::M F = grab::two_frame(gv(pa), gv(pb), gv(fa), gv(fb));
        two_hold_ = grab::two_capture(F, gv((pa + pb) * 0.5f), grab::from_rot(rc), gv(com));
        return true;
    }
    // Both hands: turn the object with the two-hand frame and return where its centre of mass goes.
    bool two_target(API::UObject* pawn, V3 pa, V3 fa, V3 pb, V3 fb, V3& T) {
        V3 ab = pb - pa;
        if (ab.dot(ab) < 4.f) return false;
        const grab::M F = grab::two_frame(gv(pa), gv(pb), gv(fa), gv(fb));
        grab::M R; grab::V c;
        grab::two_apply(two_hold_, F, gv((pa + pb) * 0.5f), R, c);
        write_rot(pawn, grab::to_rot(R));
        T = V3{c.x, c.y, c.z};
        return true;
    }
    API::UObject* pawn_ = nullptr;
    int zone_ = -1;                    // shoulder zone the hand is in (shoulder::Zones), -1 none
    double zone_t_ = 0;
    API::UObject* target_actor_ = nullptr;
    API::UObject* target_comp_ = nullptr;
    API::UObject* cand_a_[2] = {nullptr, nullptr};   // palm-aim pull candidate per hand (actor, component)
    API::UObject* cand_c_[2] = {nullptr, nullptr};
    double scan_t_[2] = {-1e9, -1e9}, hl_t_ = -1e9;
    int hl_ = -1;                      // HUD bracket shown (1) / hidden (0) as last sent to votv_hand_aim.lua
    API::UClass* prop_cls_ = nullptr;
    API::UClass* swinger_cls_ = nullptr;   // prop_swinger_C: hinged doors, door_game.hpp handles them
    API::UClass* note_cls_ = nullptr;      // prop_notebook_C: notes, papers, clipboards, notebooks

    // Pages of a note as its reading menu counts them (ui_notebook.init: text_u when uneditable, else text); -1: not a note.
    int note_pages(API::UObject* actor) {
        if (!alive(actor)) return -1;
        if (note_cls_ == nullptr) note_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop_notebook.prop_notebook_C");
        if (note_cls_ == nullptr || !actor->is_a(note_cls_)) return -1;
        struct Arr { void* d; int32_t num, max; };
        auto* un = actor->get_property_data<uint8_t>(L"uneditable");
        auto* a = actor->get_property_data<Arr>(un && *un ? L"text_u" : L"text");
        return a ? a->num : 0;
    }
    API::UClass* int_player_cls_ = nullptr;   // int_player_C (game interface): actors with it are not grabbed by useAction 0624
    API::UClass* chip_pile_cls_ = nullptr;    // actorChipPile_C (+ _erie/_leaves/_wetConcrete)
    API::UClass* trash_pile_cls_ = nullptr;   // trashBitsPile_C
    bool implements_player(API::UObject* actor) {
        if (int_player_cls_ == nullptr) int_player_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/main/interfaces/int_player.int_player_C");
        if (int_player_cls_ == nullptr) return true;   // unknown: treat as int_player (not grabbed), fail closed
        Call c(ksl(), L"DoesImplementInterface");
        bool r = true;
        if (!c.set(L"TestObject", actor) || !c.set(L"Interface", int_player_cls_) || !c.run() || !c.get(L"ReturnValue", r)) return true;
        return r;
    }
    // Chip / trash pile within reach of the palm: the game picks these up with E (mainPlayer_C 182C9..18330: useAction,
    // then lookAtActor.playerGrabbed(self, hitResult); actorChipPile_C 0A36: spawns prop_garbageClump_C 25 cm up with
    // holdPlayer = player and calls player.pickupObjectDirect(clump); trashBitsPile_C 2937: spawns one trash item).
    // Piles (actor, its StaticMesh) whose actor overlaps the sphere at pos (all object types, class filter per pile class).
    struct Pile { API::UObject* a; API::UObject* c; };
    std::vector<Pile> piles_near(API::UObject* pawn, V3 pos, float radius) {
        if (chip_pile_cls_ == nullptr) chip_pile_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/actorChipPile.actorChipPile_C");
        if (trash_pile_cls_ == nullptr) trash_pile_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/trashBitsPile.trashBitsPile_C");
        std::vector<Pile> res;
        for (API::UClass* cls : {chip_pile_cls_, trash_pile_cls_}) {
            if (cls == nullptr) continue;
            Call c(ksl(), L"SphereOverlapActors");
            static uint8_t types[6] = {0, 1, 2, 3, 4, 5};
            handmesh::TArr<uint8_t> ta{types, 6, 6};
            handmesh::TArr<API::UObject*> ia{nullptr, 0, 0};
            if (!(c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", pos) && c.set(L"SphereRadius", radius) && c.set(L"ObjectTypes", ta)
                  && c.set(L"ActorClassFilter", cls) && c.set(L"ActorsToIgnore", ia) && c.run())) continue;
            handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
            if (!c.get(L"OutActors", out) || out.data == nullptr) continue;
            API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
            for (int i = 0; i < out.num; ++i) {
                API::UObject* a = out.data[i];
                API::UObject* sm = alive(a) ? obj_prop(a, L"StaticMesh") : nullptr;
                if (alive(sm)) res.push_back({a, sm});
            }
        }
        return res;
    }
    // 1 chip pile (actorChipPile_C), 2 trash pile (trashBitsPile_C), 0 neither.
    int pile_kind(API::UObject* a) {
        if (!alive(a)) return 0;
        if (chip_pile_cls_ == nullptr) chip_pile_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/actorChipPile.actorChipPile_C");
        if (trash_pile_cls_ == nullptr) trash_pile_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/trashBitsPile.trashBitsPile_C");
        if (chip_pile_cls_ != nullptr && a->is_a(chip_pile_cls_)) return 1;
        if (trash_pile_cls_ != nullptr && a->is_a(trash_pile_cls_)) return 2;
        return 0;
    }
    // The free hand takes one item out of a pile while the game's one carry is busy. The pile's own playerGrabbed ends in
    // player.pickupObjectDirect(item), which would replace that carry, so the item is made the way the game's other paths do:
    // actorChipPile_C.toClump() spawns the prop_garbageClump_C 25 cm up, destroys the pile and returns the clump (playerGrabbed
    // 0A36 also sets clump.holdPlayer = player, done here too); trashBitsPile_C.vacuumed(location) runs getTrashProp, spawns
    // one item inside the pile's bounds and destroys the pile on the last one (playerGrabbed 2937 is the same spawn plus the
    // pickup), and the new item is the loose prop near the pile that was not there before. Near grabs (to_hand) put the item
    // in the hand at once; a pull flies it from the pile.
    bool take_from_pile(API::UObject* pawn, API::UObject* pile, bool to_hand, V3 hand_at, std::string& why) {
        const int kind = pile_kind(pile);
        const std::string pname = name_of(pile);
        API::UObject* a = nullptr; API::UObject* c = nullptr;
        if (kind == 1) {
            Call t(pile, L"toClump");
            if (!t.ok() || !t.run() || !t.get(L"ReturnValue", a) || !alive(a)) { why = "the chip pile gave no clump (toClump)"; return false; }
            if (auto** hp = a->get_property_data<API::UObject*>(L"holdPlayer")) *hp = pawn;
            c = obj_prop(a, L"StaticMesh");
        } else if (kind == 2) {
            API::UObject* pm = obj_prop(pile, L"StaticMesh");
            V3 o, e; float r;
            if (!alive(pm) || !bounds(pm, o, e, r)) { why = "trash pile has no mesh"; return false; }
            API::UObject* skip = obj_prop(pawn, L"grabbing_actor");
            std::vector<API::UObject*> before;
            loose_near(pawn, o, r + 40.f, skip, [&](API::UObject* ba, API::UObject*) { before.push_back(ba); });
            Call v(pile, L"vacuumed");
            if (!v.ok() || !v.set(L"location", o) || !v.run()) { why = "the trash pile did not give an item (vacuumed)"; return false; }
            loose_near(pawn, o, r + 40.f, skip, [&](API::UObject* na, API::UObject* nc) {
                if (a == nullptr && std::find(before.begin(), before.end(), na) == before.end()) { a = na; c = nc; }
            });
            if (a == nullptr) { why = "the trash pile's new item was not found near it"; return false; }
        } else { why = "not a pile"; return false; }
        if (!alive(c) || !simulating(c)) { why = "the pile's item does not simulate"; return false; }
        if (to_hand) {
            bool f = false, tp = true;
            Call k(c, L"K2_SetWorldLocation");
            if (k.set(L"NewLocation", hand_at) && k.set(L"bSweep", f) && k.set(L"bTeleport", tp)) k.run();
            Call z(c, L"SetPhysicsLinearVelocity");
            V3 zero{};
            if (z.set(L"NewVel", zero) && z.set(L"bAddToCurrent", f)) z.run();
        }
        s2_actor_ = a; s2_comp_ = c;
        if (event) event("grab2: took " + name_of(a) + " out of pile " + pname + (to_hand ? " into the hand" : " (pulled from the pile)"));
        return true;
    }
    API::UObject* pile_at(API::UObject* pawn, V3 palm, API::UObject*& comp, float& dist) {
        API::UObject* best = nullptr; dist = 1e9f; comp = nullptr;
        for (const Pile& p : piles_near(pawn, palm, m.s.reach_cm + 30.f)) {   // actor-level overlap; the bounds distance decides
            V3 o, e; float rad;
            if (!bounds(p.c, o, e, rad)) continue;
            const float d = grab::box_dist(gv(palm), gv(o), gv(e));
            if (d <= m.s.reach_cm && d < dist) { dist = d; best = p.a; comp = p.c; }
        }
        return best;
    }
    API::UObject* glow_ = nullptr;         // ParticleSystemComponent: in-world highlight on the pull target
    API::UObject* glow_for_ = nullptr;     // the actor it is on
    API::UObject* glow_fx_ = nullptr;      // ParticleSystem eff_groundHighlight
    API::UObject* gps_ = nullptr;          // GameplayStatics default object
    double glow_t_ = -1e9, glow_fail_t_ = -1e9;
    API::UClass* player_cls_ = nullptr;
    API::UObject* ksl_ = nullptr;   // KismetSystemLibrary default object (static calls)
    bool grip_was_ = false, aiming_ = false, have_prev_ = false;
    double prev_t_ = 0;
    grab::M prev_rot_;
    float prev_head_d_ = 0, turn_s_ = 0, close_s_ = 0;
    float hold_len_ = 10, pull_d0_ = 100, curl_ = 0.8f, size_ = 5;
    grab::M rel_;
    grab::M ctl_;   // controller frame (votv_hands.lua `frame`): forward = where it points, up = its top; the adjust's frame
    // Exact follow (user 2026-12-01: "objects try to follow my hand but are very floaty", "all items float next to my
    // hand"). The game carries with grabHandle, a PhysicsHandle (mainPlayer defaults: LinearStiffness 100, damping 25,
    // AngularStiffness 1000, damping 50, target interpolated at grab_speed). Its drive is an acceleration spring, so a
    // held object hangs g/k = 980/100 = 9.8 cm below its target and settles in ~0.2 s. While a hand holds, the handle
    // is made stiff and critically damped (k 10000, d 200: sag 0.1 cm, ~10 ms) with no target interpolation; the
    // game's values are put back on release. Walls still stop the object (it is still a physics body).
    static constexpr float kStiff = 10000.f, kDamp = 200.f;
    bool follow_on_ = false, follow_interp_ = true;
    float follow_old_[5] = {100, 25, 1000, 50, 25};
    void follow(API::UObject* pawn, bool on) {
        API::UObject* h = pawn != nullptr ? obj_prop(pawn, L"grabHandle") : nullptr;
        if (!alive(h)) { follow_on_ = false; return; }
        float* f[5] = {h->get_property_data<float>(L"LinearStiffness"), h->get_property_data<float>(L"LinearDamping"),
                       h->get_property_data<float>(L"AngularStiffness"), h->get_property_data<float>(L"AngularDamping"),
                       h->get_property_data<float>(L"InterpolationSpeed")};
        for (float* p : f) if (p == nullptr) return;
        auto drive = [&](float ls, float ld, float as, float ad) {
            const wchar_t* fn[4] = {L"SetLinearStiffness", L"SetLinearDamping", L"SetAngularStiffness", L"SetAngularDamping"};
            const wchar_t* pn[4] = {L"NewLinearStiffness", L"NewLinearDamping", L"NewAngularStiffness", L"NewAngularDamping"};
            const float v[4] = {ls, ld, as, ad};
            for (int i = 0; i < 4; ++i) { Call c(h, fn[i]); if (c.set(pn[i], v[i])) c.run(); }   // each updates the live joint
        };
        if (on) {
            if (!follow_on_) {
                for (int i = 0; i < 5; ++i) follow_old_[i] = *f[i];
                follow_interp_ = h->get_bool_property(L"bInterpolateTarget");
                follow_on_ = true;
                if (event) {
                    char b[240];
                    snprintf(b, sizeof b, "grab: exact follow on: the carry spring is now stiffness %.0f, damping %.0f (game's %.0f/%.0f, angular %.0f/%.0f, interpolation %d at %.0f) so the object stays on the hand",
                             kStiff, kDamp, follow_old_[0], follow_old_[1], follow_old_[2], follow_old_[3], follow_interp_ ? 1 : 0, follow_old_[4]);
                    event(b);
                }
            }
            if (*f[0] != kStiff || *f[1] != kDamp || *f[2] != kStiff || *f[3] != kDamp) drive(kStiff, kDamp, kStiff, kDamp);
            if (h->get_bool_property(L"bInterpolateTarget")) h->set_bool_property(L"bInterpolateTarget", false);
            *f[4] = 10000.f;   // in case the target is still interpolated: one tick reaches it (the game's grab timeline writes it too)
        } else if (follow_on_) {
            follow_on_ = false;
            drive(follow_old_[0], follow_old_[1], follow_old_[2], follow_old_[3]);
            *f[4] = follow_old_[4];
            h->set_bool_property(L"bInterpolateTarget", follow_interp_);
            if (event) event("grab: exact follow off: the game's carry spring is back");
        }
    }
    struct GripSpot { bool on = false, handle = false, broom = false; grab::V spot, com; };   // component space (cm, scaled)
    V3 broom_mn_, broom_mx_, broom_s_;   // held broom's local bounds and scale (re-placed every tick: menu values live)
    // Held broom: grip spot and rotation from the current Broom menu values (grab::broom_grip), every tick.
    bool broom_place(int side, V3 fx, V3 fy, V3 fz, handmesh::HandMeshes& hands) {
        V3 cx, cy, cz;
        if (!hands.frame_axes(side, cx, cy, cz)) return false;
        const grab::Rot turn{m.s.broom_rot[0], m.s.broom_rot[1] + (m.s.broom_flip ? 180.f : 0.f), m.s.broom_rot[2]};
        // The broom's rotation is kept relative to the hand mesh as it sits WITHOUT the broom hand turn (grab_broom_hand_*,
        // applied by votv_hands.lua on top of handsp_*): frame x handsp turn (mirrored on the left, as place_poly does).
        // The hold then multiplies by the mesh's actual axes, so turning the hand turns the broom with it.
        (void)fx; (void)fy; (void)fz;
        const float mr = (float)hands.mirror(side);
        const grab::M F{gv(cx), gv(cy), gv(cz)};
        const grab::M H0 = grab::mm(F, grab::from_rot({m.s.mesh_rot[0], mr * m.s.mesh_rot[1], mr * m.s.mesh_rot[2]}));
        const grab::HandleGrip g = grab::broom_grip(gv(broom_mn_), gv(broom_mx_), gv(broom_s_), m.s.broom_grip_cm, m.s.broom_tilt_deg, turn, H0, F);
        rel_ = g.rel; grip_.spot = g.spot;
        return true;
    }
    GripSpot grip_;

    bool is_player(API::UObject* pawn) {
        if (player_cls_ == nullptr) player_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/main/mainPlayer.mainPlayer_C");
        return player_cls_ != nullptr && pawn->is_a(player_cls_);
    }
    static API::UObject* obj_prop(API::UObject* o, const wchar_t* name) {
        auto* pp = o->get_property_data<API::UObject*>(name);
        return pp != nullptr ? *pp : nullptr;
    }
    API::UObject* ksl() {
        if (ksl_ == nullptr) {
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetSystemLibrary");
            if (cls != nullptr) ksl_ = cls->get_class_default_object();
        }
        return ksl_;
    }
    static API::FProperty* find_prop(API::UStruct* c, const wchar_t* name) {
        for (; c != nullptr; c = c->get_super()) if (auto* p = c->find_property(name)) return p;
        return nullptr;
    }

    // The game's own rules for an E pick-up of a prop (mainPlayer_C.useAction: asProp, ignoreInteractions -> deny;
    // pickupObject: IsSimulatingPhysics; heavy props switch to the drag, which stays the game's).
    bool loose_prop(API::UObject* actor, std::string& why) {
        if (!alive(actor)) { why = "no actor"; return false; }
        if (prop_cls_ == nullptr) prop_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop.prop_C");
        if (prop_cls_ == nullptr || !actor->is_a(prop_cls_)) {
            // not a prop_C: the game's E still picks it up when it has no int_player and the hit component simulates
            // (mainPlayer_C.useAction 0624 -> pickupObject), e.g. prop_garbageClump_C. Callers check the simulating part.
            if (m.s.piles && prop_cls_ != nullptr && !implements_player(actor)) return true;
            why = "not a prop"; return false;
        }
        if (swinger_cls_ == nullptr) swinger_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop_swinger.prop_swinger_C");
        if (swinger_cls_ != nullptr && actor->is_a(swinger_cls_)) { why = "a swing door (the hand pushes those)"; return false; }
        auto* pd = find_prop(actor->get_class(), L"propData");
        if (pd == nullptr) { why = "no propData"; return false; }
        auto* st = ((API::FStructProperty*)pd)->get_struct();
        if (st == nullptr) { why = "no propData struct"; return false; }
        uint8_t* base = (uint8_t*)actor + pd->get_offset();
        auto flag = [&](const wchar_t* n) {
            auto* b = (API::FBoolProperty*)st->find_property(n);
            return b != nullptr && b->get_value_from_object(base);
        };
        if (flag(L"heavy_12_EEF88F6E434C8E5CF5F3B5B1F0962382")) { why = "heavy (the game's drag)"; return false; }
        if (flag(L"ignoreInteractions_22_7226469C440AAFAE2286C9890EB8C47B")) { why = "the game ignores it"; return false; }
        return true;
    }
    // Chairs (prop_sit*Chair_C, prop_chair_couch...) carry a sitBox_C child actor whose Box (30x30x4 cm seat plate,
    // ECC_GameTraceChannel2) sits at the chair's middle, so the hand pick-up's look ray (aimed at the bounds centre)
    // hits the seat and the E means "sit" (sitBox implements int_player): run 2026-12-03 prop_sitFoldChair "the game did
    // not carry it" twice. Those are taken with mainPlayer_C.pickupObjectDirect(actor, component) = the game's own
    // pickupObject with that component (ubergraph 18D26 -> 18ACE -> pickupObject), no E.
    bool direct_ = false;
    bool seat_child(API::UObject* actor) {
        if (!alive(actor)) return false;
        if (sitbox_cls_ == nullptr) sitbox_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/sitBox.sitBox_C");
        if (sitbox_cls_ == nullptr) return false;
        Call c(actor, L"GetAllChildActors");
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        bool inc = true;
        if (!(c.ok() && c.set(L"ChildActors", out) && c.set(L"bIncludeDescendants", inc) && c.run() && c.get(L"ChildActors", out))) return false;
        API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        for (int i = 0; i < out.num; ++i) if (alive(out.data[i]) && out.data[i]->is_a(sitbox_cls_)) return true;
        return false;
    }
    API::UClass* sitbox_cls_ = nullptr;
    // A propData.heavy prop that is only asleep or frozen (not static).
    bool heavy_wakeable(API::UObject* actor) {
        std::string why;
        if (!alive(actor) || loose_prop(actor, why) || why.rfind("heavy", 0) != 0) return false;
        return !actor->get_bool_property(L"static");
    }
    static bool simulating(API::UObject* comp) {
        if (!alive(comp)) return false;
        Call c(comp, L"IsSimulatingPhysics");   // BoneName = None (zeroed)
        bool r = false;
        return c.run() && c.get(L"ReturnValue", r) && r;
    }
    bool bounds(API::UObject* comp, V3& origin, V3& ext, float& radius) {
        Call c(ksl(), L"GetComponentBounds");
        if (!c.ok() || !c.set(L"Component", comp) || !c.run()) return false;
        return c.get(L"Origin", origin) && c.get(L"BoxExtent", ext) && c.get(L"SphereRadius", radius);
    }

    // ---- heavy props (propData.heavy). The game (mainPlayer_C ubergraph 16B3E..1715A, on the E release with the look
    // hit on the prop): input_run (Shift) held -> heavyGrab constraint between the prop at heavyGrabLocation (the hit's
    // closest collision point, prop local) and grabComp, frame 2 kept at heavyGrabArm (camera local) by setHeavyGrabArm
    // every tick = lifted from that point; else, within 200 cm -> pullComp (on the body) put at the centre of mass and
    // tied to the prop with heavyPull + heavyPull_loc (Z free) = dragged along the floor. switchToHeavyDrag can force the
    // first. Here the grip taps E with the look ray on the palm's contact point and input_run chosen by where the palm is;
    // while held, heavyGrabArm (lift) or pullComp (drag) follows the palm instead of the camera / body.
    struct Heavy { bool on = false, corner = false, pin = false; V3 aim_s{}, aim_t{}; grab::V at{}; };
    // steering a dragged heavy prop: pullComp yaw follows the hands (both: the line between the palms; one: the hand's
    // own heading), and the pull point turns round the hands with it, so it turns like a cart; smooth turn turns the
    // hands with the player, so it turns along
    bool join_tried_[2] = {false, false};
    bool speed_set_ = false, speed_both_ = false;
    bool lift_own_ = false; API::UObject* lift_comp_ = nullptr; grab::TwoHold lift_hold_{};
    static bool grabs_heavy(API::UObject* pawn) { return pawn != nullptr && pawn->get_bool_property(L"grabsHeavy"); }
    float steer_yaw0_ = 0, steer_ref0_ = 0, steer_logged_ = 0; V3 steer_off0_{}; bool steer_ok_ = false;
    // lift: rise of the prop since the grab, logged per 10 cm
    float lift_z0_ = 0, lift_max_ = 0;
    Heavy hv_;
    bool run_forced_ = false, hv_both_ = false;
    V3 hv_off_{}, hv_contact_[2]{};      // drag: pullComp minus the palm(s); lift: each hand's point, prop local (unscaled, as the game's)
    bool hv_pin_[2] = {false, false};   // that hand is stuck on a cart handle
    grab::V hv_at_[2]{};                // its handle point (component local, scaled)
    bool pin_applied_[2] = {false, false};
    V3 rel0_[2]{};                      // the hand mesh's relative location before it was moved onto the handle

    bool comp_frame(API::UObject* c, V3& L, grab::M& R, V3& S) {
        grab::Rot r{};
        if (!alive(c) || !ret(c, L"K2_GetComponentLocation", L) || !ret(c, L"K2_GetComponentRotation", r) || !ret(c, L"K2_GetComponentScale", S)) return false;
        R = grab::from_rot(r);
        return true;
    }
    // A cart handle bar near this palm: at = bar point (component local, scaled); false = not at a handle / no bounds.
    bool cart_at(API::UObject* actor, API::UObject* comp, V3 palm, grab::V& at, float& d, std::string& why) {
        V3 L, S, mn{}, mx{}; grab::M R;
        Call b(comp, L"GetLocalBounds");   // StaticMeshComponent only
        if (!comp_frame(comp, L, R, S) || !b.run() || !b.get(L"Min", mn) || !b.get(L"Max", mx)) { why = "no mesh bounds"; d = 1e9f; return false; }
        const grab::V p = grab::mtv(R, grab::sub(gv(palm), gv(L)));
        grab::V a{mn.x * S.x, mn.y * S.y, mn.z * S.z}, c{mx.x * S.x, mx.y * S.y, mx.z * S.z};
        const grab::V smn{std::min(a.x, c.x), std::min(a.y, c.y), std::min(a.z, c.z)}, smx{std::max(a.x, c.x), std::max(a.y, c.y), std::max(a.z, c.z)};
        char t[240];
        if (grab::in_list(m.s.carts, class_of(actor))) {
            d = grab::cart_handle(p, smn, smx, m.s.cart_in_cm, m.s.cart_down_cm, at, m.s.cart_up_cm);
            snprintf(t, sizeof t, "cart, palm %.1f %.1f %.1f local, bounds %.0f..%.0f %.0f..%.0f %.0f..%.0f, handle bar %.1f cm away (reach %.0f)",
                     p.x, p.y, p.z, smn.x, smx.x, smn.y, smx.y, smn.z, smx.z, d, m.s.cart_reach_cm);
            why = t;
            return d <= m.s.cart_reach_cm;
        }
        d = grab::corner_dist(p, smn, smx);
        snprintf(t, sizeof t, "palm %.1f %.1f %.1f local, bounds %.0f..%.0f %.0f..%.0f %.0f..%.0f, nearest corner %.1f cm (corner size %.0f)",
                 p.x, p.y, p.z, smn.x, smx.x, smn.y, smx.y, smn.z, smx.z, d, m.s.corner_cm);
        why = t;
        return false;
    }
    // Palm at the top of the prop's mesh bounds (component local, scaled): within top_cm below the top.
    bool on_top(API::UObject* comp, V3 palm, float& below) {
        V3 L, S, mn{}, mx{}; grab::M R;
        Call b(comp, L"GetLocalBounds");
        if (!comp_frame(comp, L, R, S) || !b.run() || !b.get(L"Min", mn) || !b.get(L"Max", mx)) { below = 1e9f; return false; }
        const grab::V p = grab::mtv(R, grab::sub(gv(palm), gv(L)));
        const float top = std::max(mn.z * S.z, mx.z * S.z);
        below = top - p.z;
        return below <= m.s.top_cm;
    }
    // Grip pressed on a heavy prop: lift (corner, or a cart away from its handles) or drag, and where the look ray goes.
    void heavy_pick(API::UObject* actor, API::UObject* comp, V3 palm, std::string& log, int side) {
        hv_ = {}; hv_.on = true;
        grab::V at{}; float d = 0; std::string why;
        const bool cart = grab::in_list(m.s.carts, class_of(actor));
        const bool handle = cart_at(actor, comp, palm, at, d, why);
        // user rule 2026-12-03: grip + trigger = physics grab. The controls scheme (physmod.hpp) only hands this module
        // grip+trigger presses; a plain grip is the game's E (its own floor drag / open). So here: a cart's handle =
        // pushed on its wheels, anywhere else on any heavy prop = lifted from that point.
        // user 2026-12-03: every heavy prop pushes/pulls and turns like the cart; it is lifted when taken by its top
        // (palm within grab_heavy_top_cm of the top of its mesh bounds), cart handles always push
        (void)side;
        float top_d = 1e9f;
        const bool top = on_top(comp, palm, top_d);
        const bool lift = !(cart && handle) && top;
        { char t[96]; snprintf(t, sizeof t, ", palm %.0f cm below the top (top band %.0f)", top_d, m.s.top_cm); why += t; }
        hv_.corner = lift;
        hv_.pin = m.s.cart_pin;   // the hand stays on the object where it took it (cart: on the handle zone)
        hv_.at = at;
        V3 pt = palm; float cd = -1;
        { Call c(comp, L"GetClosestPointOnCollision"); if (c.set(L"Point", palm) && c.run()) { c.get(L"OutPointOnBody", pt); c.get(L"ReturnValue", cd); } }
        V3 o{}, e{}; float r = 0;
        bounds(comp, o, e, r);
        V3 dir = cd > 1.f ? palm - pt : pt - o;   // palm inside the body: come in from the centre's side of the point
        float dl = std::sqrt(dir.dot(dir));
        if (dl < 1e-3f) { dir = V3{0, 0, 1}; dl = 1; }
        dir = dir * (1.f / dl);
        hv_.aim_s = pt + dir * 30.f; hv_.aim_t = pt - dir * 3.f;
        if (!(cart && handle)) {   // not a cart handle: the hand sticks at the contact point (component local, scaled)
            V3 CL, CS; grab::M CR;
            if (comp_frame(comp, CL, CR, CS)) hv_.at = grab::mtv(CR, grab::sub(gv(pt), gv(CL)));
        }
        log += "; heavy " + name_of(actor) + ": " + why + " -> " + (lift ? "taken by the top: lifted from here (the game's Shift+E)"
                                                                     : cart && handle ? "handle: pushed on its wheels (the game's E drag, steered by the hands)"
                                                                     : "taken by the side: pushed/pulled along the floor (the game's E drag, steered by the hands)");
    }
    void pins_restore(handmesh::HandMeshes& hands) {
        for (int s = 0; s < 2; ++s) {
            if (!pin_applied_[s]) continue;
            pin_applied_[s] = false;
            API::UObject* c = hands.comp(s);
            if (c == nullptr) continue;
            Call k(c, L"K2_SetRelativeLocation");
            bool f = false;
            if (k.set(L"NewLocation", rel0_[s]) && k.set(L"bSweep", f) && k.set(L"bTeleport", f)) k.run();
        }
    }
    // Move hand s's mesh so its palm sits on bar (plus grab_cart_hand_* in the hand's frame); undone by pins_restore.
    void pin_apply(handmesh::HandMeshes& hands, int s, V3 bar) {
        API::UObject* c = hands.comp(s);
        V3 p, x, y, z, L;
        if (c == nullptr || !hands.palm_world(s, p, x, y, z) || !ret(c, L"K2_GetComponentLocation", L)) return;
        auto* rl = c->get_property_data<V3>(L"RelativeLocation");
        if (rl == nullptr) return;
        rel0_[s] = *rl;
        const V3 T = bar + x * m.s.cart_hand[0] + y * m.s.cart_hand[1] + z * m.s.cart_hand[2];
        Call k(c, L"K2_SetWorldLocation");
        bool f = false;
        if (k.set(L"NewLocation", L + (T - p)) && k.set(L"bSweep", f) && k.set(L"bTeleport", f) && k.run()) pin_applied_[s] = true;
    }
    // While a hand (or both) holds a heavy prop: the game's anchor follows the palm(s).
    void heavy_hold(API::UObject* pawn, API::UObject* comp, const grab::Out& o, bool rebind, bool have_hand, V3 palm, handmesh::HandMeshes& hands) {
        if (!o.hold || !have_hand) return;
        const bool pull = pawn->get_bool_property(L"grabHeavy_pull");
        V3 pb{}, bx, by, bz;
        const bool both = two_ && hands.palm_world(two_side_, pb, bx, by, bz);
        V3 L, S; grab::M R;
        const bool fr = comp_frame(comp, L, R, S);
        auto to_local = [&](V3 w) { const grab::V q = grab::mtv(R, grab::sub(gv(w), gv(L))); return V3{q.x / (S.x != 0 ? S.x : 1), q.y / (S.y != 0 ? S.y : 1), q.z / (S.z != 0 ? S.z : 1)}; };
        char b[260];
        if (o.hold_begin) {
            begin_carry(pawn, comp, false);
            grip_ = {}; grip_.on = hv_.pin; grip_.handle = hv_.pin;   // fist round the handle bar
            hv_pin_[0] = hv_pin_[1] = false; hv_pin_[side_] = hv_.pin; hv_at_[side_] = hv_.at;
            if (auto* g = pawn->get_property_data<V3>(L"heavyGrabLocation")) hv_contact_[side_] = *g;
            snprintf(b, sizeof b, "grab: heavy %s %s%s", name_of(obj_prop(pawn, L"grabbing_actor")).c_str(),
                     pull ? "dragged: pull point follows the palm (game's heavyPull)" : "lifted: grab point follows the palm (game's heavyGrab)",
                     pull == hv_.corner ? " - the game chose the other mode than asked" : (hv_.pin ? ", hand stuck on the handle" : ""));
            if (event) event(b);
        }
        if (both && !hv_both_) {   // second hand joined: its own point, and a handle stick if it is on one
            const int j = two_side_;
            V3 pt = pb;
            { Call c(comp, L"GetClosestPointOnCollision"); if (c.set(L"Point", pb) && c.run()) c.get(L"OutPointOnBody", pt); }
            if (fr) hv_contact_[j] = to_local(pt);
            grab::V at{}; float d = 0; std::string why;
            API::UObject* ga = obj_prop(pawn, L"grabbing_actor");
            const bool on_handle = cart_at(ga, comp, pb, at, d, why);
            if (grab::in_list(m.s.carts, class_of(ga)) && on_handle) hv_pin_[j] = m.s.cart_pin;
            else if (!grab::in_list(m.s.carts, class_of(ga)) || !on_handle) {   // sticks where it touched (component local, scaled)
                hv_pin_[j] = m.s.cart_pin && fr;
                if (fr) at = grab::mtv(R, grab::sub(gv(pt), gv(L)));
            }
            hv_at_[j] = at;
            if (event) event(std::string("grab: heavy: ") + (j ? "right" : "left") + " hand joins (" + why + ")" + (hv_pin_[j] ? ", stuck on the handle" : ""));
        }
        if (!both) for (int s2 = 0; s2 < 2; ++s2) if (s2 != side_) hv_pin_[s2] = false;
        const bool recap = o.hold_begin || rebind || both != hv_both_;
        hv_both_ = both;
        const V3 anchor = both ? (palm + pb) * 0.5f : palm;
        if (pull) {
            // The game turns a dragged prop by turning pullComp (scroll wheel +-2 deg, rotate + mouse X: ubergraph
            // BBED/BC34/CC8F, heavyPull keeps the prop's yaw to pullComp's). Here its yaw follows the hands: both hands =
            // the line between the palms, one hand = that hand's heading; the pull point swings round the hands by the
            // same angle, so the cart pivots at the handle. Smooth turn (right stick) turns the hands with the player,
            // so the prop turns along (user 2026-12-03: "no means of turning it").
            API::UObject* pc = obj_prop(pawn, L"pullComp");
            V3 P; grab::Rot pr{};
            if (!alive(pc) || !ret(pc, L"K2_GetComponentLocation", P) || !ret(pc, L"K2_GetComponentRotation", pr)) return;
            float ref = 0;
            bool have_ref = false;
            if (both) { const V3 d = pb - palm; if (d.x * d.x + d.y * d.y > 25.f) { ref = std::atan2(d.y, d.x) / grab::kDeg; have_ref = true; } }
            else { V3 hp, hx, hy, hz; if (hands.palm_world(side_, hp, hx, hy, hz) && hx.x * hx.x + hx.y * hx.y > 0.04f) { ref = std::atan2(hx.y, hx.x) / grab::kDeg; have_ref = true; } }
            if (recap) { hv_off_ = P - anchor; steer_off0_ = hv_off_; steer_yaw0_ = pr.yaw; steer_ref0_ = ref; steer_logged_ = 0; steer_ok_ = have_ref && m.s.cart_steer; }
            V3 off = hv_off_;
            grab::Rot nr = pr;
            if (steer_ok_ && have_ref) {
                float dy = std::remainder(ref - steer_ref0_, 360.f);
                const float c = std::cos(dy * grab::kDeg), sn = std::sin(dy * grab::kDeg);
                off = V3{steer_off0_.x * c - steer_off0_.y * sn, steer_off0_.x * sn + steer_off0_.y * c, steer_off0_.z};
                nr.yaw = steer_yaw0_ + dy;
                if (std::fabs(dy - steer_logged_) >= 30.f) {
                    steer_logged_ = dy;
                    snprintf(b, sizeof b, "grab: heavy steer: turned %.0f deg by the %s", dy, both ? "line between both palms" : "hand's heading");
                    if (event) event(b);
                }
            }
            // speed (user 2026-12-03): two hands = the game's heavy-drag speed (updateSpeed: MaxWalkSpeed =
            // MaxWalkSpeedCrouched while grabsHeavy), one hand = grab_heavy_one_pct of it. Set every tick, as the game's
            // updateSpeed runs again on run/crouch input.
            if (API::UObject* cm = obj_prop(pawn, L"CharacterMovement")) {
                auto* ws = cm->get_property_data<float>(L"MaxWalkSpeed");
                auto* cs = cm->get_property_data<float>(L"MaxWalkSpeedCrouched");
                if (ws != nullptr && cs != nullptr) {
                    const float want = *cs * (both ? 1.f : m.s.one_hand_pct / 100.f);
                    if (std::fabs(*ws - want) > 0.5f) {
                        *ws = want;
                        if (!speed_set_ || both != speed_both_) {
                            snprintf(b, sizeof b, "grab: heavy drag speed %.0f cm/s (%s, game's %.0f)", want, both ? "two hands" : "one hand", *cs);
                            if (event) event(b);
                        }
                    }
                    speed_set_ = true; speed_both_ = both;
                }
            }
            Call k(pc, L"K2_SetWorldLocationAndRotation");
            bool f = false, t = true;
            if (k.set(L"NewLocation", anchor + off) && k.set(L"NewRotation", nr) && k.set(L"bSweep", f) && k.set(L"bTeleport", t)) k.run();
        } else {
            // Lift = real VR hold (user 2026-12-03: "my hands stick to the object and the object follows my hands", not the
            // game's lift where a HUD line marks the point and the prop dangles from it). The game took it with Shift+E
            // (grabsHeavy, its speed and drop stay the game's); its heavyGrab point constraint is broken and the mod's
            // physics handle (as the second object) holds the prop at the grip: position AND rotation follow the hand,
            // or the frame of both palms (grab::two_frame). Drive = Lift strength, acceleration based like the game's
            // carry handle, so mass doesn't sag it.
            V3 com; grab::Rot rc{};
            { Call c(comp, L"GetCenterOfMass"); if (!c.run() || !c.get(L"ReturnValue", com)) com = L; }
            ret(comp, L"K2_GetComponentRotation", rc);
            V3 ax, ay, az, hp;
            const bool hf = hands.palm_world(side_, hp, ax, ay, az);
            grab::M F; V3 mid = palm;
            if (both) { F = grab::two_frame(gv(palm), gv(pb), gv(ax), gv(bx)); mid = (palm + pb) * 0.5f; }
            else F = grab::M{gv(ax), gv(ay), gv(az)};
            if (o.hold_begin) {
                lift_own_ = false;
                const bool s2_free = s2_.state() == grab::S2::Idle || s2_.state() == grab::S2::Pass;
                API::UObject* h = s2_free && hf ? handle2(pawn) : nullptr;
                if (h != nullptr) {
                    if (API::UObject* hg = obj_prop(pawn, L"heavyGrab"); alive(hg)) { Call k(hg, L"BreakConstraint"); k.run(); }
                    const float st = m.s.lift_stiff, dm = m.s.lift_stiff / 50.f;
                    const wchar_t* keys[] = {L"LinearStiffness", L"LinearDamping", L"AngularStiffness", L"AngularDamping"};
                    const float vals[] = {st, dm, st, dm};
                    for (int i = 0; i < 4; ++i) if (auto* d = h->get_property_data<float>(keys[i])) *d = vals[i];
                    h->set_bool_property(L"bInterpolateTarget", false);
                    Call g(h, L"GrabComponentAtLocationWithRotation");
                    lift_own_ = g.set(L"Component", comp) && g.set(L"Location", com) && g.set(L"Rotation", rc) && g.run();
                    lift_comp_ = comp;
                }
                lift_z0_ = L.z; lift_max_ = 0;
                snprintf(b, sizeof b, "grab: heavy lift: %s (drive %.0f)", lift_own_ ? "held by the hand with the mod's physics handle, the game's point constraint broken"
                         : "the mod's handle is busy (second object) or missing: the game's point lift", m.s.lift_stiff);
                if (event) event(b);
            }
            if (lift_own_) {
                if (recap) lift_hold_ = grab::two_capture(F, gv(mid), grab::from_rot(rc), gv(com));
                grab::M OR; grab::V cw;
                grab::two_apply(lift_hold_, F, gv(mid), OR, cw);
                second_target(V3{cw.x, cw.y, cw.z}, grab::to_rot(OR));
            } else {
                API::UObject* hg = obj_prop(pawn, L"heavyGrab");
                API::UObject* cam = obj_prop(pawn, L"Camera");
                if (recap && alive(hg)) {
                    const V3 f = both ? (hv_contact_[side_] + hv_contact_[two_side_]) * 0.5f : hv_contact_[side_];
                    Call k(hg, L"SetConstraintReferencePosition");
                    uint8_t frame1 = 0;
                    if (k.set(L"Frame", frame1) && k.set(L"RefPosition", f)) k.run();
                }
                V3 cl; grab::Rot cr{};
                auto* arm = pawn->get_property_data<V3>(L"heavyGrabArm");
                if (arm != nullptr && alive(cam) && ret(cam, L"K2_GetComponentLocation", cl) && ret(cam, L"K2_GetComponentRotation", cr)) {
                    const grab::V a = grab::mtv(grab::from_rot(cr), grab::sub(gv(anchor), gv(cl)));
                    *arm = V3{a.x, a.y, a.z};
                    Call k(pawn, L"setHeavyGrabArm"); k.run();
                }
            }
            if (fr) {
                const float up = L.z - lift_z0_;
                if (up >= lift_max_ + 10.f) { lift_max_ = up; snprintf(b, sizeof b, "grab: heavy lift: raised %.0f cm", up); if (event) event(b); }
            }
        }
        if (fr) for (int s2 = 0; s2 < 2; ++s2) if (hv_pin_[s2]) { const grab::V w = grab::add(gv(L), grab::mv(R, hv_at_[s2])); pin_apply(hands, s2, V3{w.x, w.y, w.z}); }
    }

    // Grip pressed: a loose prop at the palm (nearest by its bounds), else the game's look target.
    // look: the look ray's target counts too (only for the hand that drives the game's look ray).
    void probe(API::UObject* pawn, V3 palm, grab::In& in, bool cand_seen, int side, bool look) {
        std::string log = std::string("grab: ") + (side ? "right" : "left") + " grip at ";
        char b[160];
        snprintf(b, sizeof b, "palm %.0f %.0f %.0f: ", palm.x, palm.y, palm.z); log += b;
        float best = 1e9f, hbest = 1e9f;
        API::UObject* best_c = nullptr; API::UObject* best_a = nullptr;
        API::UObject* hbest_c = nullptr; API::UObject* hbest_a = nullptr;
        hv_ = {};
        {
            Call c(ksl(), L"SphereOverlapComponents");
            // lib_obj_C.obj_phys (3), plus WorldDynamic (1) for heavy props: prop_C.init sets heavy (and static) props'
            // StaticMesh to collisionType_heavy = ECC_WorldDynamic, so the phys-only query never saw a scrap box or a
            // container (run 2026-12-03: every grip on them "0 at the palm", then the plain E opened them). = obj_dynPhys.
            static uint8_t types[2] = {3, 1};
            handmesh::TArr<uint8_t> ta{types, m.s.heavy ? 2 : 1, 2};
            API::UObject* ign[1] = {pawn};
            handmesh::TArr<API::UObject*> ia{ign, 1, 1};
            handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
            API::UObject* none = nullptr;
            bool ok = c.ok() && c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", palm) && c.set(L"SphereRadius", m.s.reach_cm)
                && c.set(L"ObjectTypes", ta) && c.set(L"ComponentClassFilter", none) && c.set(L"ActorsToIgnore", ia) && c.set(L"OutComponents", out);
            if (ok && c.run() && c.get(L"OutComponents", out)) {
                API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
                int n = 0;
                for (int i = 0; i < out.num; ++i) {
                    API::UObject* comp = out.data[i];
                    const bool sim = simulating(comp);
                    Call g(comp, L"GetOwner");
                    API::UObject* actor = nullptr;
                    if (!g.run() || !g.get(L"ReturnValue", actor)) continue;
                    std::string why;
                    if (actor == s2_actor_) continue;   // held by the other hand (second object)
                    // asleep / frozen heavy props don't simulate; the game's E wakes them (prop.playerGrabbed_pre ->
                    // awakeUnfreeze). Static ones stay out (prop.static: placed, never moved).
                    if (!sim && !(m.s.heavy && heavy_wakeable(actor))) continue;
                    if (!sim || !loose_prop(actor, why)) {
                        if (!sim) why = "heavy (the game's drag)";
                        V3 o, e; float r;
                        if (m.s.heavy && why.rfind("heavy", 0) == 0 && bounds(comp, o, e, r)) {   // heavy: the game's drag, by hand
                            const float d = grab::box_dist(gv(palm), gv(o), gv(e));
                            if (d < hbest) { hbest = d; hbest_c = comp; hbest_a = actor; }
                        }
                        if (n++ < 3) log += name_of(actor) + " skipped (" + why + "), ";
                        continue;
                    }
                    V3 o, e; float r;
                    if (!bounds(comp, o, e, r)) continue;
                    const float d = actor == prefer ? -1.f : grab::box_dist(gv(palm), gv(o), gv(e));   // prefer: lid_game.hpp
                    if (d < best) { best = d; best_c = comp; best_a = actor; }
                }
                snprintf(b, sizeof b, "%d at the palm", out.num); log += b;
            } else log += "palm search failed";
        }
        API::UObject* pile_c = nullptr; float pile_d = 1e9f;
        API::UObject* pile = (best_c == nullptr && m.s.piles && pawn != nullptr) ? pile_at(pawn, palm, pile_c, pile_d) : nullptr;
        if (best_c != nullptr) {
            in.at_palm = true; target_actor_ = best_a; target_comp_ = best_c;
            snprintf(b, sizeof b, "; hand pick-up %s (%.1f cm)", name_of(best_a).c_str(), best); log += b;
        } else if (hbest_c != nullptr && hbest <= m.s.reach_cm) {
            in.at_palm = true; target_actor_ = hbest_a; target_comp_ = hbest_c;
            heavy_pick(hbest_a, hbest_c, palm, log, side);
        } else if (pile != nullptr) {
            // the game's E on the pile (look ray locked on it, as for props): its playerGrabbed does the rest
            in.at_palm = true; target_actor_ = pile; target_comp_ = pile_c;
            snprintf(b, sizeof b, "; pile %s %.1f cm from the palm: the game's E on it (its playerGrabbed)", name_of(pile).c_str(), pile_d); log += b;
        } else if (m.s.pull_palm && cand_seen && alive(cand_a_[side]) && alive(cand_c_[side])) {
            in.at_ray = true; target_actor_ = cand_a_[side]; target_comp_ = cand_c_[side];
            log += "; palm aims at " + name_of(cand_a_[side]) + " (pull)";
        } else if (!look) {
            log += "; nothing at this palm";
        } else {
            // the look ray's target (from the hand): the component the game would grab (pickupObject: hit component,
            // or the root when only the root simulates, useAction 0C91)
            API::UObject* la = obj_prop(pawn, L"lookAtActor");
            API::UObject* lc = obj_prop(pawn, L"lookAtComponent");
            std::string why;
            if (alive(la) && la != s2_actor_ && loose_prop(la, why)) {
                API::UObject* comp = simulating(lc) ? lc : nullptr;
                if (comp == nullptr) { Call r(la, L"K2_GetRootComponent"); API::UObject* root = nullptr; if (r.run() && r.get(L"ReturnValue", root) && simulating(root)) comp = root; }
                V3 o, e; float rad;
                if (comp != nullptr && bounds(comp, o, e, rad)) {
                    const float d = grab::box_dist(gv(palm), gv(o), gv(e));
                    target_actor_ = la; target_comp_ = comp;
                    if (d <= m.s.reach_cm) in.at_palm = true;
                    else if (!m.s.pull_palm) in.at_ray = true;   // far pulls come from the palm aim only
                    else { target_actor_ = target_comp_ = nullptr; log += "; look target out of reach and not aimed with the palm"; }
                    snprintf(b, sizeof b, "; look target %s %.0f cm from the palm (%s)", name_of(la).c_str(), d, in.at_palm ? "hand pick-up" : "pull"); log += b;
                } else if (m.s.note_pickup && note_pages(la) >= 0 && note_pages(la) <= 1) {
                    // A pinned note (frozen or asleep, so not simulating): the grip picks it up instead of the game's E,
                    // which on a note is Read (prop_notebook.actionOptionIndex 4 -> enterClipboard -> reading menu; user
                    // 2026-12-01: no reading menu for single-page notes). The game wakes a frozen prop the same way when
                    // it grabs it: prop.playerGrabbed_pre -> 064B: frozen or sleep -> awakeUnfreeze (frozen = sleep =
                    // false, detach, init -> SetSimulatePhysics). Then it is an ordinary loose prop for the hand.
                    { Call w(la, L"awakeUnfreeze"); w.run(); }
                    API::UObject* root = nullptr;
                    { Call r(la, L"K2_GetRootComponent"); if (r.run()) r.get(L"ReturnValue", root); }
                    API::UObject* comp = simulating(lc) ? lc : (simulating(root) ? root : nullptr);
                    V3 o, e; float rad;
                    if (comp != nullptr && bounds(comp, o, e, rad)) {
                        const float d = grab::box_dist(gv(palm), gv(o), gv(e));
                        target_actor_ = la; target_comp_ = comp;
                        // in reach: hand pick-up; further: the hand ray aims at it, so the Alyx pull takes it (flick)
                        if (d <= m.s.reach_cm) in.at_palm = true; else in.at_ray = true;
                        snprintf(b, sizeof b, "; look target %s was pinned (%d page): woken like the game's grab, %.0f cm from the palm (%s)",
                                 name_of(la).c_str(), note_pages(la), d, in.at_palm ? "hand pick-up" : in.at_ray ? "pull" : "out of reach, not aimed with the palm"); log += b;
                    } else log += "; look target " + name_of(la) + " was pinned (single page): woken, but it still does not simulate";
                } else log += "; look target " + name_of(la) + " not loose";
            } else if (alive(la) && m.s.heavy && why.rfind("heavy", 0) == 0) {
                // heavy look target (the hand ray is on it): taken by hand when the palm is at its bounds (backup for the
                // palm overlap); further away the grip stays the game's E (opens a container, as before)
                API::UObject* comp = alive(lc) ? lc : nullptr;
                if (comp == nullptr) { Call r(la, L"K2_GetRootComponent"); if (r.run()) r.get(L"ReturnValue", comp); }
                V3 o, e; float rad;
                const float d = (comp != nullptr && bounds(comp, o, e, rad)) ? grab::box_dist(gv(palm), gv(o), gv(e)) : 1e9f;
                snprintf(b, sizeof b, "; look target %s heavy, %.0f cm from the palm", name_of(la).c_str(), d); log += b;
                if (d <= m.s.reach_cm && !la->get_bool_property(L"static")) {
                    in.at_palm = true; target_actor_ = la; target_comp_ = comp;
                    heavy_pick(la, comp, palm, log, side);
                } else log += " (not touched: the game's E uses it; touch it with the palm to move it)";
            } else if (alive(la)) log += "; look target " + name_of(la) + ": " + why;
            else log += "; no look target";
        }
        // hand pick-up or pull of a chair: no E (its seat would take it), see seat_child
        direct_ = (in.at_palm || in.at_ray) && !hv_.on && alive(target_actor_) && seat_child(target_actor_);
        if (direct_) log += "; has a seat: the game's pickupObjectDirect instead of E";
        if (log_probe && event) event(log);
    }

    static std::string name_of(API::UObject* o) {
        if (!alive(o)) return "?";
        std::wstring w = o->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }

    // Hand turn speed and closing speed towards the head, lightly smoothed.
    void motion(double t, bool ok, V3 palm, V3 fx, V3 fy, V3 fz, V3 hd, grab::In& in) {
        if (!ok) { have_prev_ = false; turn_s_ = close_s_ = 0; return; }
        const grab::M r{gv(fx), gv(fy), gv(fz)};
        const float hdist = grab::len(grab::sub(gv(palm), gv(hd)));
        if (have_prev_) {
            const double dt = (t - prev_t_) / 1000.0;
            if (dt > 0.002 && dt < 0.1) {
                const float turn = grab::angle_between(prev_rot_, r) / (float)dt;
                const float close = (prev_head_d_ - hdist) / (float)dt;
                turn_s_ += (turn - turn_s_) * 0.5f;
                close_s_ += (close - close_s_) * 0.5f;
            }
        }
        prev_rot_ = r; prev_head_d_ = hdist; prev_t_ = t; have_prev_ = true;
        in.turn_dps = turn_s_; in.close_cms = close_s_;
    }

    // Look-ray lock: near pick-ups aim from a point between the head and the prop (outside the prop, past the
    // hand), pulls aim from the hand. Sent every tick while on (votv_hand_aim.lua drops a lock older than 0.25 s).
    void aim(bool on, bool far_mode, API::UObject* comp, V3 palm, V3 hd, bool have_head, const V3* hold_s = nullptr, const V3* hold_t = nullptr) {
        V3 o, e; float r = 0;
        if (!on && hold_s != nullptr && hold_t != nullptr) {   // held by a grip spot: carry target lock
            char b[160];
            snprintf(b, sizeof b, "%.2f %.2f %.2f %.2f %.2f %.2f", hold_s->x, hold_s->y, hold_s->z, hold_t->x, hold_t->y, hold_t->z);
            API::get()->dispatch_lua_event("votv_aim", b);
            aiming_ = true;
            return;
        }
        if (on && alive(comp) && bounds(comp, o, e, r)) {
            char b[160];
            if (!far_mode && have_head) {
                V3 d = hd - o;
                const float dl = std::sqrt(d.dot(d));
                const float back = std::min(dl, std::max(30.f, r + 15.f));
                const V3 s = dl > 1e-3f ? o + d * (back / dl) : hd;
                snprintf(b, sizeof b, "%.2f %.2f %.2f %.2f %.2f %.2f", s.x, s.y, s.z, o.x, o.y, o.z);
            } else {
                // far (pull): the ray starts just in front of the prop on the palm side, not at the controller (run
                // 19:14: from the controller, through the palm, the game lost the target during the flick and the E tap
                // found nothing). The candidate is only offered when the game's own trace reached it from the hand.
                V3 d = palm - o;
                const float dl = std::sqrt(d.dot(d));
                const float back = std::min(dl, std::max(30.f, r + 15.f));
                const V3 s = dl > 1e-3f ? o + d * (back / dl) : palm;
                snprintf(b, sizeof b, "%.2f %.2f %.2f %.2f %.2f %.2f", s.x, s.y, s.z, o.x, o.y, o.z);
            }
            API::get()->dispatch_lua_event("votv_aim", b);
            aiming_ = true;
            return;
        }
        (void)palm;
        if (aiming_) { aiming_ = false; API::get()->dispatch_lua_event("votv_aim", "off"); }
    }

    // Palm aim: the loose prop nearest the palm's line (palm normal = hand mesh -Z), out of reach and within
    // pull_range_cm. Same overlap query and prop rules as the hand pick-up (the game's obj_phys type, loose_prop).
    // Only while the palm faces away from the eyes (within pull_face_deg of the head-to-palm line): run 19:14 had a
    // candidate almost all the time with the controller held normally (palm sideways), which kept the game's look ray
    // off where the controller pointed.
    void scan(int side, API::UObject* pawn, V3 palm, V3 up, double t, const V3* head) {
        API::UObject*& ca = cand_a_[side];
        API::UObject*& cc = cand_c_[side];
        if (t - scan_t_[side] < 50) { if (!alive(ca) || !alive(cc)) ca = cc = nullptr; return; }   // 20 scans a second
        scan_t_[side] = t;
        ca = cc = nullptr;
        const V3 n = up * -1.f;
        if (head != nullptr) {
            const V3 away = palm - *head;
            const float l = std::sqrt(away.dot(away));
            if (l > 1.f && n.dot(away) / l < std::cos(m.s.pull_face_deg * grab::kDeg)) return;
        }
        const float half = std::max(10.f, m.s.pull_range_cm * 0.5f);
        Call c(ksl(), L"SphereOverlapComponents");
        static uint8_t types[1] = {3};
        handmesh::TArr<uint8_t> ta{types, 1, 1};
        API::UObject* ign[1] = {pawn};
        handmesh::TArr<API::UObject*> ia{ign, 1, 1};
        handmesh::TArr<API::UObject*> out{nullptr, 0, 0};
        API::UObject* none = nullptr;
        const V3 centre = palm + n * half;
        if (!(c.ok() && c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", centre) && c.set(L"SphereRadius", half)
              && c.set(L"ObjectTypes", ta) && c.set(L"ComponentClassFilter", none) && c.set(L"ActorsToIgnore", ia) && c.set(L"OutComponents", out)
              && c.run() && c.get(L"OutComponents", out))) return;
        API::TArray<API::UObject*> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        struct C { float sc; API::UObject* a; API::UObject* c; V3 o; };
        std::vector<C> cs;
        for (int i = 0; i < out.num; ++i) {
            API::UObject* comp = out.data[i];
            V3 o, e; float r;
            if (!bounds(comp, o, e, r)) continue;
            const float sc = grab::palm_score(gv(palm), gv(n), gv(o), gv(e), m.s.reach_cm, m.s.pull_range_cm, m.s.pull_cone_deg);
            if (sc < 0 || !simulating(comp)) continue;
            Call g(comp, L"GetOwner");
            API::UObject* actor = nullptr;
            std::string why;
            if (!g.run() || !g.get(L"ReturnValue", actor) || actor == scan_skip_ || actor == s2_actor_ || !loose_prop(actor, why)) continue;
            cs.push_back({sc, actor, comp, o});
        }
        // Piles (grab_piles): not physics parts, so the PhysicsBody query above never sees them (run 2026-12-02_00-45-13:
        // grips aimed at actorChipPile_C_2147462544 from ~1 m logged "no look target", no "palm aims at"). Offered as pull
        // targets the same way; the flick then taps the game's E on the pile with the look ray locked on it (aim(), as
        // for props): a chip pile's playerGrabbed puts a garbage ball in the carry, which the pull flies to the hand.
        if (m.s.piles) for (const Pile& p : piles_near(pawn, centre, half)) {
            if (p.a == scan_skip_ || p.a == s2_actor_) continue;
            V3 o, e; float r;
            if (!bounds(p.c, o, e, r)) continue;
            const float sc = grab::palm_score(gv(palm), gv(n), gv(o), gv(e), m.s.reach_cm, m.s.pull_range_cm, m.s.pull_cone_deg);
            if (sc >= 0) cs.push_back({sc, p.a, p.c, o});
        }
        std::sort(cs.begin(), cs.end(), [](const C& x, const C& y) { return x.sc < y.sc; });
        // the best-aimed one the palm can see (nothing in between); replaces the game's look-ray check, which needed
        // the look ray locked on the candidate
        int traces = 0;
        for (const C& k : cs) {
            if (++traces > 3) break;
            if (clear_line(pawn, palm, k.a, k.o)) { ca = k.a; cc = k.c; break; }
        }
    }
    // The game's own HUD bracket (ui_UI_C.canvas_lookatBounds, drawn around lookAtActor) on/off: votv_hand_aim.lua
    // hides it otherwise. Sent on change and once a second.
    void highlight(bool on, double t) {
        if ((on ? 1 : 0) == hl_ && t - hl_t_ < 1000) return;
        hl_ = on ? 1 : 0; hl_t_ = t;
        API::get()->dispatch_lua_event("votv_hl", on ? "1" : "0");
    }

    // Shoulder zone of the use hand, only while a prop is held (the zones only matter then). Logs zone changes and
    // buzzes once on entering, so the player feels where the backpack is.
    bool shoulder_zone(API::UObject* pawn, double t, bool have_hand, V3 palm, int side) {
        const bool holding = m.state() == grab::St::Hold;
        V3 h; float yaw = 0, pitch = 0;
        if (pawn == nullptr || !have_hand || !holding || !m.s.stash || !head_rot || !head_rot(h, yaw, pitch)) {
            if (zone_ >= 0 && event) event("stash: hand left the shoulder zone (not holding / no head)");
            zone_ = -1; zones.reset(); zone_t_ = t;
            return false;
        }
        grab::Rot pr{};
        Call c(pawn, L"K2_GetActorRotation");
        if (!c.run() || !c.get(L"ReturnValue", pr)) pr.yaw = yaw;
        const float dt = (float)std::clamp((t - zone_t_) / 1000.0, 0.0, 0.1);
        zone_t_ = t;
        const int z = zones.update(dt, gv(h), pitch, yaw, pr.yaw, gv(palm));
        if (z != zone_) {
            char b[160];
            if (z >= 0) snprintf(b, sizeof b, "stash: hand over the %s (%.0f cm from its centre, radius %.0f cm): letting go puts it in the backpack",
                                 zones.name(z), zones.dist(z, gv(palm)), zones.s.r_cm);
            else snprintf(b, sizeof b, "stash: hand left the %s", zones.name(zone_));
            if (event) event(b);
            if (z >= 0 && m.s.haptic) buzz(side, m.s.haptic_amp * 0.5f);
            zone_ = z;
        }
        return z >= 0;
    }
    // The game's own "collect what I'm carrying" (mainPlayer_C ubergraph 2B9A..2C51 -> 321D, the Drop key's collect
    // branch): the prop may take itself (int_player.playerTryToCollect(player) -> collected), else
    // mainPlayer_C.addObjectToInventory(grabbing_actor) -> inventoryComponent_player.addItemAsObject, which destroys
    // the actor on success (so the game's grab ends by itself, as with the key). Refused = the game's "Cannot collect".
    bool stash(API::UObject* pawn, V3 palm) {
        API::UObject* actor = pawn ? obj_prop(pawn, L"grabbing_actor") : nullptr;
        const std::string nm = name_of(actor), where = zones.name(zone_);
        if (!alive(actor)) { if (event) event("stash: nothing carried any more"); return false; }
        bool collected = false;
        {
            Call c(actor, L"playerTryToCollect");   // only on classes that implement it (the interface cast in the game)
            if (c.ok() && c.set(L"player", pawn) && c.run()) c.get(L"collected", collected);
        }
        bool ok = collected;
        if (!ok) {
            Call a(pawn, L"addObjectToInventory");
            if (!a.ok() || !a.set(L"object", actor) || !a.run() || !a.get(L"success", ok)) {
                if (event) event("stash: mainPlayer_C.addObjectToInventory not found; dropped instead");
                return false;
            }
        }
        char b[200];
        snprintf(b, sizeof b, "stash: %s let go over the %s (%.0f cm from its centre): %s", nm.c_str(), where.c_str(), zones.dist(zone_, gv(palm)),
                 collected ? "the object took itself (playerTryToCollect)" : ok ? "put in the backpack (addObjectToInventory)" : "the backpack refused it (full or not collectable), dropped");
        if (event) event(b);
        zone_ = -1;
        return ok;
    }

    // Clear line from just in front of the palm to the prop's centre (Visibility channel, the player and the prop
    // ignored): true when nothing else is in between.
    bool clear_line(API::UObject* pawn, V3 palm, API::UObject* actor, V3 to) {
        Call c(ksl(), L"LineTraceSingle");
        V3 d = to - palm;
        const float l = std::sqrt(d.dot(d));
        if (!c.ok() || l < 1.f) return false;
        const V3 from = palm + d * (std::min(8.f, l * 0.5f) / l);
        API::UObject* ign[2] = {pawn, actor};
        handmesh::TArr<API::UObject*> ia{ign, 2, 2};
        uint8_t chan = 0;   // TraceTypeQuery1 = Visibility
        bool f = false, t = true;
        if (!(c.set(L"WorldContextObject", pawn) && c.set(L"Start", from) && c.set(L"End", to) && c.set(L"TraceChannel", chan)
              && c.set(L"bTraceComplex", f) && c.set(L"ActorsToIgnore", ia) && c.set(L"bIgnoreSelf", t) && c.run())) return false;
        bool hit = true;
        return c.get(L"ReturnValue", hit) && !hit;
    }

    // In-world marker on the pull target: the game's own highlight glow, spawned the way mainPlayer_C's
    // highlightNearby does it (GameplayStatics::SpawnEmitterAttached(eff_groundHighlight, root), moved to the
    // bounds' centre). A world particle, so it sits on the object in both eyes, unlike the flat HUD bracket.
    void world_glow(API::UObject* pawn, API::UObject* actor, API::UObject* comp, double t) {
        if (actor != glow_for_ || !alive(glow_)) {
            if (alive(glow_)) { Call d(glow_, L"K2_DestroyComponent"); d.set(L"Object", glow_); d.run(); }
            glow_ = nullptr; glow_for_ = nullptr;
            if (actor == nullptr || !alive(actor) || !alive(comp)) return;
            if (t - glow_fail_t_ < 2000) return;
            if (glow_fx_ == nullptr) glow_fx_ = API::get()->find_uobject<API::UObject>(L"ParticleSystem /Game/particles/flares/eff_groundHighlight.eff_groundHighlight");
            if (gps_ == nullptr) {
                auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics");
                if (cls != nullptr) gps_ = cls->get_class_default_object();
            }
            API::UObject* root = nullptr;
            { Call r(actor, L"K2_GetRootComponent"); r.run(); r.get(L"ReturnValue", root); }
            Call c(gps_, L"SpawnEmitterAttached");
            const V3 zero{0, 0, 0}, one{m.s.hl_scale, m.s.hl_scale, m.s.hl_scale};
            const grab::Rot rz{};
            bool tr = true; uint8_t zb = 0;
            API::UObject* fx = glow_fx_;
            if (fx == nullptr || !alive(root) || !c.ok() || !c.set(L"EmitterTemplate", fx) || !c.set(L"AttachToComponent", root) || !c.set(L"Location", zero)
                || !c.set(L"Rotation", rz) || !c.set(L"Scale", one) || !c.set(L"LocationType", zb) || !c.set(L"bAutoDestroy", tr)) {
                glow_fail_t_ = t;
                if (event) event(std::string("grab: highlight glow unavailable (") + (fx == nullptr ? "eff_groundHighlight not loaded" : "SpawnEmitterAttached call") + ")");
                return;
            }
            c.set(L"PoolingMethod", zb);
            if (!c.set(L"bAutoActivateSystem", tr)) c.set(L"bAutoActivate", tr);
            API::UObject* pc = nullptr;
            if (!c.run() || !c.get(L"ReturnValue", pc) || !alive(pc)) { glow_fail_t_ = t; return; }
            glow_ = pc; glow_for_ = actor; glow_t_ = -1e9;
        }
        if (t - glow_t_ < 100) return;   // follow the object's centre 10x a second (it is attached to the root anyway)
        glow_t_ = t;
        V3 o, e; float r;
        if (bounds(comp, o, e, r)) {
            Call s(glow_, L"K2_SetWorldLocation");
            bool f = false;
            if (s.set(L"NewLocation", o)) { s.set(L"bSweep", f); s.set(L"bTeleport", f); s.run(); }
        }
        (void)pawn;
    }

    void buzz(int side, float amp) {
        auto src = side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
        API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.05f, 120.f, std::clamp(amp, 0.f, 1.f), src);
    }

    // Size, finger curl and hold distance from the carried component's bounds; for a pull also where it starts.
    void begin_carry(API::UObject* pawn, API::UObject* comp, bool pull) {
        V3 o, e; float r;
        size_ = bounds(comp, o, e, r) ? grab::mid_extent(gv(e)) : 5.f;
        curl_ = m.curl_for(size_);
        hold_len_ = m.hold_len(size_);
        if (pull) { auto* gl = pawn->get_property_data<float>(L"grabLen"); pull_d0_ = gl ? *gl : 100.f; }
        char b[160];
        snprintf(b, sizeof b, "grab: carrying %s, size %.1f cm, curl %.2f, held %.0f cm along the hand ray%s", name_of(obj_prop(pawn, L"grabbing_actor")).c_str(),
                 size_, curl_, hold_len_, pull ? (", pulled from " + std::to_string((int)pull_d0_) + " cm").c_str() : "");
        if (event) event(b);
    }
    static void set_len(API::UObject* pawn, float v) {
        if (auto* gl = pawn->get_property_data<float>(L"grabLen")) *gl = std::max(1.f, v);   // arm(): 0 would mean armLength
    }
    // The prop keeps the rotation it had relative to the hand when it was taken.
    void capture_rel(API::UObject* pawn, V3 fx, V3 fy, V3 fz) {
        API::UObject* gr = obj_prop(pawn, L"grabrot");
        grab::Rot cur{};
        Call c(gr, L"K2_GetComponentRotation");
        if (!alive(gr) || !c.run() || !c.get(L"ReturnValue", cur)) { rel_ = {}; return; }
        rel_ = grab::mtm(grab::M{gv(fx), gv(fy), gv(fz)}, grab::from_rot(cur));
    }
    template <class T> static bool ret(API::UObject* o, const wchar_t* fn, T& v) {
        Call c(o, fn);
        return c.run() && c.get(L"ReturnValue", v);
    }
    static std::string class_of(API::UObject* o) {
        if (!alive(o) || o->get_class() == nullptr) return "";
        std::wstring w = o->get_class()->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }
    // Where the held prop sits in the hand (grab.hpp grip spots): a listed handle prop by the bar on top of its mesh
    // bounds (also turned to hang from the grip), anything else by its surface point nearest the palm right now.
    void setup_grip(API::UObject* pawn, API::UObject* comp, int side, V3 palm, V3 fx, V3 fy, V3 fz, handmesh::HandMeshes& hands) {
        grip_ = {};
        if (!m.s.grip_spot || !alive(comp)) return;
        V3 L, S, com; grab::Rot rc{};
        if (!ret(comp, L"K2_GetComponentLocation", L) || !ret(comp, L"K2_GetComponentRotation", rc) || !ret(comp, L"K2_GetComponentScale", S)) return;
        { Call c(comp, L"GetCenterOfMass"); if (!c.run() || !c.get(L"ReturnValue", com)) return; }   // BoneName None
        const grab::M R = grab::from_rot(rc);
        grip_.com = grab::mtv(R, grab::sub(gv(com), gv(L)));
        const std::string cls = class_of(obj_prop(pawn, L"grabbing_actor"));
        char b[200];
        if (m.s.broom && grab::in_list(m.s.brooms, cls)) {   // broom: by the handle, head down in front (grab::broom_grip)
            Call c(comp, L"GetLocalBounds");
            V3 mn{}, mx{}, cx, cy, cz;
            const bool got = c.run() && c.get(L"Min", mn) && c.get(L"Max", mx);
            broom_mn_ = mn; broom_mx_ = mx; broom_s_ = S;
            if (got && mx.z - mn.z > mx.x - mn.x && mx.z - mn.z > mx.y - mn.y && broom_place(side, fx, fy, fz, hands)) {
                grip_.handle = true; grip_.broom = true; grip_.on = true;
                snprintf(b, sizeof b, "grab: %s held as a broom: hand %.0f cm up the handle from the head, head %.0f deg below where the controller points, turn %.0f/%.0f/%.0f flip %d, offset %.1f/%.1f/%.1f cm (bounds z %.0f..%.0f)",
                         cls.c_str(), grip_.spot.z - mn.z * S.z, m.s.broom_tilt_deg, m.s.broom_rot[0], m.s.broom_rot[1], m.s.broom_rot[2], m.s.broom_flip ? 1 : 0,
                         m.s.broom_off[0], m.s.broom_off[1], m.s.broom_off[2], mn.z, mx.z);
                if (event) event(b);
                return;
            }
            snprintf(b, sizeof b, "grab: %s not held as a broom (bounds %s, longest side not Z or no controller frame); held where taken",
                     cls.c_str(), got ? "read" : "missing");
            if (event) event(b);
        } else if (grab::in_list(m.s.handles, cls)) {
            Call c(comp, L"GetLocalBounds");
            V3 mn{}, mx{};
            if (c.run() && c.get(L"Min", mn) && c.get(L"Max", mx) && (mx.x > mn.x || mx.z > mn.z)) {
                const grab::HandleGrip g = grab::handle_grip(gv(mn), gv(mx), gv(S), m.s.handle_depth, hands.mirror(side), rel_);
                rel_ = g.rel;
                grip_.spot = g.spot; grip_.handle = true; grip_.on = true;
                snprintf(b, sizeof b, "grab: %s held by its handle (bounds %.0f..%.0f, %.0f..%.0f, %.0f..%.0f; spot %.1f %.1f %.1f; centre of mass %.1f %.1f %.1f)",
                         cls.c_str(), mn.x, mx.x, mn.y, mx.y, mn.z, mx.z, g.spot.x, g.spot.y, g.spot.z, grip_.com.x, grip_.com.y, grip_.com.z);
                if (event) event(b);
                return;
            }
            if (event) event("grab: " + cls + " is a handle prop but has no mesh bounds; held where taken");
        }
        Call c(comp, L"GetClosestPointOnCollision");
        V3 pt{}; float d = -1;
        if (!c.ok() || !c.set(L"Point", palm) || !c.run() || !c.get(L"OutPointOnBody", pt) || !c.get(L"ReturnValue", d) || d < 0) {
            if (event) event("grab: " + cls + " has no collision point near the palm; held on the hand ray");
            return;
        }
        grip_.spot = grab::mtv(R, grab::sub(gv(pt), gv(L)));
        grip_.on = true;
        snprintf(b, sizeof b, "grab: %s held where taken (%.1f cm from the palm; spot %.1f %.1f %.1f)", cls.c_str(), d, grip_.spot.x, grip_.spot.y, grip_.spot.z);
        if (event) event(b);
        (void)fx; (void)fy; (void)fz;
    }
    // Where the centre of mass must go so the grip spot is at the hand (palm, or the power grip's bar).
    bool hold_spot(int side, V3 palm, V3 fx, V3 fy, V3 fz, handmesh::HandMeshes& hands, V3& T) {
        if (!grip_.on) return false;
        V3 G = palm;
        if (grip_.handle && !hands.mesh_world(side, V3{grab::kBarX, 0, grab::kBarZ}, G)) return false;
        const grab::M H{gv(fx), gv(fy), gv(fz)};
        const float* oo = m.s.obj_off[side ? 1 : 0];
        grab::V Gp = grab::add(gv(G), grab::mv(ctl_, {oo[0], oo[1], oo[2]}));
        if (grip_.broom) Gp = grab::add(Gp, grab::mv(ctl_, {m.s.broom_off[0], m.s.broom_off[1], m.s.broom_off[2]}));
        const grab::V t = grab::hold_target(Gp, adjusted(side, H), rel_, grip_.com, grip_.spot);
        T = V3{t.x, t.y, t.z};
        return true;
    }
    // The hand frame turned by the held-object adjust (grab_ctl_pitch/yaw/roll), about the controller's own axes
    // (user 2026-12-01: "up moves it up+right+forward"): the hand mesh is rolled 90 deg and pitched on the controller
    // (handsp_roll, flashlight hold), so its back-of-hand axis is the controller's side. C * R * C^T * hand.
    grab::M adjusted(int side, const grab::M& hand) const {   // side: the holding hand's own set (grab_ctl_l_* / _r_*)
        const float* r = m.s.obj_rot[side ? 1 : 0];
        return grab::mm(grab::mm(ctl_, grab::from_rot({r[0], r[1], r[2]})), grab::mtm(ctl_, hand));
    }
    void turn_with_hand(API::UObject* pawn, int side, V3 fx, V3 fy, V3 fz) {
        write_rot(pawn, grab::to_rot(grab::mm(adjusted(side, grab::M{gv(fx), gv(fy), gv(fz)}), rel_)));
    }
    // The carried prop's target rotation: grabrot (component) + grabTargetRotation, which the game's carry tick reads.
    void write_rot(API::UObject* pawn, const grab::Rot& r) {
        API::UObject* gr = obj_prop(pawn, L"grabrot");
        if (alive(gr)) {
            Call c(gr, L"K2_SetWorldRotation");
            bool f = false;
            if (c.set(L"NewRotation", r)) { c.set(L"bSweep", f); c.set(L"bTeleport", f); c.run(); }
        }
        if (auto* tr = pawn->get_property_data<grab::Rot>(L"grabTargetRotation")) *tr = r;
    }
};

}  // namespace grabgame
