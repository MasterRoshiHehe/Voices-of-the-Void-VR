# View overlays on the eyes

Effects the game draws over the whole view (damage red, blackouts, flashes, blurs). In VR they used to sit on the
flat HUD square in front of you. Goal: draw them on your eyes instead. Made 2026-12-02 from dumps/ (game build on this PC).
Code: `src/votv_controls/view_overlay.hpp` (math), `view_overlay_game.hpp` (game side). Menu: VR settings > View overlays.

## Method

One see-through flat screen (WidgetComponent) locked to the head, 20 cm in front of the eyes, sized to fill the view.
It is a real object in the 3D scene, so both eyes see it in correct 3D on OpenXR and SteamVR alike. It is moved in
UEVR's eye-view callback of the same frame, so it doesn't trail behind head turns (log line says which path is used).
The game's own overlay keeps running but is drawn invisible on the flat HUD (3D HUD framework's `HudParts` for parts
of ui_UI). A second copy of the same game widget sits on the eye screen and gets the game copy's values every frame,
so it looks exactly like the game's own.

Comfort rules: every effect has on/off and strength; nothing fully black or fully white over the eyes without a
setting that can turn it down; the edges of the eye screen are past the headset's view (Width/Height settings).

Effects already done by the game as post-process (pp_sanity, pp_radNoise, pp_trifoEffect, pp_overlay hazard-suit visor,
scuba visor, cheat pp_red): these are drawn per eye by the engine already, nothing to do.

## List (checked = read in the game code)

| Overlay | Widget | Shown by | What it draws | Plan | State |
|---|---|---|---|---|---|
| Damage hit flash (from a side) | ui_damageIndicator dmg_right/left/up/down (inside ui_UI) | mainPlayer adds damage_<side> on a hit; fades 1/7.5 per s | Red edge on the hit side (mat_dmgInd) | Eye copy | Build 1 |
| Low-health edges | ui_damageIndicator dmg_tunnel | Always, alpha = 1 - health/100; 1 when dead | Red ring (mat_tunnel) | Eye copy | Build 1 |
| Heal flash | ui_damageIndicator dmg_heal | mainPlayer heal: damage_heal = 1 | Flash, fades 1/s | Eye copy | Build 1 |
| Flashbang / bright flash | ui_flashbang (viewport) | lightning strike, sky falling event, wisps (g/o/p), NewBlueprint4 | White (color_A/B) full view, fades over `time`, removes itself | Eye copy; strength cap (no full white by default) | Next |
| Blackout fade | ui_blackout (viewport) | eyer | Black, fade in, wait, fade out, removes itself | Eye copy; strength setting | Next |
| Black screen | blackScreen (viewport) | ~20 sites: sleep/beds (prop_biotoilet, insomniac), teleports (wellTp, skullzone, NewBlueprint18), puddle, vending, wisps, birch, disintegrate, tutorial spikes, locker looker | Black image; callers fade it | Eye copy; strength setting | Next |
| Cognitive censor | censScreen (viewport) | comp_cognitive | Image full view | Eye copy | Later |
| Bad sun glare | ui_badSun (viewport) | badSun | Glare canvas, traces to the sun | Read code first | Later |
| Blur (UFO, teleport chamber) | ui_blur (BackgroundBlur) | ufo_box, ufo_trifo, trigger_tpChamberSpawn | Blur | BackgroundBlur can't blur the world on a 3D screen: needs a different way (post-process) | Later |
| Blood loss blur | ui_bloodLossBlur (BackgroundBlur) | effect_bloodLoss | Blur, grows | Same as blur | Later |
| Vaccine / nausea blur | ui_ariralVaccine (BackgroundBlur) | effect_ariralVaccine, effect_nausea | Blur | Same as blur | Later |
| Rufus hide | umg_rufusHide (viewport) | rufus | Name only | Read code first | Later |
| Death screen / game over | ui_deathscreen (gamemode.redScreen), ui_gameoverScreen | mainGamemode | Menus with buttons | Stay flat (they are menus, clicked with the laser) | - |
| Camera view overlay | ui_vcamOverlay (widget component of RCM_cameraManager) | camera system | Already a 3D screen | Nothing | - |
| Test textures | ui_fullscreenTexture | test/ppFace, test/pptexture | Test assets | Nothing | - |

Viewport overlays that remove themselves (flashbang, blackout) call RemoveFromParent; a widget moved onto a 3D screen
would not leave it that way, so the eye version will be a copy fed from the original (as the damage one), not a move.
