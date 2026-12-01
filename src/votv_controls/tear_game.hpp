// VOTV VR: tearing open packets with both hands, game side (UEVR calls). Logic: tear.hpp.
//
// How the game opens them (dumps, 2026-11-30): prop_food_mre_C (subclasses prop_food_mrePoison_*/mreInfested_*)
// and prop_medkit_pack_C are prop_C with getActionOptions = [Use] (enum_interactionActions 4). Their
// actionOptionIndex(player, hit, action, lookAtComponent) with action Use runs spawn(): each content entry rolls its
// weight, is spawned (BeginDeferredActorSpawnFromClass + FinishSpawningActor) at the packet's transform plus a random
// point in a 9x10x3 cm box (they fall to the floor), then plays mreopen_Cue at the bounds' origin and K2_DestroyActor.
// VR: one hand carries the packet (the game's carry, grabbing_actor, hand pickup), the other hand grips it within
// tear_reach_cm. Pulling the hands tear_pull_cm further apart and holding it there tear_hold_ms makes the same
// actionOptionIndex(Use) call. While it resists, the packet stretches along the pull (SetWorldScale3D, restored
// before the tear) and both hands buzz harder. The game does not let go of a carried prop it destroys, so the hand
// drops it first (mainPlayer_C.dropGrabObject, as eat_game.hpp does).
#pragma once
#include <cmath>
#include <cstring>
#include <functional>
#include <string>

#include "grab_game.hpp"
#include "hand_mesh.hpp"
#include "tear.hpp"
#include "uevr/API.hpp"

namespace teargame {
using namespace uevr;
using grabgame::Call;
using grabgame::alive;
using V3 = handmesh::V3;

// Strain sounds from the game's own files (dumps/assets/asset_index.tsv), picked with tear_sound 1..5. Played on the
// packet while it is stretched, louder and higher with the stretch, restarted if it ends; the rip itself is the
// game's mreopen_Cue, which the packet's Use already plays.
inline const wchar_t* const kSounds[] = {
    nullptr,
    L"/Game/audio/effects/physics/scrape/scrape_bag.scrape_bag",               // 1 bag rubbing (plastic bag crinkle)
    L"/Game/audio/effects/physics/scrape/plastic_scrape.plastic_scrape",       // 2 plastic scraping
    L"/Game/audio/effects/physics/damage/damage_rubber_Cue.damage_rubber_Cue", // 3 rubber strain
    L"/Game/audio/effects/notepadCrumple.notepadCrumple",                      // 4 paper crumple
    L"/Game/audio/newsounds/effects/ductTapeTear_Cue.ductTapeTear_Cue",        // 5 duct tape pulled off
};
inline constexpr int kSoundCount = 6;

class TearGlue {
public:
    tear::Settings s;
    std::function<void(const std::string&)> event;

