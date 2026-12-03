// VOTV VR: drive box lids taken off and put back by hand, game side (UEVR calls). Logic: lid.hpp.
//
// How the game does it (dumps/blueprints/objects/prop_box.txt, prop_boxCap.txt, 2026-12-02):
// - Drive box = prop_box_C (gamemode.allDriveBoxes). Its Use (actionOptionIndex action 4) on a closed box runs
//   ubergraph 0F01 -> 0636: spawns prop_boxCap_C (BeginDeferredActorSpawnFromClass, level = box.level, then
//   FinishSpawningActor) at the player, sets box.name = drivebox_sb, opened = true, noOverlap = true, init(),
//   upd("use no open"), PlaySound2D(tick1, 0.5, 0.7), then mainPlayer."Add Object To Free Hotbar Slot"(lid), which
//   puts it in the inventory and destroys the actor.
// - Lid back on: playerUsedOn with the lid held -> putLidOn(lid): opened = false, name = drivebox_s, level = lid.level,
//   init(), tick1 sound, upd, lid K2_DestroyActor. Returns false if the box is not open or it is not a prop_boxCap_C.
// VR: a grip press with the palm on a closed box's top (lid.hpp zone) does the open steps above except the hotbar:
// the lid is spawned at the palm instead, the grip is kept from everything for that one tick, and on the next tick
// hand pickup sees a fresh press with the new lid preferred (GrabGlue::prefer), so it lands in that hand (also the
// free hand while the other carries the box). A grip elsewhere on the box picks the box up as before.
// Let go of a held lid with its centre near an open box's top: that box's own putLidOn(lid).
#pragma once
#include <cmath>
#include <string>

#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "lid.hpp"
#include "uevr/API.hpp"

namespace lidgame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using V3 = handmesh::V3;

class LidGlue {
public:
    lid::Settings s;
    std::function<void(const std::string&)> event;

    // Before hand pickup. Returns raw with a grip that took a lid off kept out for this tick (p too).
    uint16_t pre(votv::PadState& p, uint16_t raw, double t, bool blocked, handmesh::HandMeshes& hands, grabgame::GrabGlue& grab) {
        const uint16_t bits[2] = {votv::PAD_LSHOULDER, votv::PAD_RSHOULDER};
        for (int sd = 0; sd < 2; ++sd) {
            const bool g = (raw & bits[sd]) != 0, pressed = g && !was_[sd];
            was_[sd] = g;
            if (!pressed || !s.on || blocked || grab.hand_engaged(sd)) continue;
            API::UObject* pawn = API::get()->get_local_pawn(0);
            V3 palm, fx, fy, fz;
            if (pawn == nullptr || !hands.palm_world(sd, palm, fx, fy, fz)) continue;
            float d = 0;
            API::UObject* box = nearest(pawn, palm, false, s.reach_cm, d);
            if (box == nullptr) {
                if (s.log && event && miss_box_ != nullptr) {
                    char b[260];
                    snprintf(b, sizeof b, "lid: %s grip near closed %s but outside its lid area (palm %.0f cm from the top centre; lid reach %.0f cm, depth %.0f cm)",
                             sd ? "right" : "left", name(miss_box_).c_str(), miss_d_, s.reach_cm, s.band_cm);
                    event(b);
                }
                continue;
            }
            API::UObject* cap = take_off(pawn, box, palm);
            if (s.log && event) {
                char b[260];
                snprintf(b, sizeof b, "lid: %s grip %.0f cm from the top of %s (closed): %s", sd ? "right" : "left", d, name(box).c_str(),
                         cap ? "lid taken off into this hand (game's open steps, no hotbar)" : "could NOT spawn the lid, box left closed");
                event(b);
            }
            if (cap == nullptr) continue;
            grab.prefer = cap; prefer_t_ = t;
            quiet_box_ = box; quiet_cap_ = cap; quiet_t_ = t; quiet_held_ = false;
            raw &= ~bits[sd]; p.buttons &= ~bits[sd];
            was_[sd] = false;   // next tick is a fresh press for hand pickup too
        }
        return raw;
    }

