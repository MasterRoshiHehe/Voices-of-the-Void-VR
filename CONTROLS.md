# Controls

Stage B: motion controllers (user decision 2026-11-26/27): aim and pick up with the right hand,
controller buttons mapped to the game's actions, physical keyboard kept for the in-game computers.
Laser pointer for menus comes later. Status of this file: **proposal, waiting for the user's OK**
(2026-11-27). Nothing below is built yet.

## 1. What the game actually has (read 2026-11-27, game exe SHA-256 5e690d8f…f6cc)

Sources, read only:

- `%LOCALAPPDATA%\VotV\Saved\Config\WindowsNoEditor\Input.ini`: 80 action mappings, rewritten by
  the game at every start (mtime matched the 00:44 run) from its own `keybinds.sav` (compressed,
  not decoded). So the in-game keybind menu is the source of truth, not hand edits to Input.ini.
- The pak's `[/Script/Engine.InputSettings]` block (found uncompressed at offset ~169.8 MB of
  `VotV-WindowsNoEditor.pak`; only read, nothing copied into the repo).

Findings that decide the design:

1. **No gamepad support at all.** Zero `Gamepad_*` action mappings in either file, and **no axis
   mappings**: the pak only has `AxisConfig` dead zones. Movement is four digital actions
   (`Forward`/`back`/`Left`/`Right` = W/S/A/D); mouse look is presumably raw `MouseX/MouseY` axis
   events in the player Blueprint (not yet checked in the Blueprint). So UEVR's built-in
   "controllers emulate an Xbox pad" does nothing useful here; it can at most nudge Slate/UMG menu
   focus (to neutralise).
2. **One key, many meanings by context.** E is `use`, `Up`, `atv_use`, `radar_zoomIn`; W/A/S/D drive
   on foot, on the ATV, and on the radar/coordinates computers; Escape is `Pause` and `dismount`;
   LeftShift is `Run`, `containerPut`, `atv_turbo`, `coord_quickScan`, `radar_resetView`; LeftAlt is
   `activateEquipment`, `Alt`, `atv_honk`, `coord_switchTarget`. The game picks the meaning by
   context, so sending the *key* reproduces every context for free.
3. UEVR 1.05 API gives us both controllers' poses, sticks, buttons (`on_xinput_get_state`,
   `get_joystick_axis`, `is_action_active`) and haptics, from Lua or a C++ plugin
   (`tools\UEVR\1.05\UEVR\include\uevr\API.h`).

4. **Checked in the player Blueprint** (2026-11-27, game-internals thread, pak read; details in
   `docs/GAME-INTERNALS.md` §8): mouse look is axis events `mouseX`/`mouseY` (bound in code) that
   call `AddControllerYawInput`/`AddControllerPitchInput`, plus `MouseWheelAxis`. `mainPlayer_C`
   handles these actions (pressed/released events): `drop`, `offhand`, `spawnmenu`, `alt`,
   `throwPath`, `run`, `dismount`, `cheatmenu`, `rotate`, `crouch`, `jump`, `inventory`, `noclip`,
   `forward`, `back`, `left`, `right`, `use`, `zoom`, `hotbar_1..9`, `superscreenshot`,
   `flashlight`, `quicksave`, `undo`, `ragdoll`, `scrollUp`, `scrollDown`, `debugtp`, `lockObject`,
   `backupsave`, `activateEquipment`, `fire`, `highlightNearby`, and raw keys `LeftMouseButton`,
   `AnyKey`, `Escape`. Observable success flags on the pawn: `input_use`, `input_E`, `input_fire`,
   `input_LMB`, `input_rotate`, `input_drop`, `input_crouch`, `input_scrollUp/Down`; held object
   `grabbing_actor`; look target `lookAtActor`. **Aim ray:** every look/use/pick-up/carry ray comes
   from `mainPlayer_C:arm` (camera manager location + forward); redirecting that one function to the
   right hand is the recommended hand-aim route (GAME-INTERNALS.md §3).

### Action inventory (current bindings)

