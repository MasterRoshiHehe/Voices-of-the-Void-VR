# VR controls plan: what the game needs, what the mod has

Research only, 2026-11-29. Sources: decompiled game (`dumps/INDEX.md`, `dumps/blueprints/`), `CONTROLS.md`,
`docs/GAME-INTERNALS.md`, `docs/MODDING-WIKI.md`. Written for someone who hasn't played the game, so each item
says what it does. Mechanics only, no story or secret content (community rule, see MODDING-WIKI.md).

**Status key:** ✅ in the mod · 🟡 in progress / partly · ❌ not done (keyboard or flat button only).

**What the mod has today:** right grip = E (use/grab), right trigger = LMB, fingertip keypad presses (hold
grip to point, push the key in), flashlight holster on the left hip (draw/return, left trigger toggles),
left ≡ tap = pause / hold = recentre, B = in-headset settings menu (in progress, so B no longer sends R/Drop),
left stick walk, smooth turn, the rest from the CONTROLS.md §7 button map.

## 0. How the game handles items (needed to read the rest)

- **Picking up.** E on a loose object grabs it with an invisible physics "tractor" that holds it in front of
  you (`grabHandle`, `pickupObject`). It's not in your hand. Heavy objects get dragged instead.
- **Hands.** You have a **main hand** and an **off hand** (`holdingActor_main`, `holdingActor_offHand`). A
  tool held there gets LMB/RMB/wheel sent to it (`playerHandUse_LMB/RMB`).
- **Hotbar.** 10 quick slots (keys 1-0). Items go in and out of the main hand from there
  (`Add Object To Free Hotbar Slot`, `hotkeyAction`).
- **Inventory (Tab).** A grid screen: backpack/pockets, plus **equipment slots** for worn things. Worn
  equipment (`prop_equipment_*`) works passively once equipped: clothes, armour, flashlight, EMF, Geiger,
  metal detector. Slots come from the `list_equipmentSpecials` table (e.g. `Accessory`, `Back`).
- **Hold-E action menu.** Holding E on many objects opens a small radial list (Eat, Open, Equip, Toggle...,
  `getActionOptions`/`actionOptionIndex`). Most "special" actions live here.

**Recommendation:** make each body holster a **hotbar slot with a body position**. Reaching to the spot and
gripping = select that slot (item comes to the hand). Gripping there with an item in hand = put it in that
slot. That uses the game's own hotbar, so saves, weight and the HUD stay right, and the hotbar needs no
flat UI. Worn gadgets (EMF, Geiger, detector) work the same way, with "drawn" = held in the hand.

## 1. Holster candidates

Things you'd use often and want in your hand in under a second. Everything else stays in the backpack.

