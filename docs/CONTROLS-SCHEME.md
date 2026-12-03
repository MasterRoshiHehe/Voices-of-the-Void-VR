# Control scheme: grip = interact, grip + trigger = physics

User rule 2026-12-03. Menu: B menu (left grip + B) > Buttons and triggers > Control scheme (New / Old, default New),
Grip+trigger window (default 150 ms). Code: `src/votv_controls/physmod.hpp` (decision, physmod_test),
`votv_controls.cpp` phys_split / phys_restore, `grab_game.hpp` interact_veto.

How a grip is decided (per hand, at the press, held until the grip is let go):
- trigger already held, or pulled within the window -> **physics**: only the hand modules get the grip; the game gets
  no E / no layer; that hand's trigger is kept from the game until it is let go (no LMB / Left Alt on a grab).
- no trigger within the window -> **interact**: the game gets the grip (right = E, left = button layer); no hand
  module sees it. Right-grip E is kept from the game only for the old rules (closed sliding door, one-page note,
  target > touch reach 30 cm) and for a loose object (the game would lift it from afar; use grip + trigger).
- trigger pulled later while a plain grip is held: stays interact.
Old scheme: every grip goes to both, as before.

| Interaction | Old (grip) | New |
|---|---|---|
| Game's E: use, open, sit on chairs/couches/ATV, hold-E action list | right grip (when no hand module took it) | right grip alone |
| Button layer (left grip + B menu, + right stick rotate/scroll, + stick click mark) | left grip | left grip alone |
| Hand pick-up of loose objects, piles, notes | grip at palm | grip + trigger |
| Alyx pull (palm aim + flick), catch | grip | grip + trigger |
| Second hand joins / second object / swap hands | grip | grip + trigger |
| Chairs: move / carry | grip at the chair | grip + trigger (grip alone sits) |
| Heavy props, scrap box cart handles (lift, drag, push, steer) | grip | grip + trigger (grip alone = game's E) |
| Swing doors, fridge, microwave: grab and swing | grip + trigger (door_grab_trigger) | grip + trigger |
| Swing doors: push by touch | no button | no button |
| Sliding base doors: red handle | grip at handle | grip + trigger at handle |
| Climbing (ledges, pipes, rails, rungs) | grip | grip + trigger |
| Drive box lid off / back on | grip at lid | grip + trigger at lid (let go to put back) |
| Tear packet (second hand) | grip | grip + trigger |
| Bite and pull, eating | no button | no button |
| Broom: hold | grip | grip + trigger; sweep click = trigger pressed again |
| Flashlight: draw / stow at holster | grip at holster | grip + trigger at holster; on/off = stick click (unchanged) |
| Shoulder bag: take out / put back | grip at slot | grip + trigger at slot |
| Shoulder stash (let go of held object over shoulder) | release grip | release grip |
| Switches, keypads, power button | touch | touch (plain grip on a just-pressed switch / at a keypad is still kept from the game) |
| Typing hands, terminal keys, laser on screens, menu | unchanged | unchanged |
| ATV handlebars | seated by E | seated by right grip alone |
