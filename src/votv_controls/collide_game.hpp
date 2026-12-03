// VOTV VR: hands and head stop at walls; hands shove and punch loose objects (the mannequins). Game side (UEVR
// calls). Settings coll_* / head_* (VR settings > Collision). Switches pressed by touch: switch_game.hpp.
//
// Checked in the game (dumps, 2026-12-01):
// - mainPlayer_C.attack() (the fist / melee): LineTraceSingle, int_objects.addDamage(self, damage, hit, forward x
//   weaponData.force, false), the hit's PhysMat sound via lib_C.getPhysicalAsAudio -> sound_impact
//   (PlaySoundAtLocation), and AddImpulseAtLocation only if the hit component IsSimulatingPhysics. Unarmed
//   weaponData: damage 10, force 1000. mainPlayer_C.kick() does the same with a SphereTrace and impulse/GetMass.
//   So a punch here = the same calls, with the impulse from the hand's real speed instead of the camera forward.
// - The mannequins (prop_mannequin_C "mann1"/"mann2", gamemode.allManns) and nearly every loose object are prop_C:
//   StaticMesh simulating physics (ObjectType PhysicsBody). Loose objects never stop the hand, they get shoved.
//
// How the hand is stopped: votv_hands.lua builds root (UEVR motion controller) -> frame -> PolyOne mesh. This file
// inserts one SceneComponent of its own between root and frame (nobody else writes it) and sets its relative
// location so the palm sits where a sphere swept from the chest to the tracked palm first hits fixed geometry.
// Everything that reads the hand (pickup, doors, switches, fingertip touch) then sees the stopped hand.
// Head: the game camera sits inside the capsule; a sphere swept from it to the HMD eye point finds walls the head
// went into; mode 1 moves the pawn back by the horizontal part (swept, so it can't enter another wall), mode 2 fades.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "door.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "uevr/API.hpp"

namespace collide {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using handmesh::V3;

struct Settings {
    bool hands = true;        // coll_on: hands stop at walls and fixed objects
    float hand_r = 4;         // coll_r_cm: radius of the palm ball
    float drop = 20;          // coll_anchor_cm: sweep starts this far below the eyes (chest)
    bool push = true;         // coll_push: hands shove loose objects
    bool props_block = true;  // coll_props_block: loose objects stop hands and head too (else hands pass through them)
    float strength = 1;       // coll_strength: impulse multiplier
    float hand_kg = 5;        // coll_hand_kg: effective hand weight (objects lighter than this take the hand's speed)
    float min_speed = 40;     // coll_min_speed cm/s: slower hand moves don't shove
    float max_speed = 900;    // cm/s cap (tracking jumps)
    float punch_speed = 150;  // coll_punch_speed cm/s: first contact at least this fast = punch (sound, damage)
    bool sound = true;        // coll_sound
    bool damage = false;      // coll_damage: punches call the game's addDamage like the fist
    bool haptic = false;      // coll_haptic
    float haptic_amp = 0.3f;  // coll_haptic_amp
    int head = 1;             // head_coll: 0 off, 1 push body back, 2 fade to black
    float head_r = 10;        // head_r_cm
    float fade_cm = 10;       // head_fade_cm: depth for a full fade
    bool log = true;          // coll_log
};

class Glue {
public:
    Settings s;
    std::vector<API::UObject*> pass_through;   // free swing-door leaves (door_game.hpp moves them): hands go through
    std::function<void(const std::string&)> event;
    std::function<bool(V3&, double&)> head;   // eye midpoint (world cm), pose age ms

    // blocked: menu, typing, pointer, computer or seat has the hands/head. extra_ignore: pull target in flight.
    void tick(double t, bool blocked, handmesh::HandMeshes& hands, API::UObject* extra_ignore) {
        API::UObject* pawn = API::get()->get_local_pawn(0);
        if (pawn == nullptr) { pawn_ = nullptr; for (auto& h : hand_) h = Hand{}; return; }
        if (pawn != pawn_) { pawn_ = pawn; for (auto& h : hand_) h = Hand{}; faded_ = 0; }
        if (t - solid_t_ > 5000) { solid_t_ = t; solid_.clear(); }
        V3 hd; double age = 1e9;
        const bool have_head = head && head(hd, age);
        if (blocked || !s.hands || !have_head) { release(); }
        else hands_tick(pawn, t, hd, hands, extra_ignore);
        head_tick(pawn, t, blocked || !have_head || age > 60, hd);
    }

