# HUD inventory and 3D HUD plan

Made 2026-12-02 from the decompiled game (dumps/, built 2026-11-27 from the game on this PC, exe dated 2026-11-11).
"Checked" = read in the game code. "Name only" = class found, behaviour not read yet (check before building it).

## About the game version

The dumps contain the 8 server repair mini games (math, wires, hack, sliders, maze, pipe, simon, compare), the
wheel-nut wrench game, crowbar prying, arcade machine games and the transformer panel game, so the dumps are from a
recent version. If the friend's stream shows a mini game that is not listed here, the stream is on a newer version:
update the game, then rebuild the dumps (commands at the bottom of dumps/INDEX.md) and add the new rows here.

## The big finding: the game builds almost every screen as its own separate piece

The game does not draw one big HUD picture. It adds about 40 separate screen pieces to the view, each one its own
object (an "add to viewport" call per piece). The always-on HUD is one of them (ui_UI); the inventory is another
(ui_FreeLayoutInventory); every mini game and pop-up is another. The game also already shows some screens inside
the 3D world (computers, laptop, arcade, signal sender, hand radar, ATV map): those use the engine's "widget
component", a flat screen object placed in the world, clicked by the player's own "widget interaction" laser.

That means we never need to cut a piece out of a screenshot. We can take the real piece itself.

## Plan: how to get HUD parts out of the flat HUD and into the world

Three ways, used by type:

**A. Move the real screen piece into the world (for anything you click).** Take the game's own screen piece out of
the flat HUD and put it on a flat screen object in the world, anchored to a thing (bag, hand, body, object). Point at
it with a laser from your hand; the laser sends real mouse moves and clicks to that piece, the same way the game
clicks its own computer screens. When the screen closes, the piece goes back to the flat HUD exactly as before.
- Nothing else can leak in: only that one piece is on the screen object.
- All game logic keeps running (it is the same object, just shown somewhere else).
- Checked for the inventory: it reads the mouse position from the click events it receives, not from the real
  mouse, so laser clicks land correctly. Double-click needs a small helper (the laser does not send double-clicks
  by itself; the game's double-click handler is called with the last click instead).

**B. Read the value and draw it ourselves (for read-only bits inside the always-on HUD).** Clock, battery, hunger,
compass, look-at text and so on are small parts inside ui_UI. They cannot be moved one by one with method A (the
world screen object only takes whole screen pieces), so we read their text/values from the game each time they
change and draw them on our own small world screens (the same drawing code as the in-world notes and VR settings
menu). The flat copies are made invisible (opacity 0) so the game's own code, which keeps switching them on and
off, still runs normally.

**C. Leave on the flat HUD.** Things that must cover the whole view (blackouts, flashbang, blur, death screen,
fade) and short pop-up text (subtitles, hints, achievements, quicksave) stay where they are for now.

Does the Sims 4 lesson apply? The Sims problem was cropping parts out of one busy screen picture, so crops pulled in
bits of nearby buttons. Neither A nor B crops pixels: A moves exactly one piece, B draws only the values. So that
problem cannot happen here. The other Sims rules still apply: screens stay put in the world or on the thing they
belong to (no card that keeps following you), and every placement value lives in the VR menu.

How the flat HUD gets hidden: a moved piece (A) leaves the flat HUD by itself while it is in the world. For B parts,
the framework sets that one HUD part to invisible while its world copy is on, and puts it back when switched off.
A menu switch per part chooses "in the world" or "flat HUD", so nothing is lost while we build.

Build order (one change per build, one test each):
1. Framework + bag shows the inventory only (method A). Laser from the other hand, trigger = click.
2. Look-at text on the looked-at object (method B): name + extra text (clock day, etc.).
3. Wrist display (method B): clock, battery, health/hunger/energy, scuba air.
4. Mini games and pop-ups moved to the object that opened them (method A), one group per build, highest priority first.

## List: always-on HUD parts (ui_UI, checked)

| Part | What it shows | Shown when | VR place | Prio |
|---|---|---|---|---|
| Look-at name + box (canvas_lookatP, text_hoverItemName, lookat bounds) | Name of the thing you look at, square around it | Looking at a usable thing (mainPlayer LookAtFunction -> openHovertext) | Small card on the object | 1 |
| Look-at extra text (text_hovertext_bottom, setLeftSideText) | Extra info from the object's lookAt answer. Checked example: wall clock = weekday + "Day N". Over 150 object types answer lookAt (fuel, battery, food, drives, generators, plants, etc.) | Same | Same card, under the name | 1 |
| Action list (vbox_actionList, ui_objectActionButton) | Choices for multi-action objects | Looking at such an object | At the hand (the multi-action feature already lists these) | 2 |
| Radial wheel (canvas_radial, radialTexts) | Action/tool wheel | Holding the wheel key | Around the hand | 2 |
| Rotate wheel (canvas_rotateRadial) | Object rotate helper | Rotating a held object | Near the held object | 3 |
| Hold bar (canvas_holdBar, image_holdBar) | Progress while holding the use key | Hold-to-use actions | Near the hand | 2 |
| Clock (canvas_clock, text_clockTime) | Time of day | Always (if enabled) | Wrist (watch) | 1 |
| Compass (canvas_compass, img_compass) | Heading | Always / swapped with hotbar | Wrist | 2 |
| Hotbar (canvas_hotbar, 8 slots + offhand) | Quick slots | Always | Belt/hips or wrist; later real holsters | 2 |
| Battery + flashlight icon (text_battery) | Flashlight charge | Flashlight equipped | On the flashlight or wrist | 1 |
| Health / hunger / energy (text_heal, text_hunger, text_sleep) | Body stats | Always | Wrist | 1 |
| Scuba air (canvas_scubaAir) | Air left | Wearing scuba | Wrist | 2 |
| Ammo (canvas_ammos, text_ammo) | Fun gun ammo | Holding it | On the gun | 3 |
| Points (text_points) | Score | Name only | Wrist | 3 |
| Crosshair (switcher_crosshair) | Aim dot | Always | Not needed (laser/hands) | - |
| Glasses / dream blur (BackgroundBlur) | Effects | Glasses, dreams | Flat (C) | - |
| FPS, sanity debug texts | Debug | Debug only | Flat (C) | - |
| Inside ui_UI: carmap, cheat menu, damage indicator, inventory (old), quicksave, signal name, subtitles | See below | | | |

## List: inventory and containers (checked)

| Screen | Opened by | Needs | VR place | Prio |
|---|---|---|---|---|
| Player inventory (ui_FreeLayoutInventory) | Inventory key -> begin() | Mouse drag, left/right click, double-click, wheel | Over the shoulder bag (build 1) | 1 |
| Container inventory (same screen, container canvas) | Opening a box/crate/roomba (openPropInv) | Same | Above the container | 2 |
| Old prop inventory (ui_playerInventory) | Name only (equipment, recipes) | Mouse | Bag | 3 |
| Crafting (ui_crafting, crafting book) | Workbench | Mouse | On the workbench | 2 |

## List: mini games (checked = trigger read in code)

| Mini game | Opened by | Needs | VR place | Prio |
|---|---|---|---|---|
| Server repair: math, wires, hack (word guess), sliders, maze, pipe, simon, compare | Fixing a server box (serverBox -> launchServerMinigame; random one of 8, each can be turned off in game rules) | Mouse clicks/drags, maze = cursor path, some keys | On the server box | 1 |
| Wheel nuts (ui_boltMinigameTest) | Wrench tool right-click on ATV wheel (prop_wrenchtool) | Mouse | On the wheel | 2 |
| Crowbar prying (ui_pryingCrowbar) | Crowbar on nailed boards (pryingCrowbar: mouse moves) | Mouse movement | On the board; later real pry motion (user TODO f) | 2 |
| Safe dial (ui_safe) | Safe door (prop_safeDoor) | Mouse drag to turn | On the safe door | 1 |
| Keypad (passwordLock) | Keypads | Already in world; VR fingertip presses done | - | done |
| Arcade (invaders, platformer) | Arcade machine | Already on an in-world screen | Check controls only | 3 |
| Transformer panel game (transformerMGPanel) | Transformer panel | Already in world (hand use/mouse) | Check controls only | 3 |
| Madness combat (ui_madnessCombat) | madnessCombatMaster event (spawns grunts) | Name only | Flat or wrist | 3 |
| Punching bag (ui_punchingBag) | Folder "obsolete" | Name only | - | - |
| Zombie event (ui_zombieEventUI, Halloween) | Halloween zombie attack | Score/combo text | Flat (C) | 3 |

## List: pop-up screens you use

| Screen | Opened by | Needs | VR place | Prio |
|---|---|---|---|---|
| ATM (ui_atm) | ATM | Mouse/number buttons | On the ATM screen | 1 |
| Calculator (ui_calculator) | Calculator item, right-click | Mouse | In the hand holding it | 2 |
| Alarm clock (ui_alarmClock) | Table clock (prop_tableclock) | Mouse | On the clock | 2 |
| Notes / clipboards (ui_notebook) | Reading a note | Read, write | Done natively (world notes); writing still flat | done |
| Paper drawing (ui_paperDraw) | Pencil on drawable paper | Mouse drawing | On the paper | 2 |
| 3D printer (ui_printer) | 3D printer | Mouse | On the printer | 2 |
| Internet radio (ui_radioInterface) | Radio (prop_radio_internet) | Mouse | On the radio | 2 |
| TV (ui_tvInterface) | TV (prop_tv2) | Mouse | On the TV | 2 |
| Texture / poster / rug picker (ui_texturePicker) | Posters, rugs, flags, pictures, stickers | Mouse | At the object | 2 |
| Color pickers (ui_colorPicker, ui_hsvWindow) | Settings color slots, tools | Mouse | Floating card where opened | 3 |
| Signal sender (UI_signalSender) | prop_signalSender | Already in world | - | 3 |
| Signal name (ui_signalName) | Naming a signal | Typing | Floating card | 3 |
| Telescope (ui_telescope) | Telescope | Name only | At the eyepiece | 3 |
| Spawn menu (ui_spawnmenu) | propProcessor / sandbox | Mouse | Floating card | 3 |
| Object upgrades (ui_objectUpgrades) | objectViewer | Name only | At the object | 3 |
| Oven (UI_oven) | Kitchen oven | Mouse (wires) | On the oven | 3 |
| Lambert UI, Dingus UI (ui_lambUI, ui_oj) | prop_lambert, prop_dingus | Name only | At the object | 3 |
| Figura (ui_figura) | NewBlueprint5 | Name only | - | 3 |
| Camera overlay (ui_vcam) | Camera system (RCM_cameraManager) | Name only | Flat or on the camera | 3 |
| Laptop, computers, consoles | Already in world (widget components) | Laser/keyboard work in other threads | - | - |
| Prop health bar (ui_hovertextPropHealth) | Office tape repairs | Bar | Near the object | 3 |
| Progress bars (ui_linearProgress) | ATV, hacksaw, toolbox | Bar | Near the tool | 2 |
| Name tags (ui_hovertextNametag) | Name tags, flashlight C, tool gun, TV remote | Text over objects | Already placed at objects; check in VR | 3 |
| Tutorial hints (ui_hovertext_spatial / typing, ui_hintText) | tutorialHint, hoverText, que | Text at places | Check in VR | 3 |

## List: menus and full-view effects (stay flat for now)

Pause menu, settings, keybinds, save slots, help, achievements, stats, cheat menu, credits, languages, game rules,
death screen, game over, hints list, subtitles, achievement pop-up, quicksave, damage indicator, blackout,
black screen, censor screen, flashbang, blur, blood-loss blur, bad sun, vaccine/nausea effects, rufus hide,
Halloween Jane health bar. Menus already have the flat menu + laser; effects must cover the view.

## Findings for step 7: server mini games at the server (2026-12-02, not built yet)

- ui_serverMinigame_C is created once by mainGamemode (A989, AddToViewport(2)) and lives in the viewport. serverBox
  (447) calls gamemode.launchServerMinigame(self, ...) -> serverMinigame.enter(player, server.minigame, ...) and then
  sets serverMinigame.server = self. enter: setActiveInterface, **SetGamePaused(true)**, SetVisibility(4),
  isActive = true. exit: SetVisibility(1), isActive = false.
- So the mod can tell when it runs (isActive / visibility) and where (serverMinigame.server = the serverBox actor).
- Blockers before method A works here:
  1. The game is paused while it runs: the world WidgetComponent must tick while paused (SetTickableWhenPaused) or the
     panel freezes; the mod's laser/beam components too.
  2. Several mini games read the real OS cursor, not pointer events: Tick 0066 GetMousePositionScaledByDPI, maze
     1811..1930 GetMousePositionOnPlatform + AbsoluteToLocal(GetTickSpaceGeometry), maze prepare 0870
     GetMousePositionOnViewport. The laser only sends pointer events, so maze / wire drawing would not follow it.
     Needs the Slate cursor moved to the laser point in the widget's own (virtual window) space, or those games kept
     flat. To decide after the user's test of builds 1-5.
  3. Math MG types with the keyboard (OnKeyDown 904): needs the VR keyboard.
- Safe (ui_safe_C, A8FA) and ATM (ui_atm_C, A78F) are created the same way (AddToViewport(1)); same check needed.
