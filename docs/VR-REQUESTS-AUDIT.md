# VR requests audit (2026-12-03)

Every VR request from the user's own chat messages (2026-11-26 to 2026-12-03 01:01 UTC), project memory and docs/STATE.md, checked against the code in `F:\Moddings\VOTV\Claude`, the deployed files and the latest run log. Haunt-only items are left out (they have their own audit).

**How it was checked**
- Code: `src/votv_controls` (all 31 `*_game.hpp` modules are included in `votv_controls.cpp`), `src/votv_pointer`, `profile/.../scripts/*.lua`.
- Build/deploy: `build\votv_controls\votv_controls.dll` = 449c717327cb (01:00, newest). Deployed in UEVR plugins = 8b192f3480b8 (climb + heavy fix). `votv_pointer.dll` deployed = 7f4f812d5d8b (Dec 1); built = 4b366f509bb7 (pause fix). The r2modman loader (`Local-VotV_VR`, dev_repo = this folder) copies build plugins + scripts at every Start modded, so both newer DLLs go live on the next start. All 14 profile Lua/txt scripts are identical to the deployed copies.
- Menu: `docs/MENU-PATHS.md` (generated 01:00). Every built feature below has a page unless noted.
- Logs: `%APPDATA%\UnrealVRMod\VotV-Win64-Shipping\votv_controls_trace.txt` (last run, ended 2026-12-03 ~00:50 UTC, 29,040 lines, before the 01:59 fixes) and `votv_pointer_trace.txt`.
- User's menu values (`votv_controls_user.txt`) don't switch any feature off, except `tear_sound=0` (stretch sound off) and `ctl_stick_flashlight=0` (trigger toggles the light, see row 10).

**Status key:** WORKS = user confirmed it, or the last run logs it doing the job. CODE-ONLY = built and deployed, never exercised in a logged run. PARTIAL = part of the request is missing (says what). MISSING = not built. FALSE = reported done but the code or log contradicts it. IN FIX = one of the seven running fix threads owns it.

## Results