    // Hands back on the controllers (no offset), fade off.
    void release() {
        for (int side = 0; side < 2; ++side) {
            Hand& h = hand_[side];
            if (alive(h.push) && (h.rel.x != 0 || h.rel.y != 0 || h.rel.z != 0)) { h.rel = {}; set_rel(h.push, h.rel); }
            h.blocked = false; h.touch.clear();
        }
    }

    // climb_game.hpp: where the controller puts the palm (before any wall stop), world cm.
    bool tracked_palm(int side, handmesh::HandMeshes& hands, V3& out) {
        V3 palm, fx, fy, fz;
        if (!hands.palm_world(side, palm, fx, fy, fz)) return false;
        out = palm;
        Hand& h = hand_[side & 1];
        API::UObject* root = alive(h.push) ? parent(h.push) : nullptr;
        V3 rl, rx, ry, rz;
        if (root != nullptr && axes(root, rl, rx, ry, rz)) out = palm - (rx * h.rel.x + ry * h.rel.y + rz * h.rel.z);
        return true;
    }
    // climb_game.hpp: fixed (not simulating) solid surfaces at the tracked palm, nearest first: the palm ball swept
    // from the chest to reach cm past the palm (walls, the face of a ledge), then straight down from reach cm above
    // the palm to reach cm below it (a ledge top under the hand).
    struct Surface { API::UObject* actor = nullptr; API::UObject* comp = nullptr; V3 at, normal; float dist = 1e9f; };
    void surfaces_at(API::UObject* pawn, V3 hd, V3 palm, float reach, API::UObject* extra, std::vector<Surface>& out) {
        out.clear();
        std::vector<API::UObject*> ign;
        base_ignore(pawn, ign, extra);
        std::vector<Hit> hits;
        auto take = [&](const std::vector<Hit>& hs) {
            for (auto& h : hs) {
                if (simulating(h.comp)) continue;
                Surface f; f.actor = h.actor; f.comp = h.comp; f.at = h.impact; f.normal = h.normal; f.dist = len(h.impact - palm);
                out.push_back(f);
                return;
            }
        };
        const V3 chest = hd - V3{0, 0, s.drop};
        const V3 dir = palm - chest;
        const float l = len(dir);
        if (l > 1) { sweep(pawn, chest, palm + dir * (reach / l), s.hand_r, ign, hits); take(hits); }
        sweep(pawn, palm + V3{0, 0, reach}, palm - V3{0, 0, reach}, s.hand_r, ign, hits);
        take(hits);
        std::sort(out.begin(), out.end(), [](const Surface& a, const Surface& b) { return a.dist < b.dist; });
    }

    // Edge of a wall: the palm is on a wall's side just under its top (a hand on a ledge edge touches the side first).
    // Like the game's own ledge check (mainPlayer_C.processClimb traces down from above, just inside the wall), a small
    // ball goes down from up cm above the palm, 3 cm inside the wall, to just under the palm. A top surface found
    // (normal z >= top_z, not started inside something = a taller wall) is that wall's ledge top.
    bool edge_top(API::UObject* pawn, const Surface& wall, V3 palm, float up, float top_z, API::UObject* extra, Surface& top) {
        V3 in{-wall.normal.x, -wall.normal.y, 0};
        const float l = len(in);
        if (l < 0.5f || up <= 0) return false;   // not a wall side
        in = in * (1.f / l);
        const V3 base = V3{wall.at.x, wall.at.y, palm.z} + in * 3.f;
        std::vector<API::UObject*> ign;
        base_ignore(pawn, ign, extra);
        std::vector<Hit> hits;
        if (!sweep(pawn, base + V3{0, 0, up}, base - V3{0, 0, 3.f}, 1.5f, ign, hits)) return false;
        for (auto& h : hits) {
            if (simulating(h.comp)) continue;
            if (h.normal.z < top_z) return false;
            top.actor = h.actor; top.comp = h.comp; top.at = h.impact; top.normal = h.normal; top.dist = len(h.impact - palm);
            return true;
        }
        return false;
    }

