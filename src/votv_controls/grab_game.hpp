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
        if (fn_ != nullptr) buf_.assign((size_t)std::max(256, fn_->get_properties_size() + 16), 0);
    }
    bool ok() const { return fn_ != nullptr; }
    template <class T> bool set(const wchar_t* p, const T& v) {
        auto* pr = fn_ ? fn_->find_property(p) : nullptr;
        if (pr == nullptr) return false;
        std::memcpy(buf_.data() + pr->get_offset(), &v, sizeof(T));
        return true;
    }
    template <class T> bool get(const wchar_t* p, T& v) const {
        auto* pr = fn_ ? fn_->find_property(p) : nullptr;
        if (pr == nullptr) return false;
        std::memcpy(&v, buf_.data() + pr->get_offset(), sizeof(T));
        return true;
    }
    bool run() { if (!ok()) return false; o_->process_event(fn_, buf_.data()); return true; }
private:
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

    // p: the pad as the mapper will see it (holster / keypad masks already applied). raw: the physical buttons.
    // blocked: no new pick-ups. abort: give everything back.
    // for door_game.hpp
    static API::UObject* obj_prop_pub(API::UObject* o, const wchar_t* name) { return obj_prop(o, name); }
    static std::string name_pub(API::UObject* o) { return name_of(o); }

    // The hand the machine runs for now (it holds, pulls or was last pressed); eat and the backpack follow it.
    int active_side(int use_side) const { return side_ < 0 ? use_side : side_; }
    bool two_handed() const { return two_; }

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
            } else if (m.s.two_hand && pressed[sec] && m.state() == grab::St::Hold && carrying && pawn != nullptr && !blocked
                       && (p.buttons & bits[sec]) != 0) {
                V3 pa, ax, ay, az, pb, bx, by, bz, o, e; float r;
                if (hands.palm_world(side_, pa, ax, ay, az) && hands.palm_world(sec, pb, bx, by, bz) && bounds(grabbing, o, e, r)) {
                    const float d = grab::box_dist(gv(pb), gv(o), gv(e));
                    char b[200];
                    if (d <= m.s.two_reach_cm && two_begin(grabbing, pa, ax, pb, bx)) {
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

        grab::In in;
        in.t = t;
        in.grip = rawg[side];
        in.other_mask = in.grip && !(p.buttons & use_bit);
        in.layer = rawg[sec] && !two_;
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
        in.at_shoulder = !two_ && shoulder_zone(pawn, t, have_hand, palm, side);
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
            can_scan[s] = m.s.pull && m.s.pull_palm && m.state() == grab::St::Idle && !rawg[s] && !in.blocked && !in.abort && !in.grabbing
                          && (s == dom || m.s.either_hand) && pawn != nullptr && hands.palm_world(s, sp, sx, sy, sz);
            if (can_scan[s]) scan(s, pawn, sp, sz, t, have_head ? &hd : nullptr);
            else if (!(m.state() == grab::St::Armed && s == side)) cand_a_[s] = cand_c_[s] = nullptr;
        }
        const bool cand_seen = alive(cand_a_[side]) && alive(cand_c_[side]);   // scan() only keeps one the palm can see (clear line)

        if (in.grip && !grip_was_ && m.state() == grab::St::Idle && !in.blocked && !in.abort && !in.layer && !in.other_mask && !in.grabbing)
            probe(pawn, palm, in, cand_seen, side, side == dom);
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
        if (o.e_down && use_key) use_key(true);
        if (o.e_up && use_key) use_key(false);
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
                if (have_hand) turn_with_hand(pawn, fx, fy, fz);
                V3 T;
                if (have_hand && have_head && hold_spot(side, palm, fx, fy, fz, hands, T)) lock_on(T);   // aimed from the head side
                else if (have_hand && have_head && side != kRaySide) lock_on(palm + fx * hold_len_);
                else set_len(pawn, hold_len_);
            }
        } else grip_ = {};
        if (!o.hold) grip_.on = grip_.on && in.grabbing;
        // The look ray is no longer locked on an idle candidate (user 2026-11-30: the HUD bracket it produced is
        // misaligned; it also kept the look ray off where the hand points). The candidate is marked in the world.
        aim(o.aim, m.far_target(), target_comp_, palm, hd, have_head, locked ? &lock_s : nullptr, &lock_t);
        highlight(false, t);   // keep the game's flat HUD bracket hidden
        API::UObject* glow_a = nullptr; API::UObject* glow_c = nullptr;
        if (m.s.pull_hl && pawn != nullptr) {
            if (m.state() == grab::St::Armed && m.far_target()) { glow_a = target_actor_; glow_c = target_comp_; }
            else for (int s : {dom, off}) if (can_scan[s] && alive(cand_a_[s]) && alive(cand_c_[s])) { glow_a = cand_a_[s]; glow_c = cand_c_[s]; break; }
        }
        world_glow(pawn, glow_a, glow_c, t);
        pose(hands, side, o.pose);
        if (two_) pose(hands, two_side_, grab::Pose::Grab); else hands.set_override(sec, false, nullptr);
        if (m.state() == grab::St::Idle || m.state() == grab::St::Pass) target_actor_ = target_comp_ = nullptr;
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

    void pose(handmesh::HandMeshes& hands, int side, grab::Pose ps) {
        float curl[5];
        const int hp = m.s.hand_pose;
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
    struct GripSpot { bool on = false, handle = false; grab::V spot, com; };   // component space (cm, scaled)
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
        if (prop_cls_ == nullptr || !actor->is_a(prop_cls_)) { why = "not a prop"; return false; }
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

    // Grip pressed: a loose prop at the palm (nearest by its bounds), else the game's look target.
    // look: the look ray's target counts too (only for the hand that drives the game's look ray).
    void probe(API::UObject* pawn, V3 palm, grab::In& in, bool cand_seen, int side, bool look) {
        std::string log = std::string("grab: ") + (side ? "right" : "left") + " grip at ";
        char b[160];
        snprintf(b, sizeof b, "palm %.0f %.0f %.0f: ", palm.x, palm.y, palm.z); log += b;
        float best = 1e9f;
        API::UObject* best_c = nullptr; API::UObject* best_a = nullptr;
        {
            Call c(ksl(), L"SphereOverlapComponents");
            static uint8_t types[1] = {3};   // lib_obj_C.obj_phys: the game's physics-object type query
            handmesh::TArr<uint8_t> ta{types, 1, 1};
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
                    if (!simulating(comp)) continue;
                    Call g(comp, L"GetOwner");
                    API::UObject* actor = nullptr;
                    if (!g.run() || !g.get(L"ReturnValue", actor)) continue;
                    std::string why;
                    if (!loose_prop(actor, why)) { if (n++ < 3) log += name_of(actor) + " skipped (" + why + "), "; continue; }
                    V3 o, e; float r;
                    if (!bounds(comp, o, e, r)) continue;
                    const float d = grab::box_dist(gv(palm), gv(o), gv(e));
                    if (d < best) { best = d; best_c = comp; best_a = actor; }
                }
                snprintf(b, sizeof b, "%d at the palm", out.num); log += b;
            } else log += "palm search failed";
        }
        if (best_c != nullptr) {
            in.at_palm = true; target_actor_ = best_a; target_comp_ = best_c;
            snprintf(b, sizeof b, "; hand pick-up %s (%.1f cm)", name_of(best_a).c_str(), best); log += b;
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
            if (alive(la) && loose_prop(la, why)) {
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
                } else log += "; look target " + name_of(la) + " not loose";
            } else if (alive(la)) log += "; look target " + name_of(la) + ": " + why;
            else log += "; no look target";
        }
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
            if (!g.run() || !g.get(L"ReturnValue", actor) || !loose_prop(actor, why)) continue;
            cs.push_back({sc, actor, comp, o});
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
        if (grab::in_list(m.s.handles, cls)) {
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
        const grab::V Gp = grab::add(gv(G), grab::mv(H, {m.s.obj_off[0], m.s.obj_off[1], m.s.obj_off[2]}));
        const grab::V t = grab::hold_target(Gp, adjusted(H), rel_, grip_.com, grip_.spot);
        T = V3{t.x, t.y, t.z};
        return true;
    }
    // The hand frame turned by the held-object adjust (grab_obj_pitch/yaw/roll).
    grab::M adjusted(const grab::M& hand) const {
        return grab::mm(hand, grab::from_rot({m.s.obj_rot[0], m.s.obj_rot[1], m.s.obj_rot[2]}));
    }
    void turn_with_hand(API::UObject* pawn, V3 fx, V3 fy, V3 fz) {
        write_rot(pawn, grab::to_rot(grab::mm(adjusted(grab::M{gv(fx), gv(fy), gv(fz)}), rel_)));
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