| # | Request (user's words, date) | Status | Evidence | Gap |
|---|---|---|---|---|
| 1 | Main menu: flat, "static in front of me", laser/cursor from the controller (11-27) | WORKS | User 11-27 15:54: "main menu now works as intended in vr" | none |
| 2 | Warning screen before the menu usable in VR (11-27) | MISSING | UEVR loads 15 s after the window; the warning (ui_disclaimer_C) is before it; pointer only has a test note | still headset-off or mouse |
| 3 | "Pause menu: no cursor" (12-03) / steady in the world (11-30) | IN FIX | Pointer fix built (4b366f), not yet deployed (loads on next Start) | thread "Fix missing cursor on pause menu" |
| 4 | Pause/escape on left menu button (11-29) | WORKS | Log: 13x "down Escape (pause <- menu_tap)" | none |
| 5 | Main-menu-only placement + separate cursor X/Y offsets (11-30) | CODE-ONLY | Rows Game HUD and pause menu > Main menu screen > ...; ptr_*_cursor_x/y | not tested |
| 6 | Debug menu on left grip + B, in game and main menu; every comfort value; autosave (11-29, 12-01) | WORKS (game) / CODE-ONLY (main menu) | Log: 25 "menu: open", 33 "menu: saved"; flat main-menu menu has no log line | main-menu version untested |
| 7 | Smooth turning by default, snap optional (11-27) | WORKS | ctl_snap_turn default 0; 3,427 "smooth turn" lines | none |
| 8 | Hand aims (highlight, pickup) from the right hand, HUD stays on head (11-27) | WORKS | Superseded by hand pickup/pull; game look ray locked per hand | none |
| 9 | Hands: PolyOne mesh, fingers (grip 3 fingers, trigger index, face buttons thumb), thumbs 12% smaller, XY left / AB right, defaults set (11-27 to 11-29) | WORKS | Hands in every run; 637 "hands: thumb" lines; defaults in votv_controls.txt | none |
| 10 | Flashlight on/off by stick click on the hand holding it (11-29) | PARTIAL | ctl_stick_flashlight default 0: the holding hand's trigger toggles instead; user's file also 0 | not what was asked; confirm with user which they want now |
| 11 | Hand skin from the player model, no seams (11-29, TODO c) | PARTIAL | hands_mat=1 skin + UV remap built; seams never re-checked | seams still open per TODO c |
| 12 | "VR hands don't receive light from the flashlight" (11-29) | MISSING | votv_hands.lua quotes the ask; STATUS.md still lists it open; no code lights the hand mesh | not built |
| 13 | Steam/Index full finger tracking "built in from the start" (11-27) | MISSING | No skeletal-input code (research doc only, option C) | not built |
| 14 | Flashlight held in the hand with a matching pose, placement menu, glow, lit lens, self-glare (11-29) | CODE-ONLY | Flashlight > Held flashlight (7 rows), Light, glow and glare; lit lens find was failing (perf fix) | lit lens: Lua lookup gives up after 3 tries, so the lens may stay unlit |
| 15 | Flashlight holster on the body, draw/stow, smaller zone (11-29, 12-01) | WORKS | Log: 33 "flashlight: left grip ... at the holster"; flash_holster_r 15 | none |
| 16 | Hand holding a tool is unavailable for grabbing (12-01) | WORKS | Log: 19 "busy hand: left hand holds the flashlight" | none |
| 17 | Flashlight beam mode by holding the on/off button (12-02) | WORKS | Log: 4 "flashlight mode: button held ... mode X -> Y" | none |
| 18 | Every holster = a hotbar slot now, own storage later (plan 4A, 11-30) | MISSING | bag.hpp `enum Item { kNothing, kBag }; // later: hotbar slots` | only the bag and flashlight have body slots |
| 19 | Shoulder stash: item over either shoulder goes into the backpack (11-30) | WORKS | Log: 13 "stash: hand over the right shoulder ... letting go puts it in the backpack" | none |
| 20 | Inventory = black trash bag on a body slot, screen over its opening, laser from the other hand, slot menu, stash closes inventory, no dim background (12-01, 12-02) | WORKS (open/close) / PARTIAL | Log: "inventory screen goes over the bag", "put the bag back"; world-screen laser hits on the panel | user 12-02 19:52 "couldn't move the cursor" in the inventory: no later confirmation; bag slot placement has x/y/z only, no tilt/turn/roll ("the usual" six) |
| 21 | Drone: select items in its inventory (11-30); "error no interface" (12-03) | IN FIX | drone_game.hpp in build 449c71 (not deployed yet); no STATE.md row | thread "Fix drone no interface error" |
| 22 | Containers usable with a laser (11-29) | PARTIAL | Inventory/containers use votv_pointer or the world panel; same open cursor report as row 20 | see row 20 |
| 23 | Keypad pressed by the index fingertip only, one press per push, no grip-press (11-29, 12-01) | CODE-ONLY | Log: 17 "touch: keypads in level"; no press lines in this run; fix 12-01 untested | needs a keypad test |
| 24 | Debug squares toggle, default off (11-30) | WORKS | debug_squares=0 default, Developer > Debug squares | none |
| 25 | Mark tool: one button, screenshot + log, vibration (11-27) | PARTIAL | Works only via Play-VOTV-VR.bat (memory: marks plugin not loaded by r2modman Start) | no marks when launched the normal way |
| 26 | Mirrored head turn at computers, chairs, "global fix" (11-29, 11-30) | CODE-ONLY | Log: "computer view on (activeInterface + isLookAt)" once; no user confirmation | needs user check at right computer + chair |
| 27 | Typing hands over the in-game keyboard when controllers are put down, 10-finger layout, measured keyboards, per-keyboard placement, saved user values (11-29, 11-30) | CODE-ONLY | Log: "typing on (controllers still)" / "typing off" once; user values in user file | numpad fix 12-01 untested |
| 28 | Terminals: map all, controller keys per terminal in the menu, A = Enter at coordinates computer (12-01) | CODE-ONLY | Log: "terminal: Main computer", "terminal controls: Main computer: a=Enter b=BackSpace"; coords computer never entered | needs coords-panel test |
| 29 | Power on the middle computer by its button; use it with the laser (12-03) | IN FIX | No power-button code yet | thread "Use middle computer with laser and power button" |
| 30 | Claude app on an in-game screen, click and type into it (12-02) | CODE-ONLY | Log: 3 "claude screen: click on the picture ... front claude.exe" (build 2 sends clicks); no typing evidence | user hasn't confirmed typing |
| 31 | Pick up with the hand + grab pose per object; suitcase by its handle, wheels down (11-29) | PARTIAL | grab_handles only lists the suitcase; grab_hand_pose auto (size curl / fist); "dynamically locating the edge of a mesh" (12-01) not built | per-object grab spots/poses for other items missing |
| 32 | Alyx pull: palm aim, game highlight, flick, catch; no "jedi" far use (11-29, 11-30) | WORKS | Log: 78 "grab: pull", "pull -> catch (arrived, grip to catch)" | none |
| 33 | "Pick up" always = hand pickup AND pull, for every grabbable (rule 12-01) | PARTIAL | Piles: both paths logged. Notes (notes_pickup), lids, heavy props: hand only, no pull path | pull missing on lids/heavy/notes |
| 34 | Held items stick to the hand (no float), placement per hand with the usual six, main hand mirrors (12-01, 12-02) | CODE-ONLY | Log: 288 "grab: exact follow"; rows Held object > Left/Right hand placement | per-item auto-fit for "hundreds of items" (12-02) not built |
| 35 | Catch thrown items / juggle (12-02) | CODE-ONLY | Log: "catch on", 3 "pull -> catch"; no throw-and-catch line | untested |
| 36 | One item in each hand, two-hand hold, swap, pull with the free hand, stack on a tray (11-30, 12-01) | IN FIX | Log: 35 "grab: two hands -> ... only"; 197 grab2 idle/pass lines, never a second carry; user 12-03 "still can't hold one item in each hand" | thread "Carry one item in each hand" |
| 37 | Heavy objects: grip = E drag, corner = Shift+E lift (12-02) | IN FIX | Log: 12 "look target prop_container_sbox_C: heavy (the game's drag)", 8 "dropped"; user 12-03 "can't move large objects at all"; fix 8b192f deployed, untested | thread "Fix moving large objects" |
| 38 | Scrap box / wheeled trash cart: handles, either or both hands, hands stuck to handles (12-02) | IN FIX | Same as row 37 | thread "Fix the wheeled trash cart" |
| 39 | Drive box lid by hand; grip elsewhere picks the box up (12-02) | WORKS (lid off) / CODE-ONLY (lid back on) | Log: 16 "lid taken off into this hand" | putting the lid back never logged |
| 40 | Chairs: "sit and grab ... I need to be able to pick them up" (12-02) | MISSING | No chair/seat code in grab_*; log only shows hands colliding with prop_seat | not built |
| 41 | Crates etc.: move and open with different actions (multi-action) (11-30) | CODE-ONLY | Object actions page (hand_use_lock); no log line for a hold-grip action list | untested; fingertip-poke question still open |
| 42 | Round hold-E action menu at the hand (plan 3B, 11-30) | FALSE | radial.hpp exists but is only used by groundwork_test.cpp, not included in the DLL | not in game |
| 43 | Tool gestures (plan 12, undecided) | MISSING | gestures.hpp only in groundwork_test.cpp | waiting on user decision |
| 44 | Climbing: real VR climbing, game's climb at the top (12-02) | IN FIX | Log: 112 "something to pick up at the palm, not climbing", 57 "not a ledge top"; fix 8b192f deployed, untested | thread "Fix VR climbing not working" |
| 45 | Climbing: setting for VR vs vanilla climbing; costs balanced from vanilla, one hand costs more than two; no spiderman, hold with one hand (12-02 19:31) | PARTIAL | climb_on off = vanilla only; "Ledges and tops" default; uses only the game's mantle cost (energy > 15, 0.5) | no hanging/pulling energy cost, no one-hand vs two-hand cost |
| 46 | Push swing doors open by hand, no remote opening (11-30, 12-01) | WORKS | Log: 202 "doors: right hand touched ... fridgeDoor", shoves | none |
| 47 | Fridge door: grab the handle with grip+trigger, stays shut, normal weight (12-03) | IN FIX | Log: fridge door touched/shoved, "skipped (a swing door)" by pickup | thread "Make fridge door open and close naturally" |
| 48 | Sliding doors: touch the red handle + grip, only there (11-30, 12-01) | WORKS | Log: 56 "grip on the handle ... the game is sliding it open", 26 "not opened" off the handle | none |
| 49 | Light switches by touch, any hand part, pushed items (12-01) | WORKS | User confirmed v2; log: 10 "pressed light switch ... the game toggled it" | none |
| 50 | Red garage button reacts like the switches (12-02) | CODE-ONLY | v3 fix (box extent) in DLL; no buttons_C press in the log | needs garage test |
| 51 | Note text on the paper itself, near you, front only, upright; reading menu off for 1-page notes (11-30, 12-01) | WORKS | User confirmed build 6; log: 109 "notes: drew" | page flipping for multi-page notes (12-01 "what if a note is multipaged?") not built; menu kept instead |
| 52 | Broom: real sweeping motion, realistic hold, placement with the usual six, flip, no floor sounds, trash pushed the way it faces, hand settings mirrored (12-01) | CODE-ONLY | Broom page (37 rows); no "broom" log lines in this run | v3 untested; world-sound mute hook marked "unproven" |
| 53 | Trash piles: hand pickup and Alyx pull (12-01) | WORKS | Hand confirmed 12-02; log: 52 "palm aims at actorChipPile (pull)", 42 "the game's E on it" | none |
| 54 | Eating by bringing food to the mouth (11-30) | CODE-ONLY | Eating page; no eat log lines | untested |
| 55 | Tear packets with both hands; stretch sound choices with stoppable previews; mouth pull not clashing with shoulder slot (11-30, 12-01) | CODE-ONLY | Tearing packets page; no tear log lines; user's tear_sound=0 | user rejected all sounds; current choices never confirmed |
| 56 | ATV: mount, start (handbrake), hands on handlebars that follow; hands not stuck after, not mirrored while driving (11-30 to 12-02) | CODE-ONLY | votv_atv.lua deployed; ATV page; no ATV ride in this run | 12-02 fix untested |
| 57 | ATV refuel by tipping the gas can (11-30, TODO e) | MISSING | No pour/gas can code | not built |
| 58 | Crowbar pry mini-game in live VR (11-30, 12-02) | MISSING | Research only (docs/CROWBAR-PRY.md), waiting for user picks | not built |
| 59 | Item weight (maybe) (11-30) | MISSING | Research only, user said maybe | parked |
| 60 | No always-on HUD; highlight boxes in the world, not HUD (11-30, 12-02) | PARTIAL | Log: flat parts hidden (lookat bounds, fps, compass, stats, damage); look card at the object | builds 1-10 never headset-confirmed |
| 61 | Mini games / other game screens in the world, usable with the laser (12-02) | CODE-ONLY | Builds 9-10 (minigame, any screen at looked-at point); no "mini game" panel opened in this run | user 12-02 17:06 "still doesn't do what I told you" not yet re-tested |
| 62 | Wrist watch: time, Day N + weekday (12-02, 12-03) | CODE-ONLY | watch_game.hpp reads weekDay + time.Z; log "watch: hidden (game watch not worn)" | the 12-02 ask was "when hovering over the watch": shown always while worn; hover behaviour not checked |
| 63 | Compass as a real item / on the hand (12-02) | CODE-ONLY | Log "compass: hidden (game compass not worn)" | untested |
| 64 | Hints near objects / on the wrist (plan 14C, later) | MISSING | No hint code | parked (later) |
| 65 | Damage red and effects on the eyes (12-02) | CODE-ONLY | Log: overlays placed, damage indicator hidden; no hit in this run | flashbang/blackout not built (planned) |
| 66 | Hand and head collision with everything that has collision; punch/shove mannequins (12-01) | WORKS | User confirmed walls + shove; log: 900 collision lines, 54 "head out of the wall" | none |
| 67 | Walls stop held objects too (plan 13) | CODE-ONLY | coll_props_block, held items follow via physics handle | untested |
| 68 | Player body offset forward/back etc., "even further forward" (11-30, 12-01) | CODE-ONLY | body_x=11 in user file; range -100..200; user 12-01 04:25 "doesn't do anything", fix after never confirmed | needs user check |
| 69 | Real crouch plus button crouch (plan 11C) | PARTIAL | X = LeftControl only; no head-height crouch | real crouch missing |
| 70 | Hip/holster follows body (plan 10) | WORKS | flash_holster_follow/settle; holster draws logged | none |
| 71 | Sleep view: head turns freely, no hands (12-01) | CODE-ONLY | No sleep in this run | untested |
| 72 | Ragdoll: no falling through the floor (11-30) | CODE-ONLY | hand_ragdoll_head default 1; thread still review_ready | never confirmed |
| 73 | Performance: no periodic hitch (12-01) | CODE-ONLY | Lua fix (lit lens 3 tries); no [votv-perf] check since | read [votv-perf] lines after next run |
| 74 | Cheats: max hunger, max energy, recharge flashlight (12-01, 12-02) | WORKS | Log: 5 "cheat: max hunger", 4 "max energy", 5 "recharge flashlight, battery -> 100" | none |
| 75 | Windowed, always maximized (12-02) | CODE-ONLY | Game window page; no window log in this run | user check alt-tab |
| 76 | UE4SS/r2modman mods with VR via Start modded, no re-import (12-02) | WORKS | Loader log 2026-12-03 00:55: "dev: 18 files taken", "UEVR loaded" | VR loader has no VR menu page (MOD MENU RULE) |
| 77 | Play both OpenXR and SteamVR (11-26) | PARTIAL | Loader runtime=openxr only; SteamVR .bat exists but no SteamVR run since 11-27 | no SteamVR test of current features |
| 78 | Credit every third-party asset in README (11-29) | not checked | Not a VR behaviour | - |