    // climb_game.hpp: is the part behind this face thin enough for a hand to wrap (pipe, rail, rung, shelf board)? A thin
    // trace from thin cm behind the face hit back out to 2 cm in front of it: if it starts outside the part (thinner than
    // thin cm) it meets the part's back side. back_dot = that hit's normal . face normal (-1 = facing away).
    bool thin_at(API::UObject* pawn, const Surface& face, float thin, API::UObject* extra, bool& same, float& back_dot) {
        same = false; back_dot = 1;
        if (thin <= 0 || !alive(face.comp)) return false;
        std::vector<API::UObject*> ign;
        base_ignore(pawn, ign, extra);
        std::vector<Hit> hits;
        if (!sweep(pawn, face.at - face.normal * thin, face.at + face.normal * 2.f, 0.1f, ign, hits)) return false;
        for (auto& h : hits) {
            if (h.comp != face.comp) continue;
            same = true; back_dot = h.normal.dot(face.normal);
            return true;
        }
        return false;
    }

    // climb_game.hpp: capsule sweep of the body by d; returns how far it got.
    float body_sweep(API::UObject* pawn, V3 d) {
        V3 a0, a1;
        handmesh::HandMeshes::vec_call(pawn, L"K2_GetActorLocation", a0);
        Call m(pawn, L"K2_AddActorWorldOffset");
        bool sw = true;
        if (!(m.set(L"DeltaLocation", d) && m.set(L"bSweep", sw) && m.run())) return 0;
        handmesh::HandMeshes::vec_call(pawn, L"K2_GetActorLocation", a1);
        return len(a1 - a0);
    }

private:
    struct Hand {
        API::UObject* push = nullptr;   // our SceneComponent between the UEVR root and the hand frame
        V3 rel;                          // its relative location (root space)
        door::Vel vel;
        bool blocked = false;
        std::string block_name;
        std::vector<API::UObject*> touch;   // loose actors in contact last tick
        double punch_t = -1e9, log_t = -1e9;
    };
    struct Hit {
        bool hit = false, start = false;
        V3 loc, impact, normal;
        API::UObject* actor = nullptr;
        API::UObject* comp = nullptr;
        API::UObject* phys = nullptr;
        std::array<uint8_t, 0x88> raw{};
    };

    Hand hand_[2];
    API::UObject* pawn_ = nullptr;
    API::UObject* ksl_ = nullptr;
    API::UObject* gps_ = nullptr;
    API::UObject* lib_ = nullptr;
    API::UObject* slap_ = nullptr;
    API::UClass* scene_cls_ = nullptr;
    double head_log_t_ = -1e9;
    float faded_ = 0;
    V3 last_head_;
    bool head_in_ = false;

    struct alignas(16) Xform { float q[4]{0, 0, 0, 1}; float t[3]{0, 0, 0}; float pad = 0; float sc[3]{1, 1, 1}; float pad2 = 0; };

    static V3 dv3(door::V v) { return {v.x, v.y, v.z}; }
    static door::V vd(V3 v) { return {v.x, v.y, v.z}; }
    static float len(V3 v) { return std::sqrt(v.dot(v)); }
    static API::UObject* prop_obj(API::UObject* o, const wchar_t* n) { return alive(o) ? grabgame::GrabGlue::obj_prop_pub(o, n) : nullptr; }
    static std::string name(API::UObject* o) { return grabgame::GrabGlue::name_pub(o); }
    void say(const std::string& m) { if (s.log && event) event("collision: " + m); }

    API::UObject* cdo(API::UObject*& slot, const wchar_t* path) {
        if (slot == nullptr) { auto* c = API::get()->find_uobject<API::UClass>(path); if (c != nullptr) slot = c->get_class_default_object(); }
        return slot;
    }
    API::UObject* ksl() { return cdo(ksl_, L"Class /Script/Engine.KismetSystemLibrary"); }
    API::UObject* gps() { return cdo(gps_, L"Class /Script/Engine.GameplayStatics"); }
    API::UObject* lib() { return cdo(lib_, L"BlueprintGeneratedClass /Game/main/lib.lib_C"); }

