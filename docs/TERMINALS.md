# Base terminals: what they are, where, and how VR can use them

Research 2026-12-01 from `dumps/` (game build CL-18319896). Plain language first, developer notes at the end.
Positions inside the signal desk come from the desk's own component layout (exact). Positions of the other
terminals in the room are **not** in our dumps (the map file was never extracted), so those are marked "place
with a mark" (see Gaps, item 7).

## How every button in this game works (the key idea)

Almost nothing in the base is a "screen you click". The buttons are **real 3D boxes** on the desks. The game
works like this:

1. **Look at a button** (in VR: point the right hand at it; the game's look ray follows the right hand).
   The button name shows up under the cursor (the names in quotes below).
2. **Press E** (in VR: right grip) = press that button.
3. **Knobs** (anything that changes a number): **hold E on it and roll the mouse wheel** (in VR: hold right grip
   on it and push the right stick up/down).
4. **Typing terminals**: press E on the keyboard or screen; the camera locks on the screen and the real
   keyboard (and sometimes the mouse) now controls it. Esc leaves.
5. **Slots** (drive slots, floppy slots, module slots): hold the item and press E on the slot.

## 1. The signal desk (the big desk with 4 screens) — the main job of the game

Game name `analogDScreenTest_C` (desk mesh `newnewdesk`). The desk has **4 computers in two pairs at opposite
ends** (about 3.6 m apart). All 4 screens face the middle of the desk, so you work from the middle and turn
between the two ends.

- **End A** (keyboards here): **Coordinates** screen (left as you face it) and **Download** screen (right).
- **End B**: **Playback** screen (left as you face it) and **Processing** screen (right).

The job, in order: find a signal (Coordinates) → pull it in from the dishes and tune it (Download) → clean it up
on a drive (Processing) → listen to / check it (Playback). Drives with finished signals are what you earn
points with.

### 1a. Coordinates computer (End A, left) — "find a signal"
Shows a sky/radar map of the 3 dish groups (red, green, blue) and spots where signals are.

| Thing you see | What it does | Game input |
|---|---|---|
| Keyboard area, "Use coordinates" | Sit down at the panel (camera locks on the screen) | E |
| (while seated) W A S D | Move the target cursor on the map | keys W/A/S/D (rebindable) |
| (seated) Left Shift | Quick area scan | LShift |
| (seated) Enter | **Ping**: lock the dishes onto the cursor ("Successful ping. Initializing satellite rotation...") | Enter |
| (seated) Left Alt | Switch which dish group (target) you control | LAlt |
| (seated) 1 / 2 / 3 | Bring dish group 1/2/3 to the target | keys 1-3 |
| 7 small coloured buttons on the screen (red/green/blue "switch to" and "bring", plus "centre") | Same as Alt and 1/2/3, by mouse click | mouse click on the screen |
| Esc | Stand up | Esc |

### 1b. Download computer (End A, right) — "pull the signal in and tune it"
While the dishes download, the signal drifts. You keep it in the window with two filters.

| Button name on hover | What it does | Input |
|---|---|---|
| "Toggle Frequency" | Turn the frequency follower on/off (light shows state) | E |
| "+1 frequency", "+10 frequency", "+100 frequency" | 3 knobs: how fast frequency moves, fine/medium/coarse | hold E + wheel |
| "Toggle Polarity" | Turn the polarity follower on/off | E |
| "+1 polarity", "+5 polarity", "+15 polarity" | 3 knobs: how fast polarity turns | hold E + wheel |
| "Switch polarity direction" | Cycles LEFT / LINEAR / RIGHT (3 lights) | E |
| "Save signal" | Store the finished download on the server | E |
| "Open lid" | Flip the safety cap over the delete button | E |
| "[[[Delete signal]]]" (under the lid) | Throw away the current download | E |
| Red phone, "Doesn't work" | Story/event phone (rings at times) | E |

### 1c. Processing computer (End B, right) — "clean it up"
| Button name | What it does | Input |
|---|---|---|
| Drive slot | Put a drive in / take it out | hold drive + E / E |
| "Import\Export" (big button, "[UPLOAD DATA]") | Copy the signal between server and drive | E |
| "Change max computing level" | Cycles cap level 1/2/3 (3 lights) | E |
| "Start" / "Stop" | Run / stop processing (stages: conversion, denoising, filtering, analysis) | E |

### 1d. Playback computer (End B, left) — "listen to it"
| Button name | What it does | Input |
|---|---|---|
| Drive slot | Put the drive in | hold drive + E |
| "Import/Export" | Save the drive's signal into the list, or delete it | E |
| "Scroll signal list" | Pick a saved signal | hold E + wheel |
| "Play/Stop" | Play the selected signal | E |
| "Playback volume" | Volume | hold E + wheel |
| "Save signal" | Save the selected signal | E |
| "Toggle spectrogram" | Switch the picture between graph and spectrogram | E |
| "SARV: min" / "SARV: max" | Picture range sliders | hold E + wheel |

### 1e. Also on the desk
- 12 **physical module slots** under 4 screwed **back panels** (upgrades such as radar modules). Panels come
  off with the screwdriver (aim + hold trigger); one panel never moves ("This pannel does not move").

## 2. Other terminals in the base

| Terminal (game name) | What it is for | Buttons / inputs | Where |
|---|---|---|---|
| **Main computer** (`laptop_C`, keyboard `newpc`) | The PC with email, shop (order items), photos, security cams, videos, signal list, achievements, floppy data | Power button on the tower ("Turn on"); E on the monitor to sit; then **mouse + keyboard** on its desktop; floppy slot and zip slot (hold disc + E) | Its own desk in the base; place with a mark |
| **Server alert console** (`panel_SATconsole_C`) | Text terminal: server/radar status, alerts; typed commands (help, serv, coords, cams, time, radar_*...) | E "Use console", then **type** | place with a mark |
| **Radar panel** (`panel_radar_C`) | Wall panel showing the radar; has module slots and a lever | E "Radar" opens it; hold module + E on a slot; lever E | place with a mark |
| **Drone console** (`droneConsole_C`) | Calls the delivery drone for shop orders | 3 buttons: "Call drone", "Open" (door), stay mode "Leave after 5 minutes"/"Stay indefinitely" | place with a mark |
| **Drive rack** (`prop_driveRack_C`) | Shelf for storing drives | hold drive + E "Put drive" | place with a mark |
| **Light switches** (`lightswitch_C`) | "Toggle lights" | E | by the doors |
| **Garage button** (`buttons_C`) | "Open garage" | E | garage |
| **Keypads** (`passwordLock_C`) | Door codes | digit buttons | doors |
| Outside, not in the work room: server racks (`serverBox_C`, floppy upgrades), coordinate radar towers (`coordRadarDish_C`: fuses + lever), generator (`generator_C`: "Open", "Activate"), transformer panel (`transformerMGPanel_C`: a mini-game with a slider, mouse + wheel) |

## 3. What our VR mod can do today, per control type

| Control type | Status in VR | Notes |
|---|---|---|
| Desk buttons (point + right grip) | **Works in principle** (hand aim from `votv_hand_aim.lua`), not tested on this desk | Many buttons are tiny (2-6 cm), aiming is fiddly |
| Knobs (hold E + wheel) | **Should work**: hold right grip on the knob + right stick up/down = wheel; untested here | |
| Pressing buttons with a fingertip | **Only keypads** (`votv_touch.lua`) | Desk buttons are not touchable yet |
| Slots (drive, floppy, module) | Hold item + right grip on slot; untested with the new hand pickup | |
| Coordinates computer (WASD, Shift, Enter, Alt, 1-3) | **Missing**: needs a real keyboard. Typing hands only *show* your real typing | Biggest gap: this is step 1 of every signal |
| Coloured buttons on the coordinates screen | **Missing**: they need a mouse click on the screen | Keys 1/2/3/Alt do the same, so a VR mapping for keys covers it |
| Main computer desktop (mouse) | **Missing**: no laser on in-world screens (plan "8B laser for screens") | Keyboard parts need the real keyboard or a VR keyboard |
| Server alert console (typing) | **Missing**: real keyboard only | |
| Screwdriver on back panels | Trigger = fire works in principle | untested |

## 4. Gaps to prioritise (suggested order)

1. **Coordinates panel controls in VR** (BUILT 2026-12-01: VR settings > Terminal controls, A = Enter) (most important: you can't find signals without it). Idea: while seated
   at it, left stick = WASD cursor, A = ping (Enter), B = quick scan (Shift), right stick click = switch dish
   (Alt), X/Y/trigger = bring dish 1/2/3. Small, no new art.
2. **Fingertip presses for the signal desk buttons** (real-life feel, solves the tiny-target problem). Same
   method as keypads and doors: touch the button box with a pointing finger + grip/press = the game's own Use.
3. **Knob turning with the hand** (grab a knob and twist) instead of grip + stick. Nice-to-have after 2.
4. **Laser pointer on in-world computer screens** (main PC desktop, coordinate screen buttons, transformer panel).
5. **VR keyboard or typing solution** for the server console and main PC text boxes (or keep the real keyboard).
6. **Slots with the hand**: push a held drive/floppy into the slot to insert.
7. **Room map**: you stand at each terminal and press the mark button once; I turn the marks into exact
   positions and a top-down picture of the room (cheap, no build needed). Alternative: extract the map file.

## Developer notes

- All signal desk buttons run through `analogDScreenTest_C.actionOptionIndex(player, hit, action, comp)`: it
  stores `hit.HitComponent` as `component_button`, binds `input_E` to `used(pressed)`, and branches by component
  (`ExecuteUbergraph` ~0x4DD4..0x7A4D). Knobs bind `input_scrollUp/Down` while E is held (`resetScrollOnUseRelease`).
  A fingertip system can call `actionOptionIndex` with a hit whose component is the button box, like the door slide.
- Button boxes and hover names: `makeButtons()` (`buttons` / `buttons_texts`, index-matched). Component layout:
  `[component defaults]` of `dumps/blueprints/test/analogDScreenTest.txt` (screens: coords (-180,67), download
  (-180,-84), comp (181,67), playback (180,-84), z 123, all facing the desk centre).
- Coordinate panel keys: DataTable keybinds `coord_up/down/left/right` W/S/A/D, `coord_quickScan` LShift,
  `coord_ping` Enter, `coord_switchTarget` LAlt, `coord_bringTarget_1..3` 1/2/3, read in
  `ui_consolesAtlas_C.OnKeyDown/OnKeyUp` (focus from `Enter Interface(..., "enter panel coordinates")`).
  Screen buttons `screenbutton_*` use `OnClicked` (mouse).
- Sitting terminals that use `mainPlayer.Enter Interface`: laptop_C, panel_SATconsole_C (ui_console_C),
  panel_radar_C (ui_radar_C), transformerMGPanel_C, the coordinates panel.
