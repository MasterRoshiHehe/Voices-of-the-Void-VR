# Feature state (one row per feature)

| Feature | State | Where | Next |
|---|---|---|---|
| Multi-action objects (ATV Sit, crates Open, hold-grip action list) | Built 2026-11-30, awaiting headset test | `votv_hand_aim.lua` use lock, menu VR settings > Object actions, survey `docs/MULTI-ACTIONS.md`; branch feature/multi-interaction | User test: hold grip on the ATV, let go = Sit. Then decide fingertip-poke = first action |
| Pickup rework (no floating carry, in-world pull glow, Alyx catch) | Built 2026-11-30, awaiting headset test | `grab.hpp`, `grab_game.hpp`, menu Hand pickup > Pull far objects (+ Catch and carry); branch feature/pickup-rework(-menu) | User test: palm-aim glow, flick and open hand then grip to catch, far grip drops instead of floating. Open: how to move the ATV by hand |
| Menu pointer dot (main menu + inventory) | Inventory dot fix built 2026-11-30, awaiting headset test; main-menu "slightly left" still unproven | `votv_menu_camera.lua` find_host, `src/votv_pointer`; branch feature/menu-pointer | User test: green dot in the inventory; then measure the main-menu offset |