    // After hand pickup: a lid that just left the hands goes back on an open box it was let go over.
    void post(double t, handmesh::HandMeshes&, grabgame::GrabGlue& grab) {
        if (grab.prefer && t - prefer_t_ > 500) grab.prefer = nullptr;
        API::UObject* pawn = API::get()->get_local_pawn(0);
        API::UObject* now[2] = {nullptr, nullptr};
        if (pawn != nullptr && s.on) {
            API::UObject* ga = objf(pawn, L"grabbing_actor");
            if (is_cap(ga)) now[0] = ga;
            API::UObject* pt = grab.pull_target();
            if (is_cap(pt) && pt != ga) now[1] = pt;
        }
        for (API::UObject* was : held_) {
            if (was == nullptr || was == now[0] || was == now[1] || !alive(was) || pawn == nullptr) continue;
            V3 o; if (!ret(was, L"K2_GetActorLocation", o)) continue;
            {   // its bounds centre (the mesh pivot may sit off the lid)
                Call c(ksl(), L"GetActorBounds");
                bool only = false; V3 e{};
                if (c.ok() && c.set(L"Actor", was) && c.set(L"bOnlyCollidingComponents", only) && c.run()) c.get(L"Origin", o), c.get(L"BoxExtent", e);
            }
            float d = 0;
            API::UObject* box = nearest(pawn, o, true, s.put_cm, d);
            if (box == nullptr) {
                if (s.log && event) event("lid: " + name(was) + " let go, no open drive box top within " + std::to_string((int)s.put_cm) + " cm");
                continue;
            }
            Call c(box, L"putLidOn");
            bool ok = c.ok() && c.set(L"Object", was) && c.run();
            bool r = false; if (ok) c.get(L"return", r);
            if (s.log && event) {
                char b[220];
                snprintf(b, sizeof b, "lid: %s let go %.0f cm from the top of open %s: game's putLidOn %s", name(was).c_str(), d, name(box).c_str(),
                         !ok ? "not found" : r ? "put it back on" : "refused");
                event(b);
            }
        }
        held_[0] = now[0]; held_[1] = now[1];
        // the box's overlap back on once its lid is out of the hands (or never got there within 2 s)
        if (quiet_box_ != nullptr) {
            const bool held = quiet_cap_ != nullptr && (quiet_cap_ == now[0] || quiet_cap_ == now[1]);
            if (held) quiet_held_ = true;
            if (!held && (quiet_held_ || !alive(quiet_cap_) || t - quiet_t_ > 2000)) {
                const bool ok = overlap_events(quiet_box_, true);
                if (s.log && event) event("lid: " + name(quiet_box_) + " overlap back on (" + (ok ? "done" : "FAILED") + "): its lid " + (alive(quiet_cap_) ? "left the hands" : "is gone"));
                quiet_box_ = quiet_cap_ = nullptr;
            }
        }
    }

private:
    bool was_[2] = {false, false};
    double prefer_t_ = 0;
    API::UObject* held_[2] = {nullptr, nullptr};
    API::UObject* miss_box_ = nullptr;    // nearest box whose lid area the last search just missed (for the log)
    float miss_d_ = 1e9f;
    API::UObject* quiet_box_ = nullptr;   // box whose overlap is off while its lid is in the hand (see take_off)
    API::UObject* quiet_cap_ = nullptr;
    double quiet_t_ = 0;
    bool quiet_held_ = false;
    static bool overlap_events(API::UObject* box, bool on) {
        Call c(objf(box, L"overlap"), L"SetGenerateOverlapEvents");
        return c.ok() && c.set(L"bInGenerateOverlapEvents", on) && c.run();
    }
    API::UObject* ksl_ = nullptr;
    API::UObject* gps_ = nullptr;
    API::UClass* cap_cls_ = nullptr;

    API::UObject* cdo(const wchar_t* c) { auto* k = API::get()->find_uobject<API::UClass>(c); return k ? k->get_class_default_object() : nullptr; }
    API::UObject* ksl() { if (!ksl_) ksl_ = cdo(L"Class /Script/Engine.KismetSystemLibrary"); return ksl_; }
    API::UObject* gps() { if (!gps_) gps_ = cdo(L"Class /Script/Engine.GameplayStatics"); return gps_; }
    API::UClass* cap_cls() {
        if (!cap_cls_) cap_cls_ = API::get()->find_uobject<API::UClass>(L"BlueprintGeneratedClass /Game/objects/prop_boxCap.prop_boxCap_C");
        return cap_cls_;
    }
    // Property by name, case-insensitive like UE's FName (UEVR compares exact text; "level"/"name" exist as
    // "Level"/"Name" in the engine's name table, see switch_game.hpp prop()).
    template <class T> static T* field(API::UObject* o, const wchar_t* n) {
        if (!alive(o)) return nullptr;
        if (auto* pp = o->get_property_data<T>(n)) return pp;
        for (API::UStruct* c = o->get_class(); c != nullptr; c = c->get_super())
            for (API::FField* f = c->get_child_properties(); f != nullptr; f = f->get_next()) {
                auto* fn = f->get_fname();
                if (fn != nullptr && _wcsicmp(fn->to_string().c_str(), n) == 0) return (T*)((uint8_t*)o + ((API::FProperty*)f)->get_offset());
            }
        return nullptr;
    }
    static API::UObject* objf(API::UObject* o, const wchar_t* n) { auto** p = field<API::UObject*>(o, n); return p ? *p : nullptr; }
    static bool flag(API::UObject* o, const wchar_t* n) { auto* p = field<uint8_t>(o, n); return p && (*p & 1); }   // BP bools: whole byte
    static void set_flag(API::UObject* o, const wchar_t* n, bool v) { if (auto* p = field<uint8_t>(o, n)) *p = v ? 1 : 0; }
    bool is_cap(API::UObject* a) { return alive(a) && cap_cls() && a->is_a(cap_cls()); }
    template <class T> static bool ret(API::UObject* o, const wchar_t* fn, T& v) { Call c(o, fn); return c.ok() && c.run() && c.get(L"ReturnValue", v); }
    static std::string name(API::UObject* o) {
        if (!alive(o)) return "?";
        std::wstring w = o->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }

