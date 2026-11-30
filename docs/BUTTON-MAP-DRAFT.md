# Button map after physical hands: DRAFT, nothing decided

**Status: draft, 2026-11-30. None of this is confirmed by the user and none of it is built.** It fills in decision 9
of `docs/VR-CONTROLS-PLAN.md` (PR #10, branch `claude/project-thread-0l7nwl`) *assuming the recommended option of
every decision it depends on*. If the user picks differently, the rows marked with that decision change. Today's
map stays CONTROLS.md §7 until the user approves a version of this.

Decisions (plan §5): user answered on 2026-11-30: 1C (props on the game's physics handle aimed at the hand,
tools attached to the hand), 2C (squeeze to hold props, toggle for tools), 3B now / C later (radial hold-E menu at
the hand, gestures later), 4A now / B later (every holster is a hotbar slot; own storage later), 8B, 10B (hip
follows the body), 11C (real crouch and button), 13 (walls stop hands and objects), 5B (both hands carry
objects: needs our own second physics handle, so left-grip rows change), 6A+C (touch first, then the ray, Alyx pull
beyond reach; the highlight shows which). Still assumed, not decided: 12C (trigger always works, gestures optional; user will test). Rows marked 4C below change: with 4A the worn
gadgets also become hotbar-slot holsters.

Right-handed; left-handed mode mirrors every row (`ctl_left_handed`).

| Control | Draft action | Game action it ends in | Depends on | Change from today |
|---|---|---|---|---|
| Right grip, hand on a loose prop | squeeze = hold it in the hand, open = drop / throw (velocity from the hand) | E pickup, E drop (`pickupObject`, `dropGrabObject`) | 1, 2 | built on feature/hand-pickup (not run in game) |
| Right grip, ray on a far prop | hold + flick back = Alyx pull, still squeezing = catch | same E pickup, grabLen shrunk | 6 | same branch |
| Right grip, on a tool (shovel, crowbar...) | press = take, press again = put away / drop | hotbar select / R | 2C | new |
| Right grip on a door, lever, button, cable | E as today (fingertip presses for buttons) | E / `playerUsedOn` | 6 | as today |
| Right grip at a body holster | draw that slot's item / put the held item there | `setHotbarSelectedIndex(n)`; put back = hotbar slot write | 4 | new (flashlight already works like this) |
| Right trigger | LMB: use held tool, throw, fire; UI laser click | LMB | 12 | as today |
| A | jump (ATV brake) | Space | | as today |
| B | drop the held item (tap) / place precisely (hold) | R tap / R hold | 2 | as today (plan §4 asked where Drop goes: it stays on B, the menu is left grip + B) |
| Right stick left/right | smooth or snap turn | mouse X | | as today |
| Right stick up/down | while carrying: hold distance; else: hotbar scroll | wheel | | as today |
| Right stick click | flashlight on/off if the right hand holds it | F | | as today |
| Hold Y (or right A, user to pick) | hold-E radial at the right hand: tilt the stick or move the hand to an option, release to run it | hold E, `setActionIndex`, release E | 3B | new; logic in `src/votv_controls/radial.hpp` |
| Left grip at the left hip | flashlight draw / stow | equipment flashlight | 4C | as today |
| Left grip at other worn-gadget spots (EMF, Geiger, detector, camera) | draw / stow | worn equipment stays worn; "drawn" = shown in the hand | 4C | new |
| Left grip elsewhere | hold the layer (rotate, lock, highlight, zoom, mark, settings menu) | | | as today |
| Left trigger | Alt: use equipment (detector, EMF) | `activateEquipment` | | as today |
| Left stick | walk; click = run | WASD, LShift | | as today |
| X | crouch (also: head below `crouch_head_cm` of the calibrated height = crouch) | LCtrl | 11C | real crouch is new |
| Y | inventory (tap); over-the-shoulder grip also opens it | Tab | 4 | shoulder grip new |
| Left menu button | tap = Esc, hold = recentre; hold 3 s = body height calibration | Esc | 10C | calibration new |
| Gestures (per tool, off by default) | swing = LMB for melee, dig = LMB for the shovel, scrub = LMB held for mop/sponge, item to the eye = zoom/shoot, food to the mouth = Eat | LMB / hold-E entry | 12C | new; logic in `src/votv_controls/gestures.hpp` |

Still keyboard: hotbar 1-9 as a fallback, quicksave, text entry, the base computers (user decision).

Open points for the user, beyond the plan's decisions: which button opens the radial (Y conflicts with the
inventory, right A with jump); whether the hotbar holster spots are fixed per slot number or follow item type;
the hotbar has 9 slots and its capacity is an item count that starts at 2 (docs/GAME-DATA-TABLES.md), so most
holster spots are empty without the jacket/pants.