    static API::UObject* parent(API::UObject* c) {
        Call g(c, L"GetAttachParent");
        API::UObject* p = nullptr;
        if (g.run()) g.get(L"ReturnValue", p);
        return alive(p) ? p : nullptr;
    }
    static bool attach(API::UObject* child, API::UObject* to) {
        Call a(child, L"K2_AttachToComponent");   // SocketName None, all rules KeepRelative (0), no weld
        return a.set(L"Parent", to) && a.run();
    }
    static void set_rel(API::UObject* c, V3 v) {
        Call r(c, L"K2_SetRelativeLocation");
        bool tp = true;
        r.set(L"NewLocation", v) && r.set(L"bTeleport", tp) && r.run();
    }
    static bool axes(API::UObject* c, V3& loc, V3& fx, V3& fy, V3& fz) {
        using H = handmesh::HandMeshes;
        return H::vec_call(c, L"K2_GetComponentLocation", loc) && H::vec_call(c, L"GetForwardVector", fx)
            && H::vec_call(c, L"GetRightVector", fy) && H::vec_call(c, L"GetUpVector", fz);
    }
    static bool simulating(API::UObject* comp) {
        Call c(comp, L"IsSimulatingPhysics");
        bool b = false;
        return c.run() && c.get(L"ReturnValue", b) && b;
    }

    // Our component between root and frame; (re)inserted when the hands were rebuilt.
    API::UObject* ensure_push(int side, handmesh::HandMeshes& hands) {
        Hand& h = hand_[side];
        API::UObject* mesh = hands.comp(side);
        if (!alive(mesh)) return nullptr;
        API::UObject* frame = parent(mesh);
        if (frame == nullptr) return nullptr;
        API::UObject* p = parent(frame);
        if (p == nullptr) return nullptr;
        if (p == h.push && alive(h.push)) return h.push;
        if (scene_cls_ == nullptr) scene_cls_ = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.SceneComponent");
        API::UObject* owner = nullptr;
        { Call o(mesh, L"GetOwner"); if (o.run()) o.get(L"ReturnValue", owner); }
        if (scene_cls_ == nullptr || !alive(owner)) return nullptr;
        Call a(owner, L"AddComponentByClass");
        Xform id; bool manual = true;
        API::UObject* nc = nullptr;
        if (!a.set(L"Class", scene_cls_) || !a.set(L"bManualAttachment", manual) || !a.set(L"relativeTransform", id) || !a.run() || !a.get(L"ReturnValue", nc) || !alive(nc)) {
            say(std::string("could not add the hand offset part for the ") + (side ? "right" : "left") + " hand");
            return nullptr;
        }
        attach(nc, p);
        set_rel(nc, {});
        attach(frame, nc);
        h.push = nc; h.rel = {};
        say(std::string(side ? "right" : "left") + " hand ready (offset part inserted between the controller and the hand frame)");
        return nc;
    }

    // Every object with collision, whatever it answers to the Visibility/Camera channels (user 2026-12-01: "collision
    // with all objects that has collision"): SphereTraceMultiForObjects over all six engine object types
    // (EObjectTypeQuery 0..5 = WorldStatic, WorldDynamic, Pawn, PhysicsBody, Vehicle, Destructible; the game's kick()
    // traces type 3 = PhysicsBody the same way). Object queries also return trigger volumes (they ignore responses),
    // so a hit only counts when its component blocks Pawn or PhysicsBody (solid()). Hits come sorted along the sweep;
    // initial overlaps are skipped. The player is ignored (bIgnoreSelf + ign).
    bool sweep(API::UObject* pawn, V3 a, V3 b, float r, const std::vector<API::UObject*>& ign, std::vector<Hit>& hits, int max_hits = 4) {
        hits.clear();
        Call c(ksl(), L"SphereTraceMultiForObjects");
        handmesh::TArr<API::UObject*> ia{const_cast<API::UObject**>(ign.data()), (int32_t)ign.size(), (int32_t)ign.size()};
        static uint8_t types[6] = {0, 1, 2, 3, 4, 5};
        handmesh::TArr<uint8_t> ta{types, 6, 6};
        bool f = false, t = true;
        if (!(c.set(L"WorldContextObject", pawn) && c.set(L"Start", a) && c.set(L"End", b) && c.set(L"Radius", r) && c.set(L"ObjectTypes", ta)
              && c.set(L"bTraceComplex", f) && c.set(L"ActorsToIgnore", ia) && c.set(L"bIgnoreSelf", t) && c.run())) return false;
        handmesh::TArr<uint8_t> out{nullptr, 0, 0};
        if (!c.get(L"OutHits", out) || out.data == nullptr) return true;
        API::TArray<uint8_t> own{out.data, out.num, out.max};   // engine memory: freed by its destructor
        for (int i = 0; i < out.num && (int)hits.size() < max_hits; ++i) {
            Hit h;
            std::memcpy(h.raw.data(), out.data + (size_t)i * 0x88, 0x88);   // FHitResult is 0x88 bytes (SDK dump)
            h.start = (h.raw[0x5D] & 2) != 0;   // bStartPenetrating (bit 1 at 0x5D)
            if (h.start) continue;
            h.hit = true;
            std::memcpy(&h.loc, h.raw.data() + 0x0C, 12);
            std::memcpy(&h.impact, h.raw.data() + 0x18, 12);
            std::memcpy(&h.normal, h.raw.data() + 0x30, 12);
            Call bh(gps(), L"BreakHitResult");
            if (bh.set(L"Hit", h.raw) && bh.run()) { bh.get(L"HitActor", h.actor); bh.get(L"HitComponent", h.comp); bh.get(L"PhysMat", h.phys); }
            if (!alive(h.comp) || !solid(h.comp)) continue;
            hits.push_back(h);
        }
        return true;
    }