## Counts

77 requests: WORKS 20 · CODE-ONLY 25 · PARTIAL 10 · MISSING 10 · FALSE 1 · IN FIX 8 · split 3 (rows 6, 20, 39: works in part, rest untested or partial). Row 78 not counted.

## Top gaps by user impact (not in a fix thread)

1. **Climbing costs and modes (row 45):** user asked for vanilla/VR toggle wording, energy cost balanced from vanilla, one hand costing more. Only the game's mantle cost is used. Give to the climbing fix thread or a follow-up.
2. **Inventory cursor (row 20/22):** user 12-02 19:52 could not move the cursor in the inventory; no fix or later confirmation found. Bag slot placement lacks tilt/turn/roll.
3. **"Pick up" = both paths (row 33):** lids, heavy objects and notes have no Alyx pull path, against the user's rule.
4. **Chairs pick-up (row 40):** asked 12-02, nothing built.
5. **Hotbar holsters (row 18, plan 4A "now"):** only bag + flashlight slots exist.
6. **Round action menu (row 42):** plan 3B "now", code exists only in a test, not in the DLL.
7. **Flashlight button (row 10):** user asked stick click on the holding hand; default is trigger. Ask which they want.
8. **Marks under r2modman (row 25):** marks only via the .bat, now that the user launches from r2modman.
9. **Hands lit by the flashlight (row 12)** and skin seams (row 11).
10. **Per-object grab spots/poses (row 31)** and real crouch (row 69).

Docs drift: docs/STATE.md has no rows for drone, eating, tearing, swing doors, notes, typing base, flashlight immersion, marks; the climbing row is out of date (memory says so).