    // p: pad before the key mapper (the second hand's grip is taken out while it holds the packet). raw: physical.
    void tick(votv::PadState& p, uint16_t raw, double t, int use_side, bool blocked, handmesh::HandMeshes& hands) {
        if (alive(prev_) && t - prev_t0_ > kPreviewMs) stop_preview();   // menu preview: one short play only
        prev_now_ = t;
        const int off = use_side ? 0 : 1;
        const uint16_t off_bit = use_side ? votv::PAD_LSHOULDER : votv::PAD_RSHOULDER;
        API::UObject* pawn = s.on && !blocked ? API::get()->get_local_pawn(0) : nullptr;
        API::UObject* item = pawn ? obj(pawn, L"grabbing_actor") : nullptr;
        API::UObject* comp = pawn ? obj(pawn, L"grabbing_component") : nullptr;
        const bool ok = alive(item) && alive(comp) && tearable(item);
        if (!ok) item = comp = nullptr;
        if (comp != comp_) { restore(); comp_ = comp; }

        V3 a, b, fx, fy, fz;
        const bool have = ok && hands.palm_world(use_side, a, fx, fy, fz) && hands.palm_world(off, b, fx, fy, fz);
        const bool grip = (raw & off_bit) != 0;
        float near_d = 1e9f, d = 0;
        if (have) {
            V3 o, e; float r = 0;
            Call c(ksl(), L"GetComponentBounds");
            if (c.ok() && c.set(L"Component", comp) && c.run() && c.get(L"Origin", o) && c.get(L"BoxExtent", e) && c.get(L"SphereRadius", r))
                near_d = grab::box_dist({b.x, b.y, b.z}, {o.x, o.y, o.z}, {e.x, e.y, e.z});
            const V3 ab = b - a;
            d = std::sqrt(ab.dot(ab));
        }
        const tear::Out o = m_.step(t, have ? item : nullptr, grip, near_d <= s.reach_cm, d, s);
        if (o.event && s.log && event) {
            char m[300];
            snprintf(m, sizeof m, "tear: %s: %s (hands %.0f cm apart, %.0f cm at the start, pull %.0f cm for %.0f ms to tear; free palm %.0f cm from it)",
                     name(item).c_str(), o.event, d, m_.start_cm(), s.pull_cm, s.hold_ms, near_d);
            event(m);
        }
        if (o.hold) {
            p.buttons &= ~off_bit;   // this grip is holding the packet, not the game's grip layer
            float curl[5] = {0.85f, 0.85f, 0.85f, 0.85f, 0.7f};
            curl[0] = 0.7f;
            hands.set_override(off, true, curl);
            held_ = true;
            stretch(a, b, o.stretch);
            strain(o.stretch);
            if (s.haptic && o.stretch > 0.05f && t - buzz_t_ >= 90) { buzz_t_ = t; buzz(use_side, s.haptic_amp * o.stretch * 0.6f); buzz(off, s.haptic_amp * o.stretch * 0.6f); }
        } else if (held_) { held_ = false; hands.set_override(off, false, nullptr); restore(); quiet(); }
        if (o.tear) { held_ = false; hands.set_override(off, false, nullptr); restore(); quiet(); rip(pawn, item, comp, use_side, off, d); }
    }

    // Menu buttons: hear the picked stretch sound (at full stretch) or the game's rip sound, as a flat 2D sound.
    // scrape_bag and plastic_scrape are looping SoundWaves (bLooping in their .uasset), so a fire-and-forget
    // PlaySound2D never ended (user 2026-12-01). SpawnSound2D gives the AudioComponent: the previous preview is
    // stopped first and this one is stopped after kPreviewMs.
    void preview(bool rip_sound) {
        stop_preview();
        API::UObject* pawn = API::get()->get_local_pawn(0);
        API::UObject* snd = rip_sound ? API::get()->find_uobject<API::UObject>(L"SoundCue /Game/audio/effects/mreopen_Cue.mreopen_Cue") : sound(s.sound);
        if (gps_ == nullptr) gps_ = cdo(L"Class /Script/Engine.GameplayStatics");
        bool ok = false;
        if (pawn != nullptr && snd != nullptr && gps_ != nullptr) {
            Call c(gps_, L"SpawnSound2D");
            const float vol = rip_sound ? 1.f : s.sound_vol, pitch = rip_sound ? 1.f : 1.2f;
            const bool yes = true;
            ok = c.ok() && c.set(L"WorldContextObject", pawn) && c.set(L"Sound", snd) && c.set(L"VolumeMultiplier", vol) && c.set(L"PitchMultiplier", pitch)
                && c.set(L"bAutoDestroy", yes) && c.run() && c.get(L"ReturnValue", prev_) && prev_ != nullptr;
            prev_t0_ = prev_now_;
        }
        if (event) {
            char b[200];
            snprintf(b, sizeof b, "tear: menu preview of the %s sound%s: %s", rip_sound ? "rip" : "stretch", rip_sound ? "" : (" " + std::to_string(s.sound)).c_str(),
                     ok ? "played" : !rip_sound && s.sound <= 0 ? "stretch sound is off" : snd == nullptr ? "sound not found" : "SpawnSound2D call failed");
            event(b);
        }
    }