    // Blocks Pawn (2) or PhysicsBody (5): a real surface, not a trigger. Cached per component, cache dropped every 5 s.
    std::unordered_map<API::UObject*, bool> solid_;
    double solid_t_ = -1e9;
    bool solid(API::UObject* comp) {
        auto it = solid_.find(comp);
        if (it != solid_.end()) return it->second;
        bool r = false;
        for (uint8_t ch : {(uint8_t)2, (uint8_t)5}) {
            Call g(comp, L"GetCollisionResponseToChannel");
            uint8_t resp = 0;
            if (g.set(L"Channel", ch) && g.run() && g.get(L"ReturnValue", resp) && resp == 2) { r = true; break; }
        }
        solid_[comp] = r;
        return r;
    }

    void base_ignore(API::UObject* pawn, std::vector<API::UObject*>& ign, API::UObject* extra) {
        ign.clear();
        ign.push_back(pawn);
        for (const wchar_t* n : {L"grabbing_actor", L"holdingActor_main"}) { API::UObject* a = prop_obj(pawn, n); if (alive(a)) ign.push_back(a); }
        if (alive(extra)) ign.push_back(extra);
    }

    void hands_tick(API::UObject* pawn, double t, V3 hd, handmesh::HandMeshes& hands, API::UObject* extra) {
        std::vector<API::UObject*> ign;
        for (int side = 0; side < 2; ++side) {
            Hand& h = hand_[side];
            API::UObject* push = ensure_push(side, hands);
            if (push == nullptr) continue;
            API::UObject* root = parent(push);
            V3 palm, fx, fy, fz, rl, rx, ry, rz;
            if (root == nullptr || !hands.palm_world(side, palm, fx, fy, fz) || !axes(root, rl, rx, ry, rz)) continue;
            const V3 want = palm - (rx * h.rel.x + ry * h.rel.y + rz * h.rel.z);   // where the tracked hand is
            const V3 vel = dv3(h.vel.step(vd(want), t));
            const V3 anchor = hd - V3{0, 0, s.drop};
            base_ignore(pawn, ign, extra);
            for (API::UObject* o : pass_through) if (alive(o)) ign.push_back(o);
            struct Contact { API::UObject* a; API::UObject* c; API::UObject* phys; V3 at, n; std::array<uint8_t, 0x88> raw; };
            std::vector<Contact> loose;
            Hit block;
            std::vector<Hit> hits;
            sweep(pawn, anchor, want, s.hand_r, ign, hits);
            for (auto& hit : hits) {
                if (simulating(hit.comp)) {
                    loose.push_back({hit.actor, hit.comp, hit.phys, hit.impact, hit.normal, hit.raw});
                    if (s.props_block) { block = hit; break; }   // loose things stop the hand too (and still get shoved)
                    continue;
                }
                block = hit;
                break;
            }
            V3 corr{};
            if (block.hit) corr = block.loc - want;
            const V3 rel{corr.dot(rx), corr.dot(ry), corr.dot(rz)};
            const V3 dr = rel - h.rel;
            if (dr.dot(dr) > 0.0025f) { h.rel = rel; set_rel(push, rel); }
            if (block.hit != h.blocked) {
                h.blocked = block.hit;
                if (block.hit) { h.block_name = name(block.actor); char b[120]; snprintf(b, sizeof b, " (hand held %.1f cm back from the controller)", len(corr)); say(std::string(side ? "right" : "left") + " hand stopped by " + h.block_name + b); }
                else say(std::string(side ? "right" : "left") + " hand free again (was stopped by " + h.block_name + ")");
            }
            shove(pawn, side, t, vel, loose);
        }
    }