| Context | Action (binding) |
|---|---|
| On foot | `Forward` W, `back` S, `Left` A, `Right` D, `Run` LShift, `Crouch` LCtrl, `Jump` Space, `Up` E / `Down` Q (ladder/fly, to confirm), `ragdoll` C, `noclip` V (debug) |
| Hands/objects | `use` E (pick up / grab / use; hold E = carry slabs, radial menu if enabled), `fire` LMB (throw while grabbing, use held item on keypads/keyholes, attack), `rotate` RMB (+mouse, while grabbing), `lockObject` MMB (fix in place), `Drop` R (press vs hold differ: place/hold vs to inventory, swapped by a setting; hold R + RMB + wheel = precise placement), `offhand` T, `activateEquipment` LAlt, `containerPut` LShift, `scrollUp/Down` wheel, `throwPath` unbound (shows throw arc) |
| Items/HUD | `hotbar_1..10` 1-0, `inventory` Tab, `flashlight` F, `highlightNearby` G, `Zoom` X |
| ATV | `atv_forward/back/left/right` WASD, `atv_brake` Space, `atv_turbo` LShift, `atv_lights` F, `atv_honk` LAlt, `atv_use` E, `atv_viewSteering` LCtrl, `atv_zoom` X, `atv_fall` C, `dismount` Esc |
| Computers (keyboard stays) | `coord_*` WASD/Enter/LShift/LAlt/1-3, `radar_*` WASD/Q/E/Enter/LShift, `Commit` Enter, `NewRow` unbound, `Undo` Z |
| System | `Pause` Esc, `quicksave` F5, `backupsave` F6, `LockMouse` F1, `spawnmenu` Q, `cheatmenu` Num0, `debugtp` Num., `superscreenshot`/`demosnow` unbound |

"To confirm" = semantics from play knowledge, to be checked in a capability run (see §4).

