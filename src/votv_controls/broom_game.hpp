// VOTV VR: sweeping with the broom by moving it, game side (UEVR calls). Stroke detection: broom.hpp. Held pose:
// grab::broom_grip (grab_game.hpp setup_grip).
//
// How the game sweeps (dumps/blueprints/objects/prop_broom.txt, 2026-12-01): prop_broom_C : prop_C, defaults force 500,
// speed 1 (prop_broom_Child_C: force 50000, speed 120). Only as the inventory hand item (mainPlayer_C.holdingActor_main,
// attached to `weapon`): RMB = playerHandUse_RMB(player) sets `player` and plays FP_mop_Skeleton_Montage "start" on the
// arms; release plays "back" and clears `player`. Each "clean" anim notify (OnNotifyBegin_6E81..., ubergraph 007F) does:
//   1. LineTraceSingleForObjects(player.arm(0) = camera manager + forward x armLength 200, obj_statDyn = types 0,1);
//      no hit = nothing.
//   2. SphereOverlapActors(hit location, 50 cm, obj_dynPhys = types 1,3, trashBitsPile_C): pile.broomed(location)
//      (trashBitsPile spawns its trash props and shrinks).
//   3. SphereOverlapActors(same, actorChipPile_C): spawn prop_garbageClump_C at the pile + 25 cm up, scale 1.5, its
//      chipType = the pile's, then the pile's K2_DestroyActor.
//   4. SphereOverlapActors(same, any class): each actor's root PrimitiveComponent SetPhysicsLinearVelocity(player
//      forward x force + player velocity, add to current).
// The rate is the montage's notify timing (not in the dumps). VR: the broom carried in the hand (the game's carry,
// grabbing_actor, hand pickup) gets the same four steps at its head: step 1 traces straight down under the head, and
// a sweep fires per broom.hpp stroke instead of per notify. Step 4 pushes along the stroke instead of the body's
// facing, and skips the broom itself (the game's held broom has no collision, so it never finds itself).
// Optional: broom_click = the carrying hand's trigger sweeps (kept from the game, which would throw the broom).
// Push direction (v3): trigger sweeps push along the broom head's face (local Y, flat on the floor, the side away from
// the player); v2 used the direction of the last motion sweep, so a trigger sweep pushed wherever the last stroke went
// (run 2026-12-01_23-35-20: every "(trigger)" line has stroke 0). Motion sweeps push along the stroke (the way the head
// is moving when the sweep fires), so bits go where you sweep them, pull strokes included.
//
// World hit sounds (v3, broom_world_sound). The game (dumps/blueprints/objects/components/comp_physicsImpact.txt):
// prop_C.physicsImpact binds hitCpp to its component's OnComponentHit (0286). Per hit (ubergraph 1E53): hitImpact =
// the hit (20DC), then bpCodeLib::processPhysImpact(owner, component, hit, impulse, audioPhysMat.sound_impact,
// sound_damaged, sound_destroyed, ...) (2112, native, plays the prop's own impact sound); if the other component is
// NOT simulating physics (= world: floor, walls, static meshes; 1A37) and audioPhysMat.staticSound, also the surface's
// own impact sound (1C60); then the scrape loop (2274: SpawnSoundAttached(audioPhysMat.sound_scraping)). noSounds
// (0349) clears audioPhysMat once at init, which silences all three. VR: a pre-hook on the native processPhysImpact
// (its parameters are read from the script after the hook) checks that the calling script frame is the held broom's
// physicsImpact and that hitImpact's component does not simulate physics (the game's own world test), and then clears
// audioPhysMat for that hit; the next tick puts it back. Hits on physics objects keep every sound.
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>

#include "broom.hpp"
#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "mapper.hpp"
#include "menu_panel.hpp"
#include "uevr/API.hpp"

namespace broomgame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using handmesh::V3;