    template <class C>
    void shove(API::UObject* pawn, int side, double t, V3 vel, const std::vector<C>& loose) {
        Hand& h = hand_[side];
        std::vector<API::UObject*> now;
        float sp = len(vel);
        if (sp > s.max_speed) { vel = vel * (s.max_speed / sp); sp = s.max_speed; }
        for (auto& c : loose) {
            if (!alive(c.a) || !alive(c.c)) continue;
            now.push_back(c.a);
            const bool first = std::find(h.touch.begin(), h.touch.end(), c.a) == h.touch.end();
            const V3 n_in = c.n * -1.f;
            const float vin = vel.dot(n_in);
            if (first) { char b[120]; snprintf(b, sizeof b, " (hand %.0f cm/s, %.0f cm/s into it)", sp, vin); say(std::string(side ? "right" : "left") + " hand touched " + name(c.a) + b); }
            if (!s.push || vin < s.min_speed || sp < 1) continue;
            V3 pv{};
            { Call g(c.c, L"GetPhysicsLinearVelocityAtPoint"); if (g.set(L"Point", c.at) && g.run()) g.get(L"ReturnValue", pv); }
            const float rel = vin - pv.dot(n_in);
            if (rel <= 0) continue;
            float mass = 0;
            { Call g(c.c, L"GetMass"); if (g.run()) g.get(L"ReturnValue", mass); }
            if (mass <= 0) continue;
            const V3 dir = vel * (1.f / sp);
            const float meff = std::min(mass, s.hand_kg);
            const V3 imp = dir * (meff * rel * s.strength);
            { Call a(c.c, L"AddImpulseAtLocation"); a.set(L"impulse", imp) && a.set(L"Location", c.at) && a.run(); }
            const bool punch = first && vin >= s.punch_speed && t - h.punch_t > 250;
            if (punch) { h.punch_t = t; hit_fx(pawn, side, c, vin, dir); }
            if (punch || t - h.log_t > 1000) {
                h.log_t = t;
                char b[200]; snprintf(b, sizeof b, " %s (hand %.0f cm/s into it, %.1f kg, impulse %.0f)", name(c.a).c_str(), vin, mass, len(imp));
                say(std::string(side ? "right" : "left") + (punch ? " hand punched" : " hand shoved") + b);
            }
        }
        h.touch.swap(now);
    }

    template <class C>
    void hit_fx(API::UObject* pawn, int side, const C& c, float vin, V3 dir) {
        if (s.sound) {   // as mainPlayer_C.attack(): the surface's own impact sound
            API::UObject* snd = nullptr;
            if (alive(c.phys) && lib() != nullptr) {
                Call l(lib_, L"getPhysicalAsAudio");
                API::UObject* apm = nullptr;
                if (l.set(L"physicalMaterial", c.phys) && l.set(L"__WorldContext", pawn) && l.run() && l.get(L"audioPhysMat", apm) && alive(apm)) snd = prop_obj(apm, L"sound_impact");
            }
            if (!alive(snd)) {   // no material sound: the game's body slap (kick on a character)
                if (slap_ == nullptr) slap_ = API::get()->find_uobject<API::UObject>(L"SoundCue /Game/audio/effects/physics/impact/impact_bodyH_slap_Cue.impact_bodyH_slap_Cue");
                snd = slap_;
            }
            if (alive(snd)) {
                Call p(gps(), L"PlaySoundAtLocation");
                const float vol = std::clamp(vin / 500.f, 0.25f, 1.f), one = 1.f;
                p.set(L"WorldContextObject", pawn) && p.set(L"Sound", snd) && p.set(L"Location", c.at) && p.set(L"VolumeMultiplier", vol) && p.set(L"PitchMultiplier", one) && p.run();
            }
        }
        if (s.damage) {   // as the fist: int_objects.addDamage(player, damage, hit, impact, false)
            Call d(c.a, L"addDamage");
            const float dmg = 10.f * std::clamp(vin / 500.f, 0.3f, 2.f);
            const V3 impact = dir * 1000.f;
            d.set(L"actor", pawn) && d.set(L"damage", dmg) && d.set(L"hit", c.raw) && d.set(L"impact", impact) && d.run();
        }
        if (s.haptic) {
            auto src = side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
            API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.06f, 120.f, std::clamp(s.haptic_amp, 0.f, 1.f), src);
        }
    }