    void release(handmesh::HandMeshes& hands, int use_side) {
        if (held_) hands.set_override(use_side ? 0 : 1, false, nullptr);
        held_ = false; restore(); quiet(); stop_preview(); m_.reset();
    }

private:
    tear::Tearer m_;
    API::UObject* ksl_ = nullptr;
    API::UObject* comp_ = nullptr;   // carried component the scale belongs to
    bool held_ = false, scaled_ = false;
    V3 base_{1, 1, 1};               // its world scale before stretching
    double buzz_t_ = -1e9;
    static constexpr double kPreviewMs = 1500;   // menu preview length (looping sounds are cut here)
    API::UObject* prev_ = nullptr;               // AudioComponent of the menu preview
    double prev_t0_ = 0, prev_now_ = 0;
    void stop_preview() {
        if (alive(prev_)) { Call c(prev_, L"Stop"); c.run(); }
        prev_ = nullptr;
    }
    API::UObject* snd_[kSoundCount] = {};   // loaded sound per kSounds entry
    bool snd_tried_[kSoundCount] = {};
    API::UObject* audio_ = nullptr;         // AudioComponent playing the strain on the packet
    API::UObject* gps_ = nullptr;           // GameplayStatics default object

    API::UObject* cdo(const wchar_t* cls) { auto* c = API::get()->find_uobject<API::UClass>(cls); return c ? c->get_class_default_object() : nullptr; }
    // The game's sound asset: already loaded, else KismetSystemLibrary::LoadAsset_Blocking(soft reference to it).
    API::UObject* sound(int i) {
        if (i <= 0 || i >= kSoundCount) return nullptr;
        if (snd_[i] != nullptr || snd_tried_[i]) return alive(snd_[i]) ? snd_[i] : nullptr;
        snd_tried_[i] = true;
        const std::wstring path = kSounds[i];
        const std::wstring type = i == 3 || i == 5 ? L"SoundCue " : L"SoundWave ";
        snd_[i] = API::get()->find_uobject<API::UObject>(type + path);
        const char* how = "already loaded";
        if (snd_[i] == nullptr) {
            how = "loaded from the game files";
            struct SoftPath { API::FName name; uint8_t sub[16]; } sp{};   // FSoftObjectPath: FName + empty FString
            sp.name = API::FName(path);
            struct SoftPtr { uint8_t b[40]; } ref{};                      // TSoftObjectPtr (weak ptr, tag, path)
            Call c(ksl(), L"Conv_SoftObjPathToSoftObjRef");
            Call l(ksl(), L"LoadAsset_Blocking");
            if (c.ok() && l.ok() && c.set(L"SoftObjectPath", sp) && c.run() && c.get(L"ReturnValue", ref) && l.set(L"Asset", ref) && l.run())
                l.get(L"ReturnValue", snd_[i]);
            if (snd_[i] == nullptr) how = "NOT FOUND (no strain sound)";
        }
        if (s.log && event) { std::string p(path.begin(), path.end()); event("tear: strain sound " + std::to_string(i) + " " + p + ": " + how); }
        return snd_[i];
    }
    void strain(float k) {
        if (s.sound <= 0 || s.sound_vol <= 0 || !alive(comp_)) { quiet(); return; }
        if (!alive(audio_)) {
            audio_ = nullptr;
            if (k < 0.05f) return;
            API::UObject* snd = sound(s.sound);
            if (gps_ == nullptr) gps_ = cdo(L"Class /Script/Engine.GameplayStatics");
            if (snd == nullptr || gps_ == nullptr) return;
            Call c(gps_, L"SpawnSoundAttached");
            const bool yes = true; const float one = 1.f, vol = s.sound_vol * k;
            if (c.ok() && c.set(L"Sound", snd) && c.set(L"AttachToComponent", comp_) && c.set(L"bStopWhenAttachedToDestroyed", yes)
                && c.set(L"VolumeMultiplier", vol) && c.set(L"PitchMultiplier", one) && c.set(L"bAutoDestroy", yes) && c.run())
                c.get(L"ReturnValue", audio_);
            return;
        }
        { Call v(audio_, L"SetVolumeMultiplier"); const float x = s.sound_vol * k; if (v.ok() && v.set(L"NewVolumeMultiplier", x)) v.run(); }
        { Call p(audio_, L"SetPitchMultiplier"); const float x = 0.85f + 0.35f * k; if (p.ok() && p.set(L"NewPitchMultiplier", x)) p.run(); }
        bool playing = true;
        { Call q(audio_, L"IsPlaying"); if (q.ok() && q.run()) q.get(L"ReturnValue", playing); }
        if (!playing && k >= 0.05f) { Call r(audio_, L"Play"); const float st = 0.f; if (r.ok() && r.set(L"StartTime", st)) r.run(); }
    }
    void quiet() {
        if (alive(audio_)) { Call c(audio_, L"Stop"); c.run(); }
        audio_ = nullptr;
    }