// ---- world hit sound gate (see the top of the file) ----
inline std::atomic<API::UObject*> g_mute_comp{nullptr};   // held broom's physicsImpact while world sounds are off
inline API::UObject* g_muted_comp = nullptr;               // the component whose audioPhysMat the hook cleared
inline API::UObject* g_saved_phys = nullptr;               // and the value to put back
inline int g_calls = 0, g_matched = 0, g_muted = 0, g_kept = 0;
// FFrame (UE 4.27): FOutputDevice (vtable + 2 bools, 0x10), Node 0x10, Object 0x18. Read guarded: a wrong layout only
// means no match (nothing muted).
inline API::UObject* frame_object(void* frame) {
    __try { return *(API::UObject**)((uint8_t*)frame + 0x18); } __except (1) { return nullptr; }
}
inline bool pre_phys_impact(API::UFunction*, API::UObject*, void* frame, void*) {
    ++g_calls;
    API::UObject* comp = g_mute_comp.load();
    if (comp == nullptr || frame == nullptr || frame_object(frame) != comp || !alive(comp)) return true;
    ++g_matched;
    auto* hr = comp->get_property_data<uint8_t>(L"hitImpact");
    static API::UObject* gps = nullptr;
    if (gps == nullptr) { auto* k = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.GameplayStatics"); if (k) gps = k->get_class_default_object(); }
    if (hr == nullptr || gps == nullptr) return true;
    std::array<uint8_t, 0x88> h{};
    std::memcpy(h.data(), hr, h.size());
    Call bh(gps, L"BreakHitResult");
    API::UObject* other = nullptr;
    if (!bh.set(L"Hit", h) || !bh.run() || !bh.get(L"HitComponent", other) || !alive(other)) return true;
    bool sim = true;
    { Call s(other, L"IsSimulatingPhysics"); if (!s.run() || !s.get(L"ReturnValue", sim)) return true; }
    if (sim) { ++g_kept; return true; }   // a physics object: the game's sounds stay
    auto** apm = comp->get_property_data<API::UObject*>(L"audioPhysMat");
    if (apm == nullptr || *apm == nullptr) return true;
    g_saved_phys = *apm; g_muted_comp = comp; *apm = nullptr; ++g_muted;
    if (auto** sc = comp->get_property_data<API::UObject*>(L"scraping"); sc != nullptr && *sc != nullptr) { Call st(comp, L"stopScraping"); st.run(); }
    return true;
}

class BroomGlue {
public:
    broom::Stroke st;
    std::string brooms = "prop_broom_C,prop_broom_Child_C";   // grab_brooms (shared with the held pose)
    std::function<void(const std::string&)> event;
    bool world_sound = false;   // broom_world_sound: 0 = the held broom is silent against floors/walls (objects keep their sounds)

    // side: the hand that carries (grab_.active_side). Masks that hand's trigger while broom_click sweeps with it.
    void tick(votv::PadState& p, double t, int side, bool blocked) {
        API::UObject* pawn = blocked || !st.s.on ? nullptr : API::get()->get_local_pawn(0);
        API::UObject* actor = pawn ? grabgame::GrabGlue::obj_prop_pub(pawn, L"grabbing_actor") : nullptr;
        API::UObject* comp = pawn ? grabgame::GrabGlue::obj_prop_pub(pawn, L"grabbing_component") : nullptr;
        restore_sound();
        if (!alive(actor) || !alive(comp) || !grab::in_list(brooms, class_of(actor))) { drop(); return; }
        if (actor != actor_) { drop(); actor_ = actor; if (!head_local(comp)) { say("broom: carried, but its mesh bounds are missing: no sweeping"); } else say("broom: carried, sweeping by moving its head along the floor is on"); }
        gate_sound(actor);
        if (!have_head_) return;
        V3 head;
        if (!head_world(comp, head)) return;
        V3 floor; float gap = -1;
        if (trace_floor(pawn, actor, head, floor)) gap = head.z - floor.z;
        if (st.update(t, {head.x, head.y, head.z}, gap)) sweep(pawn, actor, floor, gap, st.stroke, st.speed, V3{st.dir.x, st.dir.y, 0}, false, t);

        float& trig = side ? p.rt : p.lt;
        if (st.s.click && trig >= 0.55f) {
            trig = 0;   // the game's trigger while carrying = throw
            V3 face;
            if (t - click_t_ >= st.s.click_ms && gap >= 0 && face_dir(pawn, comp, head, face)) { click_t_ = t; sweep(pawn, actor, floor, gap, 0, st.speed, face, true, t); }
        }
    }

private:
    API::UObject* actor_ = nullptr;
    V3 head_l_{};
    bool have_head_ = false;
    double click_t_ = -1e9, log_t_ = -1e9;
    int quiet_ = 0;
    API::UObject *ksl_ = nullptr, *gps_ = nullptr;
    API::UClass *pile_cls_ = nullptr, *chip_cls_ = nullptr, *clump_cls_ = nullptr;

    void say(const std::string& s) { if (event) event(s); }
    void drop() {
        g_mute_comp = nullptr;
        restore_sound();
        if (actor_ != nullptr) {
            st.reset();
            char b[200];
            snprintf(b, sizeof b, "broom: no longer carried (impact sound hook: %d calls, %d from the broom, %d world hits silenced, %d object hits kept)", g_calls, g_matched, g_muted, g_kept);
            say(b);
        }
        actor_ = nullptr; have_head_ = false;
    }
    // Put back the audioPhysMat the hook cleared for the last world hit (it is only needed for that hit's sounds).
    static void restore_sound() {
        if (g_muted_comp != nullptr) {
            if (alive(g_muted_comp)) if (auto** apm = g_muted_comp->get_property_data<API::UObject*>(L"audioPhysMat"); apm != nullptr && *apm == nullptr) *apm = g_saved_phys;
            g_muted_comp = nullptr; g_saved_phys = nullptr;
        }
    }
    bool hooked_ = false, hook_ok_ = false;
    void gate_sound(API::UObject* broom) {
        API::UObject* pi = nullptr;
        if (auto** p = broom->get_property_data<API::UObject*>(L"physicsImpact")) pi = *p;
        if (world_sound || !alive(pi)) { g_mute_comp = nullptr; return; }
        if (!hooked_) {
            hooked_ = true;
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/VotV.bpCodeLib");
            auto* fn = cls ? cls->find_function(L"processPhysImpact") : nullptr;
            hook_ok_ = fn != nullptr && fn->hook_ptr(&pre_phys_impact, nullptr);
            say(hook_ok_ ? "broom: hooked bpCodeLib.processPhysImpact (held broom silent against floors and walls)" : "broom: processPhysImpact hook FAILED: world hit sounds stay");
        }
        g_mute_comp = hook_ok_ ? pi : nullptr;
    }
    // Trigger sweep push: the head's face (broom local Y) flat on the floor, the side pointing away from the player.
    bool face_dir(API::UObject* pawn, API::UObject* comp, V3 head, V3& out) {
        grab::Rot r{};
        V3 pl;
        if (!ret(comp, L"K2_GetComponentRotation", r) || !ret(pawn, L"K2_GetActorLocation", pl)) return false;
        const grab::V y = grab::from_rot(r).y;
        float l = std::sqrt(y.x * y.x + y.y * y.y);
        if (l < 0.2f) return false;   // face pointing at the floor or the sky: no flat direction
        out = {y.x / l, y.y / l, 0};
        if (out.x * (head.x - pl.x) + out.y * (head.y - pl.y) < 0) out = out * -1.f;
        return true;
    }

    static std::string class_of(API::UObject* o) {
        if (!alive(o) || o->get_class() == nullptr) return "";
        std::wstring w = o->get_class()->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }
    static API::UObject* cdo(API::UObject*& c, const wchar_t* cls) {
        if (c == nullptr) { auto* k = API::get()->find_uobject<API::UClass>(cls); if (k != nullptr) c = k->get_class_default_object(); }
        return c;
    }
    API::UObject* ksl() { return cdo(ksl_, L"Class /Script/Engine.KismetSystemLibrary"); }
    API::UObject* gps() { return cdo(gps_, L"Class /Script/Engine.GameplayStatics"); }
    static API::UClass* cls(API::UClass*& c, const wchar_t* path) { if (c == nullptr) c = API::get()->find_uobject<API::UClass>(path); return c; }
    template <class T> static bool ret(API::UObject* o, const wchar_t* fn, T& v) { Call c(o, fn); return c.run() && c.get(L"ReturnValue", v); }

    // Bristle end in component space: centre of the bounds' min-Z face (grab::broom_grip has the mesh facts).
    bool head_local(API::UObject* comp) {
        Call c(comp, L"GetLocalBounds");
        V3 mn{}, mx{};
        have_head_ = c.run() && c.get(L"Min", mn) && c.get(L"Max", mx) && mx.z > mn.z;
        head_l_ = {(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, mn.z};
        return have_head_;
    }
    bool head_world(API::UObject* comp, V3& out) {
        V3 L, S; grab::Rot r{};
        if (!ret(comp, L"K2_GetComponentLocation", L) || !ret(comp, L"K2_GetComponentRotation", r) || !ret(comp, L"K2_GetComponentScale", S)) return false;
        const grab::V w = grab::mv(grab::from_rot(r), {head_l_.x * S.x, head_l_.y * S.y, head_l_.z * S.z});
        out = L + V3{w.x, w.y, w.z};
        return true;
    }
    // Step 1 under the head: the game's object types (obj_statDyn 0,1) from 20 cm above the head to 60 cm below.
    bool trace_floor(API::UObject* pawn, API::UObject* broom, V3 head, V3& at) {
        Call c(ksl(), L"LineTraceSingleForObjects");
        API::UObject* ign[2] = {pawn, broom};
        handmesh::TArr<API::UObject*> ia{ign, 2, 2};
        static uint8_t types[2] = {0, 1};
        handmesh::TArr<uint8_t> ta{types, 2, 2};
        const V3 a = head + V3{0, 0, 20}, b = head - V3{0, 0, 60};
        bool f = false, tr = true; uint8_t dbg = 0;
        if (!(c.set(L"WorldContextObject", pawn) && c.set(L"Start", a) && c.set(L"End", b) && c.set(L"ObjectTypes", ta) && c.set(L"bTraceComplex", f)
              && c.set(L"ActorsToIgnore", ia) && c.set(L"DrawDebugType", dbg) && c.set(L"bIgnoreSelf", tr) && c.run())) return false;
        bool hit = false;
        std::array<uint8_t, 0x88> h{};
        if (!c.get(L"ReturnValue", hit) || !hit || !c.get(L"OutHit", h)) return false;
        std::memcpy(&at, h.data() + 0x0C, 12);   // FHitResult.Location (the game's step 2-4 centre)
        return true;
    }
    // SphereOverlapActors(at, 50, obj_dynPhys 1,3, filter) as the game's steps 2-4.
    std::vector<API::UObject*> overlap(API::UObject* pawn, V3 at, API::UClass* filter) {
        std::vector<API::UObject*> out;
        Call c(ksl(), L"SphereOverlapActors");
        static uint8_t types[2] = {1, 3};
        handmesh::TArr<uint8_t> ta{types, 2, 2};
        handmesh::TArr<API::UObject*> ia{nullptr, 0, 0};
        float r = 50;
        if (!(c.set(L"WorldContextObject", pawn) && c.set(L"SpherePos", at) && c.set(L"SphereRadius", r) && c.set(L"ObjectTypes", ta)
              && c.set(L"ActorClassFilter", filter) && c.set(L"ActorsToIgnore", ia) && c.run())) return out;
        handmesh::TArr<API::UObject*> res{nullptr, 0, 0};
        if (!c.get(L"OutActors", res) || res.data == nullptr) return out;
        API::TArray<API::UObject*> own{res.data, res.num, res.max};   // engine memory: freed by its destructor
        for (int i = 0; i < res.num; ++i) if (alive(res.data[i])) out.push_back(res.data[i]);
        return out;
    }

    void sweep(API::UObject* pawn, API::UObject* broom, V3 at, float gap, float stroke, float speed, V3 dir, bool click, double t) {
        int piles = 0, chips = 0, pushed = 0;
        // 2. trash piles
        if (auto* pc = cls(pile_cls_, L"BlueprintGeneratedClass /Game/objects/trashBitsPile.trashBitsPile_C"))
            for (auto* a : overlap(pawn, at, pc)) { Call b(a, L"broomed"); if (b.set(L"Location", at) && b.run()) ++piles; }
        // 3. chip piles -> a garbage clump with the pile's chipType
        auto* cc = cls(chip_cls_, L"BlueprintGeneratedClass /Game/objects/actorChipPile.actorChipPile_C");
        auto* gc = cls(clump_cls_, L"BlueprintGeneratedClass /Game/objects/prop_garbageClump.prop_garbageClump_C");
        if (cc != nullptr && gc != nullptr)
            for (auto* a : overlap(pawn, at, cc)) {
                V3 l; const uint8_t* ty = a->get_property_data<uint8_t>(L"chipType");
                if (!ret(a, L"K2_GetActorLocation", l) || ty == nullptr) continue;
                vpanel::Xf x{{0, 0, 0, 1}, {l.x, l.y, l.z + 25}, 0, {1.5f, 1.5f, 1.5f}, 0};
                Call s(gps(), L"BeginDeferredActorSpawnFromClass");
                uint8_t coll = 0; API::UObject* owner = nullptr; API::UObject* sp = nullptr;
                if (!(s.set(L"WorldContextObject", broom) && s.set(L"ActorClass", gc) && s.set(L"SpawnTransform", x) && s.set(L"CollisionHandlingOverride", coll)
                      && s.set(L"Owner", owner) && s.run() && s.get(L"ReturnValue", sp)) || !alive(sp)) continue;
                if (auto* d = sp->get_property_data<uint8_t>(L"chipType")) *d = *ty;
                Call f(gps(), L"FinishSpawningActor");
                f.set(L"Actor", sp); f.set(L"SpawnTransform", x); f.run();
                Call k(a, L"K2_DestroyActor"); k.run();
                ++chips;
            }
        // 4. loose things get a shove along the stroke (+ the player's velocity), the broom's own force
        const float* force = broom->get_property_data<float>(L"force");
        V3 pv{}; ret(pawn, L"GetVelocity", pv);
        const V3 vel = dir * (force ? *force : 500.f) + pv;
        for (auto* a : overlap(pawn, at, nullptr)) {
            if (a == broom) continue;
            API::UObject* root = nullptr;
            if (!ret(a, L"K2_GetRootComponent", root) || !alive(root)) continue;
            Call v(root, L"SetPhysicsLinearVelocity");
            bool add = true;
            if (v.ok() && v.set(L"NewVel", vel) && v.set(L"bAddToCurrent", add) && v.set(L"BoneName", API::FName(L"None")) && v.run()) ++pushed;
        }
        if (!st.s.log) return;
        if (t - log_t_ < 1000) { ++quiet_; return; }
        char b[400];
        snprintf(b, sizeof b, "broom: swept at %.0f,%.0f (%s): stroke %.0f cm at %.2f m/s, head %.0f cm above the floor; trash piles %d, chip piles %d, pushed %d (force %.0f) towards yaw %.0f deg (%s)%s",
                 at.x, at.y, click ? "trigger" : "motion", stroke, speed / 100.f, gap, piles, chips, pushed, force ? *force : 500.f,
                 std::atan2(dir.y, dir.x) * 57.2958f, click ? "head's face" : "stroke",
                 quiet_ ? (", " + std::to_string(quiet_) + " more sweeps since the last line").c_str() : "");
        log_t_ = t; quiet_ = 0;
        say(b);
    }
};

}  // namespace broomgame
