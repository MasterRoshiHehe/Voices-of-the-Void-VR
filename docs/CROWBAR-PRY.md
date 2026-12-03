# Crowbar pry mini-game: how the game does it + VR plan

Research 2026-12-02 from `dumps/blueprints` (CL-18319896). No code yet.

## 1. Game side

### Classes
| Class | File | Role |
|---|---|---|
| `prop_crowbar_C : prop_C` | `objects/prop_crowbar.txt` | Held crowbar. `lives` byte (3 = straight, 2/1 = bent meshes `bentCrowbars_stage1/2`). `velocityStuck` (thr 800). |
| `pryingCrowbar_C : Actor` | `objects/misc/pryingCrowbar.txt` | The mini-game. Placed as hidden **ChildActorComponents** on every pryable object; one per pry spot. Becomes the crowbar stuck in the object. |
| `ui_pryingCrowbar_C` | `umg/ui_pryingCrowbar.txt` | Progress bar (`update(alpha, strain)`: width = alpha, colour green->red by strain), projected at `audio_strain2`. Gamemode widget, shown by visibility only (3D HUD build 10 already moves it to a world panel). |
| `AnimBP_bendingCrowbar_C` | `meshes/crowbarplunger/` | Bends bones `shaft_000..005` by `angle`. |

### What can be pried (parent must answer `isPryable` = true, and call `crowbarOpen(pryingCrowbar)` on success)
- `prop_pryablePlank_C` (+`_edgesOnly`): 4 pry spots. Open = unfreeze (`setPropProps(false...)`), spin 150 deg/s, damaged sound.
- `door_pryable_C : door_C`: 2 spots at 125 cm. Open = `addDamage(100)` (breaks the door).
- `prop_wallAttachable_pryable_C` children: `prop_pryableBanister(_XS.._XL)`, `prop_pryableHoleyPillar`, `prop_signExit`, `prop_signNoSmoke`, `prop_signUnauthPers`, `prop_baseroomsign`, `prop_torchHolder`. Open = `comp_wallAttachable.unstick(true)`, spin, sound.
- (`prop_plankLockLocker_C` is a plain plank; destroying it unblocks a locker.)

### Flow
1. **Start (RMB with crowbar in main hand)**: `mainPlayer` -> `prop_crowbar.playerHandUse_RMB` -> `activatePrying(player, hitResult.Location)`:
   takes `player.lookAtActor`'s child `pryingCrowbar_C`s (hidden ones only, visible = "This object is being used"), sorts by distance to the hit point, calls `begin(player)` on each until one works. All fail -> hint "Crowbar error: cannot pry open from this position". Success -> held crowbar destroyed.
2. **`begin`** fails if: not `active`; parent not `isPryable`; sphere trace (r 1) **camera -> collisionCheck_B** blocked (line of sight); traces A<->B blocked. Else: `sk_pivot` moved to `getPosition(hit)` (closest point on segment point_A..point_B, or nearest end if `onlyEdges`), `currentLives = held.lives`, destroys held crowbar, shows itself, `stick_Cue`, `alpha=0`, spawns the bending skeletal crowbar (`createSkeletalMesh`, attached to `sk_pivot`, rel (35,0,0) pitch -90).
3. **Grab the stuck crowbar (LMB = "fire")**: `mainPlayer` LMB press -> `playerUsedOn` on the looked-at actor -> binds `input_LMB` (-> `releaseLMB`) and `input_mouseXY` (-> `mouseXY`), shows the bar, `addMouseInputBlocker(crowbarPrying)` (camera frozen).
4. **Pry (hold LMB, move the mouse)**, per `mouseXY(m)` event (= `GetInputAxisValue(mouseX/mouseY)` every player tick):
   - `alpha += dt / resistance * |m|`  (resistance 1.5)
   - `snapStress += |m| * dt * strainSensitivity` (3)
   - stress < 1 and alpha >= 1 -> `end(pryOpen=true)`; else `updPivot()` (sk_pivot pitch -> lerp(0, requiredAngle -60, alpha^3)/1.5, bend = same/8), alternating `metalStrain_Cue` sounds.
   - Direction of the mouse does not matter, only speed.
5. **Tick** (on while alpha > 0, dt clamped 1/120..1/24 s): `alpha -= dt*0.2` (retract), `snapStress -= dt*1` (relax); stress >= 0.75 -> sparks + hint "The strain is too high!"; stress >= 1 -> `snap()`.
6. **Release LMB** -> `releaseLMB(false)`: bar hidden, blocker removed, delegates unbound. Crowbar stays stuck; alpha retracts.
7. **Take back**: hold-E action list = only **Take** (enum 7) -> `actionOptionIndex` -> `end(false,false,false)`: new `prop_crowbar` put in a free hotbar slot. Note: `lives` is not copied, so a bent crowbar comes back straight (same on success).
8. **Success** `end(true)`: new crowbar spawned at the bent mesh, flung (angular -500), parent root spun the other way, parent `crowbarOpen(self)`.
9. **Snap** `snap()`: `lives-1`. >0: bent crowbar (lives set) spawned and flung, `metalStrain-02` + `impact_metal_Cue`. 0: gibs `crowbargib_0/1` spawned, crowbar gone. Then `end(destroyed=true)`.

Balance: holding stress steady needs `|m| <= 1/3` per tick, which gives alpha only +0.022/s; the stress budget (1.0) buys alpha +0.22 at any speed. So the game rewards bursts of fast motion, then pauses to let stress fall below 0.75, repeated.