    // Nearest drive box (gamemode.allDriveBoxes) whose top zone holds p; open: wanted opened state.
    API::UObject* nearest(API::UObject* pawn, V3 p, bool open, float reach, float& best) {
        best = 1e9f;
        API::UObject* gm = objf(pawn, L"gamemode");
        auto* arr = alive(gm) ? field<handmesh::TArr<API::UObject*>>(gm, L"allDriveBoxes") : nullptr;
        if (arr == nullptr) return nullptr;
        API::UObject* out = nullptr;
        miss_box_ = nullptr; miss_d_ = 1e9f;
        for (int i = 0; i < arr->num; ++i) {
            API::UObject* b = arr->data[i];
            if (!alive(b) || flag(b, L"opened") != open) continue;
            API::UObject* ov = objf(b, L"overlap");
            V3 c, f, r, u, e;
            if (!alive(ov) || !ret(ov, L"K2_GetComponentLocation", c)) continue;
            const V3 dd = p - c;
            if (dd.dot(dd) > 80.f * 80.f) continue;
            if (!ret(ov, L"GetForwardVector", f) || !ret(ov, L"GetRightVector", r) || !ret(ov, L"GetUpVector", u) || !ret(ov, L"GetScaledBoxExtent", e)) continue;
            float d = 0;
            if (lid::in_zone({p.x, p.y, p.z}, {c.x, c.y, c.z}, {f.x, f.y, f.z}, {r.x, r.y, r.z}, {u.x, u.y, u.z}, {e.x, e.y, e.z}, reach, s.band_cm, &d)) { if (d < best) { best = d; out = b; } }
            else if (d < miss_d_ && d < 60.f) { miss_d_ = d; miss_box_ = b; }
        }
        return out;
    }

    // The game's open (prop_box ubergraph 0F01 + 0636) without the hotbar step; the lid spawns at the palm.
    API::UObject* take_off(API::UObject* pawn, API::UObject* box, V3 palm) {
        if (cap_cls() == nullptr || gps() == nullptr) return nullptr;
        // prop_box ReceiveActorBeginOverlap (0FE8 -> 062C -> 05AF: ac = OtherActor, RetriggerableDelay 0 -> 013C ->
        // 03C3) calls putLidOn(ac) for any actor touching its overlap box: a lid spawned at the palm over the box was
        // put straight back next tick (test run 2026-12-03 01:41: 15 grips, box "closed" every time, no lid in hand).
        // The game never sees it, its lid goes to the hotbar. Off until the lid leaves the hand (post()).
        if (!overlap_events(box, false)) return nullptr;
        struct Xf { float rot[4] = {0, 0, 0, 1}; float loc[4] = {0, 0, 0, 0}; float scale[4] = {1, 1, 1, 0}; } xf;   // FTransform
        { Call g(box, L"GetTransform"); if (g.ok() && g.run()) g.get(L"ReturnValue", xf); }
        xf.loc[0] = palm.x; xf.loc[1] = palm.y; xf.loc[2] = palm.z;
        Call sp(gps(), L"BeginDeferredActorSpawnFromClass");
        const uint8_t always = 1;   // ESpawnActorCollisionHandlingMethod::AlwaysSpawn (the hand overlaps the box)
        API::UObject* owner = nullptr; API::UObject* cap = nullptr;
        if (!(sp.set(L"WorldContextObject", box) && sp.set(L"ActorClass", cap_cls()) && sp.set(L"SpawnTransform", xf) && sp.set(L"CollisionHandlingOverride", always)
              && sp.set(L"Owner", owner) && sp.run() && sp.get(L"ReturnValue", cap)) || !alive(cap)) { overlap_events(box, true); return nullptr; }
        if (auto* lv = field<int32_t>(cap, L"level")) if (auto* bl = field<int32_t>(box, L"level")) *lv = *bl;
        { Call f(gps(), L"FinishSpawningActor"); f.set(L"Actor", cap); f.set(L"SpawnTransform", xf); f.run(); }
        if (auto* n = field<API::FName>(box, L"name")) *n = API::FName(L"drivebox_sb");
        set_flag(box, L"opened", true);
        set_flag(box, L"noOverlap", true);
        { Call i(box, L"init"); i.run(); }
        { Call u(box, L"upd"); u.run(); }   // NewParam: empty (the game passes a debug label)
        if (auto* snd = API::get()->find_uobject<API::UObject>(L"SoundWave /Game/audio/effects/tick1.tick1")) {
            Call ps(gps(), L"PlaySound2D");
            const float vol = 0.5f, pitch = 0.7f; const bool ui = true;
            if (ps.set(L"WorldContextObject", box) && ps.set(L"Sound", snd) && ps.set(L"VolumeMultiplier", vol) && ps.set(L"PitchMultiplier", pitch) && ps.set(L"bIsUISound", ui)) ps.run();
        }
        return cap;
    }
};

}  // namespace lidgame