    void fade(API::UObject* pawn, float a) {
        if (std::fabs(a - faded_) < 0.02f && !(a == 0 && faded_ != 0)) return;
        Call g(gps(), L"GetPlayerCameraManager");
        int32_t idx = 0;
        API::UObject* pcm = nullptr;
        if (!g.set(L"WorldContextObject", pawn) || !g.set(L"playerIndex", idx) || !g.run() || !g.get(L"ReturnValue", pcm) || !alive(pcm)) return;
        if (a <= 0) { Call st(pcm, L"StopCameraFade"); st.run(); }
        else {
            Call f(pcm, L"SetManualCameraFade");
            struct LC { float r, g, b, a; } c{0, 0, 0, 1};   // FLinearColor black
            f.set(L"InFadeAmount", a) && f.set(L"Color", c) && f.run();
        }
        faded_ = a;
    }

    void head_tick(API::UObject* pawn, double t, bool off, V3 hd) {
        if (off || s.head == 0) { if (faded_ != 0) fade(pawn, 0); head_in_ = false; return; }
        const V3 dh0 = hd - last_head_;
        if (dh0.dot(dh0) < 1e-6f && head_in_) return;   // same rendered pose as last tick: a push isn't visible yet
        last_head_ = hd;
        API::UObject* cam = prop_obj(pawn, L"Camera");
        V3 start;
        if (!alive(cam) || !handmesh::HandMeshes::vec_call(cam, L"K2_GetComponentLocation", start)) return;
        std::vector<API::UObject*> ign;
        base_ignore(pawn, ign, nullptr);
        Hit block;
        std::vector<Hit> hits;
        sweep(pawn, start, hd, s.head_r, ign, hits);
        for (auto& hit : hits) {
            if (!s.props_block && simulating(hit.comp)) continue;   // loose objects don't stop the head
            block = hit;
            break;
        }
        if (!block.hit) { if (faded_ != 0) fade(pawn, 0); if (head_in_) say("head out of the wall"); head_in_ = false; return; }
        const V3 d = hd - block.loc;
        const float depth = len(d);
        float residual = depth, moved = 0;
        if (s.head == 1) {
            const V3 dh{d.x, d.y, 0};
            const float l = len(dh);
            if (l > 0.3f) {
                V3 a0, a1;
                handmesh::HandMeshes::vec_call(pawn, L"K2_GetActorLocation", a0);
                Call m(pawn, L"K2_AddActorWorldOffset");
                const V3 delta = dh * (-(l + 0.5f) / l);
                bool sweep = true;
                m.set(L"DeltaLocation", delta) && m.set(L"bSweep", sweep) && m.run();
                handmesh::HandMeshes::vec_call(pawn, L"K2_GetActorLocation", a1);
                const V3 mv = a1 - a0;
                moved = len(V3{mv.x, mv.y, 0});
                residual = std::max(0.f, depth - moved);
            }
        }
        fade(pawn, std::clamp((residual - 2.f) / std::max(1.f, s.fade_cm), 0.f, 1.f));
        if (!head_in_ || t - head_log_t_ > 2000) {
            head_log_t_ = t;
            char b[200]; snprintf(b, sizeof b, "head %.1f cm into %s: %s (moved %.1f cm, %.1f cm left)", depth, name(block.actor).c_str(),
                                  s.head == 1 ? "body pushed back" : "view fading", moved, residual);
            say(b);
        }
        head_in_ = true;
    }
};

}  // namespace collide