    static API::UObject* obj(API::UObject* o, const wchar_t* n) { auto** q = o->get_property_data<API::UObject*>(n); return q ? *q : nullptr; }
    static std::string name(API::UObject* o) {
        if (!alive(o)) return "?";
        std::wstring w = o->get_fname()->to_string();
        return std::string(w.begin(), w.end());
    }
    API::UObject* ksl() {
        if (ksl_ == nullptr) {
            auto* cls = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.KismetSystemLibrary");
            if (cls != nullptr) ksl_ = cls->get_class_default_object();
        }
        return ksl_;
    }
    bool tearable(API::UObject* a) const {
        for (API::UStruct* c = a->get_class(); c != nullptr; c = c->get_super()) {
            std::wstring w = c->get_fname()->to_string();
            if (grab::in_list(s.items, std::string(w.begin(), w.end()))) return true;
        }
        return false;
    }
    static bool vec(API::UObject* c, const wchar_t* fn, V3& v) { Call k(c, fn); return k.ok() && k.run() && k.get(L"ReturnValue", v); }
    // Longer along the component axis closest to the line between the hands, a bit thinner across it.
    void stretch(V3 a, V3 b, float k) {
        if (!alive(comp_)) return;
        if (!scaled_) { if (!vec(comp_, L"GetComponentScale", base_)) return; scaled_ = true; }
        V3 ab = b - a; const float l = std::sqrt(ab.dot(ab));
        if (l < 1.f) return;
        ab = ab * (1.f / l);
        V3 ax[3];
        if (!vec(comp_, L"GetForwardVector", ax[0]) || !vec(comp_, L"GetRightVector", ax[1]) || !vec(comp_, L"GetUpVector", ax[2])) return;
        int best = 0; float bd = -1;
        for (int i = 0; i < 3; ++i) { const float q = std::fabs(ax[i].dot(ab)); if (q > bd) { bd = q; best = i; } }
        const float g = s.stretch * k;
        float f[3] = {1 - g * 0.3f, 1 - g * 0.3f, 1 - g * 0.3f};
        f[best] = 1 + g;
        set_scale({base_.x * f[0], base_.y * f[1], base_.z * f[2]});
    }
    void set_scale(V3 v) { Call c(comp_, L"SetWorldScale3D"); if (c.ok() && c.set(L"NewScale", v)) c.run(); }
    void restore() { if (scaled_ && alive(comp_)) set_scale(base_); scaled_ = false; }
    void buzz(int side, float amp) {
        auto src = side ? API::VR::get_right_joystick_source() : API::VR::get_left_joystick_source();
        API::get()->param()->vr->trigger_haptic_vibration(0.f, 0.1f, 120.f, amp, src);
    }
    void rip(API::UObject* pawn, API::UObject* item, API::UObject* comp, int use_side, int off, float d) {
        const std::string nm = name(item);
        Call dg(pawn, L"dropGrabObject");   // the game keeps a destroyed carry; let go first
        const bool dropped = dg.run();
        Call c(item, L"actionOptionIndex");
        const uint8_t use = 4;   // enum_interactionActions::Use
        bool ok = c.ok() && c.set(L"player", pawn) && c.set(L"action", use) && c.set(L"lookAtComponent", comp);   // hit: zeroed
        ok = ok && c.run();
        if (s.haptic) { buzz(use_side, s.haptic_amp); buzz(off, s.haptic_amp); }
        if (s.log && event) {
            char b[300];
            snprintf(b, sizeof b, "tear: %s ripped at %.0f cm apart; hand let go %s; the game's Use (open) call %s",
                     nm.c_str(), d, dropped ? "first" : "FAILED (dropGrabObject not found)", ok ? "ran" : "was not found");
            event(b);
        }
    }
};

}  // namespace teargame
