# Changelog

## v0.1.001 (2026-12-03)

First tagged build. Most items below are built and pass the unit tests but still wait for a
headset test; see `docs/STATE.md` for the state of each one.

Controls and hands
- New control scheme: grip = interact (use, open, pick up), grip + trigger = physics (drag, lift, throw).
- Pick things up by hand: held objects stick to the hand, one item per hand, placement per hand,
  trays you can stack on, trash piles and garbage balls, no floating carry, Alyx-style catch.
- Heavy objects by hand (grip to drag, grip a corner to lift), scrap box handles, carts and chairs.
- Swing doors (fridge, microwave, cupboards, room doors), sliding base doors, box lids by hand.
- Light switches and buttons react to touch; keypads take one press per push.
- VR climbing with real holds, energy and climb-over.
- Broom: sweep by moving your hands, held like a broom.
- ATV: start with the handbrake, hands on the handlebars.
- Typing hands, terminal controls per terminal, main computer power button by touch and a laser on its screen.
- Hand and head collision: push objects and walls.
- Flashlight: holster on the body, beam mode on a held button.

Body, HUD and menus
- Inventory bag on the shoulder and body slots.
- 3D HUD: game notifications shown on screens in the world instead of a flat HUD.
- View overlays on the eyes (damage red).
- VR settings menu in the main menu (left grip + B), every setting saves on change.
- Menu pointer dot and laser for the main menu, inventory and pause menu.
- Sleep view: head turns freely, hands hidden.
- Player body offset, mirrored head turn at computers and seats fixed.
- Cheats: max hunger, max energy, recharge flashlight.

Other
- Game window starts windowed and maximized for clean alt-tab.
- UE4SS / Thunderstore mods load together with VR (r2modman profiles).
- Claude app on an in-game computer screen (experimental).
- Discord Haunt menu pages (the Haunt mod itself is a separate project).
- Performance quick wins and per-script timing.