### Why it does not work in VR today
- Start needs RMB with the crowbar held; RMB is only on the right stick "rotate" layer.
- Progress comes only from real mouse movement; in VR the mouse axes are ~0, and the camera is blocked during the game.
- Stuck crowbar is grabbed with LMB (right trigger = fire works, but the look ray must be on it).

## 2. VR plan (best option: physical lever, game math kept)

Keep every game step (spots, line-of-sight check, lives, snap, sounds, hints, open effects) and only replace the **inputs**. New `pry.hpp` (pure logic + `pry_test`) and `pry_game.hpp` (UEVR calls), same split as `lid`/`tear`.

### A. Wedge in (start)
- Crowbar held (tool glued to hand). Each tick find pryable parents near the crowbar tip: actors with hidden `pryingCrowbar_C` children within `pry_reach_cm` (default 12) of the tip, closest spot by `getPosition`.
- Tip near a spot + crowbar pointing roughly into it (angle to the spot's forward < `pry_align_deg`, default 50) = highlight + light haptic tick.
- **Push the tip in** (tip moves toward the spot >= `pry_push_cm` 3 cm while in range) or **trigger** -> set the look ray onto the spot (as heavy-objects/use-lock do), then call `prop_crowbar.activatePrying(player, spot)` directly (no RMB). The game's `begin` keeps its line-of-sight check from the head.
- Fail -> game hint shows; one double buzz.

### B. Pry (hold and lever)
- Hand that held the crowbar stays on the stuck crowbar's handle end (`crowbarSK` bone `shaft_005` side): hand mesh attached there like ATV handlebars. Grip on it (palm within `pry_grab_cm` 10) -> `playerUsedOn(player, hit, comp, None, None)` (game's own LMB start; bar + bindings).
- Each tick: lever angle = angle of (palm - sk_pivot) around the pivot's pry axis (the axis `updPivot` pitches about). Only motion toward `requiredAngle`'s sign counts. Call `pryingCrowbar.mouseXY({m, 0})` with `m = lever_deg_per_s * pry_gain` (default gain tuned so a firm, steady pull of ~40 deg/s = 0.33, the stress-neutral rate; jerks over the limit build strain like fast mouse).
- The handle visibly lags behind the controller (the game moves it only by alpha): that gap is the "resistance". Optional ghost line from hand to handle.
- Second hand on the handle: both hands' motion averaged (more control, not more force).
- Let go of grip -> `releaseLMB(false)`. Regrip continues.

### C. Haptics (on by default here: feedback is the point; menu toggle)
- Continuous buzz on the gripping hand(s), amplitude = `snapStress` (read each tick), period shortens as strain rises.
- Strong double pulse at 0.75 (sparks), long strong pulse on snap, crisp thump on pry open, short click on wedge in.

### D. End cases
- Success: game spawns the flung crowbar; `pry_catch` (default on) puts it straight back into the prying hand (hand pickup `prefer`, as lid uses) instead of flying off.
- Snap: bent crowbar falls (catchable the same way if `pry_catch`), or gibs at lives 0.
- Take back: pull the gripped handle straight out along the wedge axis > `pry_pull_cm` (15) -> `actionOptionIndex(7 Take)`, then same catch-into-hand. (Hold-grip action list "Take" keeps working.)

### E. Fallbacks (menu `pry_mode`)
- `0 Lever` (default): above.
- `1 Stick`: after grip on the handle, right stick deflection drives `m` (for seated play).
- `2 Hold`: hold grip = constant `m` just under the stress limit with automatic pauses (accessibility; slow, never snaps).
- Always: RMB-free start through the tip; if tip detection fails, trigger while the crowbar's ray hits a pryable object starts it the game way (look ray on hit).

### F. Menu (MOD MENU RULE): VR settings > Crowbar prying
`pry_on`, `pry_mode`, `pry_gain`, `pry_reach_cm`, `pry_align_deg`, `pry_push_cm`, `pry_grab_cm`, `pry_pull_cm`, `pry_catch`, `pry_haptic` + `pry_haptic_amp`, `pry_bar` (keep the game's bar on its world panel or hide it), `pry_log`. Autosave; log effective values once ("pry: settings ...").

### G. Logging (PROOF RULE)
One line per transition: "pry: crowbar tip 6 cm from door_pryable spot 1 (aligned 22 deg), pushed in -> activatePrying", "pry: begin failed (line of sight)", "pry: grip on handle -> playerUsedOn", "pry: alpha 0.42 strain 0.78 (sparks)", "pry: opened door_pryable in 6.1 s, lives 3", "pry: snapped, lives 2". Rate-limit the per-tick numbers to 2/s.

### H. Conflicts to handle
- `busy_hand_mask`: while a pry session owns a hand, hide its grip from pickup/doors/slide/tear/switches and game E.
- Slide doors (`slide_game`) also match `door_pryable_C`; skip it there while a crowbar spot is in range.
- Swing gesture (melee) must not fire while wedged; `switch_items` irrelevant (crowbar is hidden).
- 3D HUD pop-up (`popup_game`) hosts `ui_pryingCrowbar`; fine for the bar, `pry_bar` can hide it.

### Open questions for the user
1. Haptics on by default for this feature? (assumed yes, tear set the precedent)
2. Auto-catch the crowbar back into the hand after pry/snap, or let it fly like flat?
3. Keep the game's difficulty (burst-and-pause) or make the lever feel steadier (lower strain gain)? Plan: keep game math, `pry_gain` in menu.

### Test places
Door: `door_pryable` (base doors that need prying). Planks: `prop_pryablePlank`. Signs/torch holders/banisters on walls.