Semantics source (2026-11-27, links from the user): wiki.gg `Guides/Settings` (stub, edited
2026-11-25) and `Gamemodes/Tutorial` (marked WIP / possibly outdated, edited 2026-11-22). They
disagree on press vs hold R; T, G and containers aren't described. Timing-relevant settings: "E/R
Hold initial delay" 0.0 s and "E/R Hold delay" 0.2 s (so button passthrough must keep real press
length), "Release E instead of LMB for use interactions" (default on). Consequences for §2: grip = E
is the natural grab; trigger = LMB is throw/use; B must pass R's hold length through unchanged.
Default FOV 110 and "Panel FOV" 65 exist as settings (relevant to UEVR's FOV handling).

## 2. Proposed layout (Quest 3 Touch, right-handed)

Each button sends the **key currently bound** to the named action (read from Input.ini at start),
so every context (on foot, ATV) behaves as on the keyboard and a rebind in the game menu follows.

| Controller | Sends (action) | Notes |
|---|---|---|
| Right hand pose | aim | Game aim follows the right controller (UEVR `VR_AimMethod=2`); grabs and pick-ups go where the hand points |
| Right trigger | LMB (`fire`) | throw while grabbing, use held item on keypads/keyholes; held while held |
| Right grip | E (`use`; ATV `atv_use`) | grab / pick up / interact; hold = carry |
| A | Space (`Jump`; ATV brake) | |
| B | R (`Drop`) | press and hold keep their different meanings (place vs to inventory) |
| Right stick left/right | smooth turn, up to 120°/s (`ctl_turn_speed`) | user hates snap turn (2026-11-27); snap stays an option (`ctl_snap_turn=1`) |
| Right stick up/down | mouse wheel (`scrollUp/Down`) | whatever the wheel does in game |
| Right stick click | F (`flashlight`; ATV lights) | |
| Left stick | W/A/S/D (move; ATV drive) | digital (the game has no analog walk) |
| Left stick click | LShift (`Run`, also `containerPut`; ATV turbo) | held while clicked-and-moving (latched until the stick returns to centre) |
| Left trigger | LAlt (`activateEquipment`; ATV honk) | |
| X | LCtrl (`Crouch`; ATV steering view) | |
| Y | Tab (`inventory`) | |
| Menu button tap | Esc (`Pause`, `dismount`) | |
| Menu button hold 1 s | recentre view (mod) | Menu is ours from the dump: nothing else on it |
| **Left grip held = second layer** | | sends nothing on its own |
| Left grip + right stick | RMB + mouse movement (`rotate`) | rotate the held object; snap turn and scroll pause meanwhile |
| Left grip + A | MMB (`lockObject`) | |
| Left grip + B | T (`offhand`) | |
| Left grip + X | G (`highlightNearby`) | |
| Left grip + Y | X (`Zoom`; ATV zoom) | held while held |
| Left grip + right stick click | **mark** (debug, mod; nothing sent to the game) | see "Marks" below; the stick click must come while the grip is held (click first, then grip = flashlight only) |

Left on the keyboard for now: hotbar 1-0 (wheel cycles if the game does), quicksave F5, `ragdoll`
C, `Down`/`spawnmenu` Q, `noclip`, debug keys, and all computer screens.

Defaults (live settings): haptics off; left-handed swap available; stick-to-WASD threshold 0.5;
second-layer and recentre hold times live; both stick clicks together are avoided (UEVR's own
menu shortcut).

## 3. Integration route (proposed, unproven)

- **Read** controllers in UEVR Lua (`on_xinput_get_state`), then zero the state handed back to
  the game so the emulated pad can't move menu focus.
- **Send** keys into the engine, not the OS: call the player controller's `InputKey` (press/release)
  and `InputAxis` (MouseX/MouseY/MouseWheel deltas) with keyboard/mouse keys. No window focus
  needed, no stray keys to other apps. Fallback if the game ignores those: Win32 `SendInput` from a
  UEVR C++ plugin (needs the game window focused).
- Release everything on pause, focus loss, tracking loss, level load and the UEVR menu opening;
  a held button must be released and pressed again before it acts in a new context.
- **Aim:** `VR_AimMethod=2` (right controller). Known risks to test: (a) movement direction may
  follow the right hand instead of the head, because WASD moves along the control rotation;
  (b) the game's screen-centre crosshair and the item-selection marker won't sit where the hand
  points (ties into the open marker issue in STATUS.md) and will need a hit-point marker later.

## 4. First experiments after approval (one change per build)

1. Capability run: Lua logs the binding map, the player controller and pawn classes, and whether
   `InputKey(E)` from Lua makes the game do `use` (observed result, not just "sent").
2. Aim-only build: `VR_AimMethod=2`, nothing else; check pick-up follows the hand and which way
   WASD walks. Both runtimes.
3. Buttons build: the table above.

## 5. 6DoF hands: research and proposed ladder (2026-11-27)

User asked (2026-11-27 00:11) for research on keybinding and 6DoF controls. Sources: the game's
own grab code (`docs/GAME-INTERNALS.md` §3-4, pak read, not yet live), UEVR docs
([adding 6DoF](https://docs.uevr.io/usage/adding_6dof.html),
[UObjectHook Lua](https://docs.uevr.io/plugins/lua/types/UObjectHook.html),
[MotionControllerState](https://docs.uevr.io/plugins/lua/types/MotionControllerState.html)), and
other UEVR games (Subnautica 2's jbusfield 6DoF profile, [Road to VR 2026-06-19](https://roadtovr.com/subnautica-2-vr-mod-vr-controller-support/); method not confirmed). No existing
VOTV motion-controls profile was found.

**What the game gives us.** Grabbing is not an attach: E picks a target with the `arm()` ray, then a
`PhysicsHandleComponent` (`grabHandle`) pulls the object every tick to `arm(grabLen).end` with
rotation `grabTargetRotation` (`grabLen` 50-150 cm, wheel ±10). Heavy objects use constraints toward
the same point. Tools in hand are actors attached to the `weapon` mesh. So nearly all of "real hand
interaction" reduces to two inputs the game already reads: **where `arm()` says the ray/hand is**,
and **the carry rotation**. That is far cheaper than writing our own physics grab, and keeps the
game's own mass, collisions and drop/throw logic.

**UEVR tools.** UObjectHook can attach any component of the pawn to a controller (hand 0/1, offsets
saved with "Save State"; Lua: `UObjectHook.get_or_add_motion_controller_state(obj)` then
`set_hand`, `set_location_offset`, `set_rotation_offset`, `set_permanant`). "Permanent" stops UEVR
resetting the transform after rendering (needed when game logic reads it); risky on anything that
moves the player. Persistence across respawn/new objects isn't documented: test.

Proposed ladder, one rung per build, each with its own check; the user picks how far to go:

| Rung | What the player feels | How | Observable check |
|---|---|---|---|
| 1. Point with the hand | look-at, pick-up target and carried object follow where the right hand points (from the head) | `VR_AimMethod=2` only | `lookAtActor` changes when only the hand moves; held object follows the hand direction |
| 2. Ray from the hand | same, but the ray starts at the hand (no head parallax) | override `arm()` out params with the hand pose (UE4SS post-hook) and set `VR_AimMethod=0` | `arm.start` equals the hand position in a trace log |
| 3. Object in the hand | carried prop sits at the hand and turns with the wrist (no RMB needed) | in `arm()` for the carry call, `end` = hand + short offset; `grabTargetRotation` = hand rotation × the rotation at pick-up | prop centre within a few cm of the hand; wrist twist turns it; walls still block it (physics handle) |
| 4. Tools in the hand | flashlight, held tools and the arms mesh follow the hand | UObjectHook attach of `weapon` (and `light_R`), hide `arms`/`arms_off` | eye snapshot shows the item at the controller |
| 5. Physical throw | let go while swinging to throw | on release, set the dropped prop's velocity from the hand's last ~100 ms (Lua) | prop speed ≈ hand speed |
| 6. Near grab, off hand | grab what the hand touches; left hand holds the offhand item | sphere overlap at the hand instead of a ray; left-hand `arm()`/`weapon_off` | grab without pointing works; no grab through walls |

### Using the player character's own hands (user asked 2026-11-27 00:11)

Read from the pak (2026-11-27; reports in `F:\Moddings\VOTV\dumps\reports_fparms.txt`, outside the repo):

- First-person arms = `arms` / `arms_off` on the pawn, mesh `FP_arms` with skeleton `FP_arms_Skeleton`.
  Bones per side: `shoulder`, `upperarm`, `forearm`, `hand`, `weapon` (item socket), plus
  `IK_hand` and `armPole` helper bones. **No finger bones**, so the hands keep one fixed pose; no
  finger curl from grip/trigger is possible without new art.
- Its anim Blueprint `FP_arms_Skeleton_AnimBlueprint_C` is only a montage slot to output (no IK
  node). The arms just play per-tool montages (crowbar, shovel, mop, fire extinguisher, digital map,
  metal detector, rake, ritual knife, suitcase, sponge). So the game does no arm IK we could steer;
  we'd pose the bones ourselves.
- Third-person body: `playermodel` / `mesh_playerVisible` (owner-no-see, used for shadows/ragdoll);
  skeleton not read yet.

Options, cheapest first:

| Option | Looks like | How | Cost / risk |
|---|---|---|---|
| H1. Rigid arms on the hand | the game's arm+hand mesh moves with the controller; forearm follows rigidly | UObjectHook attach `arms` to the right controller (and `arms_off` left), offset so `hand` sits at the grip | Cheap (profile only). Forearm can poke out at odd wrist angles; tool montages still play on top |
| H2. Hand-only look | only the hand/glove is shown at the controller | H1 plus hide/shrink `upperarm`/`shoulder` (bone scale via a poseable copy) or a near clip | Medium; avoids the floating forearm |
| H3. Two-bone IK arms | shoulder fixed near the camera, hand at the controller, elbow bends naturally | spawn a `PoseableMeshComponent` with `FP_arms`, copy the montage pose each tick, then set `upperarm`/`forearm`/`hand` from our own two-bone IK in Lua (`armPole` bone gives the elbow direction) | Most immersive; per-tick Lua cost, needs UE4SS/UEVR side by side; montages for tool swings would need blending |
| H4. Full body | the third-person body follows head and hands | IK on `playermodel`, hide its head | Large; not recommended now |

Recommendation: H1 at rung 4 (tools in the hand already uses the same attachment), then H3 if the
user wants elbows. Unknowns to check live: whether the arms are visible at all while carrying
plain props (the montages suggest arms show only with tools), and the arms' FOV/scale under UEVR.

Not planned unless asked: finger tracking (hide the arms instead), physical levers and
buttons (the game's buttons are E-use; pointing + grip already works), haptics (off by default).

Button mapping stays as §2 at every rung; only `rotate` (RMB) and the mouse wheel become optional
once rung 3 works. Rungs 2-6 need UE4SS next to UEVR in the same process (not yet run together) and
a live check that a UE4SS post-hook can rewrite `arm()`'s out params; fallback is a C++ UEVR plugin.

## Marks (debug bookmarks, added 2026-11-27, mark thread)

Port of the Sims 4 project's marks (VR-MOD-HANDOFF.md §12.3): one button drops a screenshot plus a
state file, so the player only says what they saw and the agent finds the moment.

- **Button:** hold **left grip** (the second layer), then **click the right stick**. Mirrored with
  `ctl_left_handed=1` (right grip + left stick click). Keyboard: **F8** (free in the game's Input.ini,
  2026-11-27), only while the game window has focus. At most one mark per second (`mark_min_interval_ms`).
  The chord is read from UEVR's own actions (`Grip`, `JoystickClick`), so it works however the controls
  plugin treats XInput; the controls plugin maps layer + right stick click to `mark`, which has no key,
  so the game receives nothing (no flashlight toggle in the screenshot).
- **Output:** `<repo>\marks\<yyyy-MM-dd_HH-mm-ss_mmm>\` (gitignored): `mark.json` (time, trigger,
  runtime, world, pawn, view location/rotation, the game's `lookAtActor` and `grabbing_actor`, a
  Visibility line trace from the view and one from the camera-manager actor (= the hand when
  `votv_hand_aim.lua` is on) with hit actor/component/bone/distance, HMD and both controllers' grip and
  aim poses in UEVR standing space, key UEVR settings, screenshot result), `mirror.jpg` (the game's
  desktop window via PrintWindow: UEVR's flat mirror), and on SteamVR runs `eye*` files from
  `openvr_mirror_capture snap 1` (both eyes). OpenXR via VD has no compositor mirror, so there it is the
  desktop view only. UEVR log line: `[votv-mark] Mark: saved <dir> | local <time> | <trigger> | world ... | look_at ... | gaze ...`.
- **Note (optional):** `scripts\marks.ps1 -Note "text"` adds `note.txt` to the newest mark (or `-Mark <id>`).
  Test mailbox: a file `votv_mark_request.txt` in the UEVR profile folder requests a mark; its text is the note.
- **Run summary:** `check-run.ps1` lists the run's marks above the VERDICT line and writes
  `<run>\marks.txt` and `<run>\mark_log_context.txt` (UEVR log 7 s before to 3 s after each mark).
- **Feedback:** one short pulse (60 ms) on the stick-click hand when the mark is saved, two pulses when it
  failed (folder not created, two captures still writing, or the screenshot failed/came back black).
  **Haptics exception (user 2026-11-27):** vibration is allowed for mark confirmation only; every game
  action stays haptics-off. Switch: `mark_haptic=0`. No visual confirmation (UEVR 1.05 has no overlay API
  for plugins outside its own menu; no game HUD message route found yet).
- **Install:** built with `scripts\build-marks.ps1`; `run-vr.ps1` installs it on every VR run by default
  (so also `Test-Controls.bat` and `Play-VOTV-VR.bat`), `-NoMarks` to leave it out; removed after the run.
  Settings: `profile\VotV-Win64-Shipping\scripts\votv_marks.txt` (live).

## Prompts

The game's prompts name keyboard keys ("E", "LMB"). With this layout the prompts stay true per
action but name the wrong device; a controller cheat sheet (or prompt edit through the game's
data) is a later item.

## 6. Built so far (2026-11-27, not yet confirmed in the headset)

- Buttons as in section 2 (`votv_controls.dll`), smooth turn on the right stick (snap optional).
- Aim: UEVR aim method Head (view and HUD on the head); the game's look/use/grab ray comes from the right hand via a
  pre-hook on `GameplayStatics.GetPlayerCameraManager` (`votv_hand_aim.lua`, `hand_gpcm_hook`).
- Hands: copies of the game's arms mesh on both controllers (`votv_hands.lua`, `hands_show`, `hands_x/y/z`).
- Flashlight: `light_R` and the game's flashlight model in the left hand, model visible only while on (`flash_*`).
- Not working yet: the flat-projection selection marker may still be offset (section 1 open issue); menus use the
  menu thread's pointer.

## 7. Button map for the next test (2026-11-27, `Play-VOTV-VR.bat`)

| Control | Does | Notes |
|---|---|---|
| Right hand pointing | aims: highlight, pick up, use, gravity gun | HUD and view stay on the head |
| Right trigger | left mouse: throw / use held item | menus: click (pointer) |
| Right grip | E: grab, pick up, use; hold = carry | |
| Either grip with the palm on a loose object / palm aimed at a far one | pick it up with that hand / Alyx pull to that hand (`grab_either_hand`) | the left grip stays the layer when its palm has nothing; only one object at a time (the game has one carry) |
| Other grip on the object you hold | hold it with both hands; let go with the first hand = swap hands (`grab_two_hand`) | while the left hand holds, the right grip does nothing (the game's E would drop it) |
| A | jump (ATV: brake) | |
| B | R: drop (tap and hold differ) | |
| Right stick left/right | smooth turn | |
| Right stick up/down | mouse wheel (hold distance) | menus: scroll |
| Left grip at the left hip | draw / put back the flashlight (body holster, `flash_holster=1`) | stays in the hand after letting go |
| Stick click of the hand holding the flashlight (L3 left / R3 right) | flashlight on/off (tap), beam mode (hold) | user 2026-11-29 18:36; L3 only with the left stick centred (clicked while walking = run); layer + R3 stays mark; triggers keep their normal actions |
| Left stick | walk (W/A/S/D) | |
| Left stick click | run (latched until the stick centres) | |
| Left trigger | Alt: use equipment | |
| X | crouch | |
| Y | inventory | |
| Menu button | tap = Esc (pause / get off ATV), hold 1 s = recentre | |
| Hold left grip + right stick | rotate the held object | turning pauses |
| Hold left grip + A / B / X / Y | lock object / offhand / highlight nearby / zoom | |
| Hold left grip + right stick click | **mark** (screenshot + state into `marks\`, short buzz) | F8 on the keyboard does the same |

Keyboard stays for hotbar 1-0, quicksave and the in-game computers. Live switches in
`scripts/votv_controls.txt`: `hand_gpcm_hook=0` (head aim), `hands_show=0`, `flash_on=0`, `ctl_left_handed=1`.

## In-headset settings menu (2026-11-29, feature/vr-settings-menu)

- **Open:** hold the **left grip** and press **B** (user 2026-11-29 18:32; layer + B was offhand). Plain B stays drop. **Back:** B or Y (closes on the first page). **Right stick** up/down picks a row,
  left/right changes the value (holds repeat), **A** presses. **Laser** from the right hand: hover selects,
  **trigger** clicks arrows, switches, links and Close. While open the menu owns the right stick, A, B, Y and the right
  trigger; the left stick still walks. Left-handed (`ctl_left_handed=1`): the left stick/trigger/hand instead.
- **Panel:** an in-world quad (ProceduralMeshComponent) with a dynamic `Widget3DPassThrough` material whose `SlateUI`
  texture is a 1024x820 canvas render target, the way the game's own in-world screens work (`objects/panelBase`:
  WidgetComponent + `Widget3DPassThrough_noFIlt`). UEVR 1.05 plugins can't add OpenXR quad layers and UEVR's framework
  texture only shows with UEVR's menu open, so a scene object is the route that works on OpenXR and SteamVR alike.
  Placed at open from the head pose (yaw only): `vrmenu_dist` 75 cm ahead, `vrmenu_down` 8 cm low, `vrmenu_right`,
  `vrmenu_width` 62 cm, `vrmenu_tilt`; world-fixed after that (never follows the head).
- **Rows:** `src/votv_controls/settings_rows.hpp` (one line per setting; pages max 11 rows + Back; a tip on every row).
  Pages: hand placement, hand rotation, hand poses (open/buttons, pointing, flashlight grip per finger), menu
  placement, game HUD + pause menu (UEVR `UI_Distance`, `UI_Size`, `UI_X_Offset`, `UI_Y_Offset`, `UI_FollowView`),
  flashlight, finger touch, marks (`votv_marks.txt`), turning and moving, buttons and triggers, developer, reset.
- **Values:** live. The plugin merges `scripts\votv_controls.txt` (shipped, overwritten each run) with
  `%APPDATA%\UnrealVRMod\VotV-Win64-Shipping\votv_controls_user.txt` (the menu's values; win; survive runs), one line per
  key, and sends that to the Lua scripts at once. `uevr.<key>` rows set UEVR mod values (applied once per run when
  gameplay starts, and on change); `marks.<key>` rows are written into the deployed `scripts\votv_marks.txt`.
  Saved a second after the last change. run-vr.ps1 copies the user file into `logs\<run>\`.
- **Adopting the user's values as defaults:** take `logs\<run>\votv_controls_user.txt` (only the changed keys) into
  `profile\VotV-Win64-Shipping\scripts\votv_controls.txt`, or use Developer > Save as defaults file
  (`votv_controls_defaults.txt` in the profile, also copied to the run logs: every current value).
- Logic tested offline: `settings_menu_test` (build-controls.ps1 runs it). The engine side (`menu_panel.hpp`) is untested
  in the headset.