| Item (game class) | What it is | Body spot | Why there |
|---|---|---|---|
| Flashlight, incl. crank and variant models (`prop_equipment_flashlight`, `_b`, `_c`) | worn torch, F toggles, beam modes | **Left hip** ✅ | done; off hand keeps the right hand free |
| Hand radar (`prop_handradar`) | handheld scanner | **Left chest** | look-down-and-read gadget, like a phone in a vest pocket |
| EMF reader (`prop_equipment_emf`, tag `p_emf`) | detects electromagnetic anomalies | **Right chest** | drawn to read it, then put back; pairs with the radar on the other side |
| Geiger counter (`prop_equipment_geiger`, `p_gei`) | radiation clicks | **Left shoulder strap** (clip) | it's mostly heard, so it can stay clipped on and be pulled to point at things |
| Metal detector, portable (`prop_equipment_metalDetec`, `portableMD`; Alt activates) and handheld (`prop_mdetect`, "watch for beeping") | finds buried items | **Right hip** | swept low over the ground, so a low draw spot fits |
| Watch (`prop_equipment_watches`), compass (`prop_equipment_compass`), floor-angle meter (`prop_equipment_floorAngle`) | worn readouts (time, heading, tilt) | **Left wrist**, not a holster | turn the wrist and look; no grab needed. Which one shows on the wrist if several are worn: user choice |
| Digital map (`prop_map`) | handheld map | **Left thigh** | big flat thing; pull up, read, drop back |
| Photo camera (`prop_digcam`, prints photos, needs paper) / camera variants (`prop_camera*`) / video camera (`prop_vidcam`) | take pictures/video | **Chest strap (centre)** | held at eye height to shoot; a neck camera is natural |
| Binoculars (`prop_binocular`) | zoom view | **Chest strap (centre)** or neck | lift to the eyes = zoom; could share the camera spot |
| Knife (`prop_knife`, `prop_kitchenKnife`, `prop_ritualKnife`) | cutting / melee | **Chest sheath, left side**, handle down | quick cross-draw with the right hand |
| Crowbar (`prop_crowbar`) | pries open lockers/doors, melee | **Back, right shoulder** | long tool; over-the-shoulder draw |
| Shovel, rake, mop, broom (`prop_shovel`, `prop_rake`, `prop_mop`, `prop_broom`) | dig, rake, clean | **Back, right shoulder** (shares the long-tool spot) | too long for the hip; one back slot for "the long tool" |
| Rifle variants (`prop_rifle`, `prop_rifleComet`, `prop_riflePlunger`) | gun | **Back, left shoulder** (sling) | two-handed gun on the opposite shoulder from the tool |
| Flare gun, nail gun, small guns (`prop_flaregun`, `prop_nailgun`, `prop_coingun`, `prop_sonicGun`...) | one-handed guns | **Right hip** (if the detector isn't there) or **right thigh** | classic pistol draw |
| Lighter, cigarettes (`prop_lighter`, `prop_cigpack`) | light fires / smoke | **Right shirt pocket** | small items |
| Notebook + pencil (`prop_notebook`: Read/Write) | notes | **Left shirt pocket** | small, flat |
| Medkit, pills, vaccine (`prop_medkit`, `prop_sleeppills`, `prop_vaccine`) | heal, sleep, cure | **Belt pouch, back of the left hip** | emergency use without opening a menu |
| Batteries (`prop_batts`) | refill the flashlight (`itemCombine_batteryInFlashlight`) | **Belt pouch** (same) | physical "put a battery in the torch" later |
| Car keys / keycards (`prop_carKeys`) | ATV / doors | **Front trouser pocket** | rarely drawn; could be "has it = works" |
| Backpack (`prop_backpack`), fanny pack (`prop_equipment_fannypack`, `_big`) | storage | **Over the shoulder (backpack) / belly (fanny pack)** | reach over the shoulder and grip = open the inventory, instead of a button |

Not holstered: toolbox, gas can, fire extinguisher (has a wall holder), food, drives/tapes, plants, cooking
stuff, heavy props. These are carried by hand or live in the backpack.

**Suggested first set** (fits the one-change-per-build rule): flashlight ✅ → backpack-over-shoulder opens
inventory → right-hip pistol/detector → back long tool → chest gadgets. Hand-held gadgets need the
physical-pickup feature (§3) to look right.

## 2. Gameplay functions that need VR controls

Columns: what it is, keyboard today, mod status, suggested VR interaction.

### 2.1 Movement and body

| Function | Keys | Mod | Suggested VR |
|---|---|---|---|
| Walk (4 digital directions, no analog) | WASD | ✅ left stick | keep; head-relative |
| Turn | mouse | ✅ smooth turn (snap optional) | keep |
| Run (stamina) | LShift | ✅ left stick click, latched | optional: arm-swing run later |
| Crouch | LCtrl | ✅ X | also real crouch: head height below a threshold = crouch |
| Jump | Space | ✅ A | keep |
| Ladders (`ladder_C`, climb up/down) | E then W/S, `Up`/`Down` E/Q | 🟡 E works, climb is stick | grab rungs and pull (hand-over-hand) |
| Swimming / under water (`enterWater`, scuba tank) | WASD/Space/Q | ❌ untested | stick + Space/Q; optional breast-stroke later |
| Sit on chairs / sofas (`sitBox`, `playerSit`) | E, Esc to stand | 🟡 E | keep; stand = stick up or ≡ |
| Sleep in bed (`bed_C.goSleep`) | hold E → Sleep | 🟡 E menu | keep the menu; fade to black is the game's |
| Lean into things / kick (`kicked`) | — | ❌ | foot kick isn't possible without trackers; skip |
| Ragdoll (`ragdoll`) | C | ❌ | keep on keyboard (joke feature) |
| Noclip / fly (debug, sandbox) | V | ❌ | keyboard |

### 2.2 Interaction with the world

| Function | Keys | Mod | Suggested VR |
|---|---|---|---|
| Look-at highlight + hint text | look | ✅ aims from the right hand | keep; later a hand reticle |
| Use / interact (doors, switches, buttons, levers) | E | ✅ grip | push buttons with the fingertip (like keypads), pull levers/handles by hand (§2.4) |
| Hold-E action menu (Eat, Open, Equip, Toggle...) | hold E | 🟡 hold grip shows it, choosing is stick/wheel | radial at the hand: hold grip, tilt stick or point, release to pick |
| Pick up / carry loose objects | E | ✅ grip (game's tractor, ray from the hand) | **planned: physical pickup in the hand with per-object grab poses** |
| **Pull a distant item to you (Half-Life: Alyx style)** | — | ❌ planned (user, 2026-11-29) | point at an item → it highlights; hold grip and flick the wrist back → it flies to you; close the hand to catch; if it's equipment, catching it near a holster spot equips it there. Uses the game's own look-at target and pickup; the flight is a physics impulse toward the hand |
| Rotate a held object | RMB + mouse | ✅ left grip + right stick | turns with the wrist once physical pickup exists |
| Hold distance | wheel | ✅ right stick up/down | arm length once physical pickup exists |
| Throw | LMB while carrying | ✅ trigger | real throw: release while swinging, velocity from the hand |
| Show throw arc | (unbound) | ❌ | not needed with real throws |
| Drop / place | R (tap vs hold differ) | 🟡 B was R, **B now = settings menu** | open the hand = drop; hold to place precisely; R needs a new button until then |
| Precise placement (hold R + RMB + wheel) | R+RMB+wheel | ❌ | place by hand with the physical pickup |
| Lock object in place | MMB | ✅ left grip + A | keep |
| Highlight nearby items | G | ✅ left grip + X | keep |
| Kick / push heavy props | E-drag | 🟡 grip drags | two-handed push later |
| Put item into a container | LShift on a container | 🟡 left stick click (also run) | drop the item into the open box/bag physically |
| Keypads (`passwordLock`), ATM (`atm`) | E then number keys / mouse | ✅ fingertip presses | done; same for the safe dial (`ui_safe`): turn the dial by hand |
| Cables: power cords, data cables, jumper cables (`cord`, `dataCable`, `jumperCable`) | E on plug, E on socket | 🟡 grip | grab the plug, push it into the socket |
| Doors, lockers, gates (`door_C`, `locker_C`) | E | ✅ grip | grab the handle and swing (later) |
| Pry lockers/doors with the crowbar (`crowbarOpen`, `door_pryable`) | hold crowbar + LMB | 🟡 trigger | jam it in and lever it |

### 2.3 Items and tools in the hand

Each held tool gets LMB/RMB/wheel from the game. Today all of them work with the trigger (= LMB); the list says
where a physical motion would fit.

| Tool | Game use | Mod | Suggested VR |
|---|---|---|---|
| Flashlight | F toggle, hold = mode | ✅ holster + left trigger | done; physical "click" button later |
| Crank flashlight (`crankFlashlight`) | charged by cranking | ❌ | circle the hand to crank |
| Shovel (`useShovel`, `dirthole`) | LMB to dig | 🟡 trigger | dig motion (push down, lift) |
| Rake, mop, broom, sponge (`cleanSponge`) | LMB | 🟡 trigger | sweep/scrub motion |
| Metal detector | Alt (`activateEquipment`) | ✅ left trigger = Alt | sweep it; beeps are the game's |
| Cameras (`prop_digcam`, `prop_vidcam`) | LMB shoot, RMB options | 🟡 trigger | raise to the eye, trigger = shutter; photo comes out (game prints it) |
| Binoculars | zoom | ❌ | lift to the eyes = zoom (UEVR FOV) |
| Zoom (no item) | X | ✅ left grip + Y | keep |
| Lighter, torch, candle (`prop_lighter`, `prop_torch`) | LMB to light | 🟡 trigger | flick the thumb; touch flame to the target |
| Fire extinguisher, hose, watering can, water shooter | hold LMB | 🟡 trigger | keep trigger, aim by hand |
| Toolbox (repair), duct tape, welder, hacksaw, wrench, nail gun | hold LMB on the target | 🟡 trigger | keep trigger; hacksaw could be a saw motion |
| Fishing rod (`prop_fishingRod`) | LMB cast, wheel reel | 🟡 trigger / stick | cast with a swing, reel by circling the other hand |
| Food and drink (`prop_food*`, `eaten`) | hold E → Eat | 🟡 E menu | bring it to the mouth = eat |
| Medkit, pills, vaccine | hold E / LMB | 🟡 | bring to the body / mouth |
| Notebook + pencil | Read / Write menu | 🟡 | open in the hand; writing stays the keyboard |
| Thermometer | LMB on food/prop | 🟡 trigger | touch the probe to the item |
| TV remote (`prop_tvremote`) | LMB/RMB | 🟡 trigger | point and press |
| Calculator (`prop_calculator`) | buttons | ❌ | fingertip presses (same as keypads) |
| Batteries into flashlight (`itemCombine_batteryInFlashlight`) | inventory combine | ❌ | push the battery into the torch |
| Gravity/physics/tool guns (`prop_physgun`, `prop_toolgun`, sandbox) | LMB/RMB/wheel | 🟡 | keep buttons |
| Off hand item | T | ✅ left grip + B | real left-hand holding (planned with physical pickup) |

### 2.4 Base equipment and consoles

The job in the game is running a signal-research base: find signals with the radar, aim the dishes, download
signals to drives, process and sell them, and keep the base powered and repaired.

| Thing | What it does | Keys | Mod | Suggested VR |
|---|---|---|---|---|
| Radar / coordinates / satellite computers (`panel_radar`, `panel_SATconsole`, `coord_*`, `radar_*`) | find and aim at signals | E to sit in, WASD/Q/E/Enter/LShift/LAlt | ❌ keyboard | keep the physical keyboard (user decision); later a big virtual keypad or pointer on the screen |
| Desktop PCs / laptop (`laptop_C`, `ui_uiPc`: ordering, emails, files) | mouse UI | E, mouse | 🟡 menu pointer exists for menus | laser pointer on the screen, trigger = click |
| Servers, drive slots, floppies (`serverBox`, `driveSlot`, `insertFloppy`/`ejectFloppy`) | store and move signal drives | E | 🟡 grip | push the drive into the slot by hand |
| Power control / breakers (`powerControl.moveLevers`, `prop_serverBreaker`) | turn base power on/off | E | 🟡 grip | grab and pull the lever |
| Generator, transformers (`generator_C`, `transformerMGPanel`) | refuel, repair | E, hold gas can | 🟡 | open the door by hand, pour fuel by tilting the can |
| Dishes (`dish_C`) | big antennas you visit and fix | E | 🟡 | handled by world interaction + tools |
| Reactor panel (`panel_reactor`) | panel | E | 🟡 | buttons by fingertip |
| Wall buttons, light switches (`buttons_C`, `lightswitch_C`) | buttons | E | ✅ grip | fingertip press (same code as the keypads) |
| Cargo lift, garage door (`cargoLift`, `garage`) | buttons | E | ✅ grip | fingertip press |
| Sell box, order pad (`sellBox`, `orderPlace`) | sell / receive orders | E | ✅ grip | drop items in |
| Telescope (`telescope_C`) | look at planets | E, mouse | ❌ | look into the eyepiece = head moves the view |
| Security TV, drone console (`securityTv`, `droneConsole`) | screens | E, mouse/keys | ❌ | pointer |
| Kitchen: microwave, fridge, sink, cutting board, oven (`microwave`, `fridge_C`, `sink_C`, `prop_workbench_cuttingboard`) | cook, clean | E, LMB | 🟡 | open doors by hand, put food in |
| Workbench / crafting, 3D printer (`3dPrinter*`, `itemCombine`) | combine items | E, inventory drag | ❌ | combine by touching two items, or the inventory pointer |
| Toilet, shower, bed | needs | E menu | 🟡 | keep the menu |
| Whiteboard, posters, stickers | draw / place | LMB | ❌ | draw with the fingertip (later) |

### 2.5 Vehicles (ATV)

| Function | Keys | Mod | Suggested VR |
|---|---|---|---|
| Get on / off | E / Esc | ✅ grip / ≡ | keep |
| Drive, steer | WASD | ✅ left stick | optional: hold the handlebars, twist the right grip = throttle |
| Brake | Space | ✅ A | keep |
| Turbo | LShift | ✅ stick click | keep |
| Lights | F | ✅ right stick click | button on the handlebar |
| Horn | LAlt | ✅ left trigger | keep |
| Steering view | LCtrl | ✅ X | not needed in VR (head looks) |
| ATV zoom | X | ✅ left grip + Y | keep |
| Upgrades: map, radio, guns (`prop_atvUpgrade_*`) | E / LMB | 🟡 | screens and buttons by fingertip |
| Car battery, jumper cables (`prop_atvcarbattery`) | E | 🟡 | cables by hand (§2.2) |

### 2.6 Combat and danger

| Function | Keys | Mod | Suggested VR |
|---|---|---|---|
| Melee (crowbar, knife, shovel...: `attack`, `swingMelee`) | LMB | 🟡 trigger plays the game's swing | real swing: hit when hand speed passes a threshold, the game's damage call |
| Guns (rifle, flare gun, nail gun, fun guns) | LMB fire, reload (`weaponReload`) | 🟡 trigger fires | aim down the barrel from the hand; reload motion later |
| Throwing things at creatures | LMB | ✅ trigger | real throw (§2.2) |
| Taking damage, fainting, getting knocked down | — | ❌ | game's own; no extra control. Haptics stay off by default |
| Hiding, running | — | ✅ run | — |

### 2.7 Inventory and hotbar

| Function | Keys | Mod | Suggested VR |
|---|---|---|---|
| Open inventory | Tab | ✅ Y | **reach over the shoulder and grip** (backpack holster) |
| Move items in the inventory grid (`ui_FreeLayoutInventory`) | mouse drag | 🟡 menu pointer | laser pointer + trigger drag; later a 3D backpack you look into |
| Equip / unequip worn items | drag to slot, hold E → Equip | 🟡 | put it on: hat to the head, glasses to the eyes, clothes to the chest |
| Hotbar select 1-0 | number keys | ❌ keyboard | **body holsters = hotbar slots** (§0, §1) |
| Scroll hotbar | wheel (if not holding) | ✅ right stick up/down | keep as fallback |
| Put hand item in hotbar | hotbar key | ❌ | put it back in its holster |
| Off hand | T | ✅ left grip + B | left-hand holster grabs go to the off hand |

### 2.8 UI and system

| Function | Keys | Mod | Suggested VR |
|---|---|---|---|
| Main menu, pause, settings, saves | mouse | ✅ flat menu + laser pointer | keep |
| Pause | Esc | ✅ left ≡ tap | keep |
| Recentre | — | ✅ hold left ≡ 1 s | keep |
| VR mod settings menu | — | 🟡 B (in progress) | keep; each mod gets a submenu (MOD MENU RULE) |
| Quicksave / backup save | F5 / F6 | ❌ | settings menu entry |
| Hints and HUD (hotbar, needs, hint text) | — | 🟡 HUD on the head | later: hints near the hand, needs on the wrist |
| Debug mark | F8 | ✅ left grip + right stick click | keep |
| Spawn menu / cheat menu (sandbox) | Q / Num0 | ❌ | settings menu entry, pointer |
| Text entry (notes, names, emails, computers) | keyboard | ❌ keyboard | keep the physical keyboard (user decision); later SteamVR/OpenXR virtual keyboard |

## 3. Planned features (from the user's TODO)

1. Body holsters as hotbar slots (§1). Flashlight done.
2. Fingertip presses: ✅ keypads; extend to wall buttons, calculator, panels.
3. **Physical pickup**: hold objects in the hand with object-specific grab poses, instead of the tractor
   hold. Base for throws, eating, two-handed tools.
4. **Half-Life: Alyx pull** (user, 2026-11-29): highlight a distant item, flick to pull it, catch it or
   catch it into a holster to equip. Needs 3 for the catch.
5. Flashlight polish: bulb glows when on, glare when pointed at your own face, hands not lit oddly.
6. Hand skin texture baked for the hand mesh (no seams).

## 4. Open questions to check in game / with friends

- Which items players actually draw often (to trim the holster list).
- Whether worn EMF/Geiger/detector show anything on the HUD while equipped, or only when held.
- Where Drop (R) goes now that B is the settings menu (suggest: left grip + trigger until physical drop).
- Whether wrist readouts (watch, compass) render a usable display on their models.
