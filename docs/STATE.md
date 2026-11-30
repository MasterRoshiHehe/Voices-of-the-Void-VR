# Feature state

One row per feature thread. Update your row when the task ends. Details and evidence: `STATUS.md` (log, newest
first). "Not run in game" = built and host-tested only. Rows dated before 2026-11-30 were filled in from STATUS.md
and the branch list on 2026-11-30 (groundwork thread).

| Feature | Branch | State | Updated | Notes |
|---|---|---|---|---|
| VR core: UEVR 1.05 + profile, OpenXR (VD) and SteamVR launchers | merged (repo-setup, runtime-compat) | in dev, played | 2026-11-27 | Playable on OpenXR; known OpenXR quit crash 0xc0000409 (crash ledger) |
| Main menu flat 2D + laser pointer | merged (menu-laser*); vd-laser-menu unmerged | in dev | 2026-11-27 | Pointer clicks press menu buttons (run 02:13); `-LateInject` variant unmerged |
| Motion controllers plugin (votv_controls.dll, button map CONTROLS.md §7) | merged (motion-controllers, controls-fix1..22) | in dev, played | 2026-11-27 | Buttons reach the game (run 01:40) |
| Hand ray aim (look/use ray from the right hand) | merged | in dev | 2026-11-27 | votv_hand_aim.lua |
| VR hands (PolyOne hands, skin, poses, finger touch) | merged (polyone-hands, hand-skin, hand-game-poses, finger-touch*) | in dev | 2026-11-29 | Skin not checked in headset |
| Flashlight: holster, stick-click toggle, lit lens, glow | merged (flashlight-*) | in dev, holster confirmed | 2026-11-29 | Hands not lit by the beam: open issue |
| In-headset settings menu (MOD MENU) | merged (vr-settings-menu-1..6) | in dev | 2026-11-29 | Panel side untested in headset |
| Head pose | merged (head-pose) | in dev | 2026-11-29 | head_pose_test |
| Debug marks | merged (marks-files, marks-vrframe*); mark-system unmerged | in dev | 2026-11-27 | Mark test waiting on the user |
| Esc menu / HUD resolution | merged (esc-menu-hud) | in dev | 2026-11-29 | vr_ui_res off (freeze fix) |
| Inventory pointer (laser on UEVR's UI layer) | merged (inventory-pointer) | in dev, not run in game | 2026-11-29 | |
| Computer view head yaw mirror | merged (computer-view-mirror) | in dev, not run in game | 2026-11-29 | |
| Typing hands (real keyboard at the in-game PC) | merged (typing-*) | in dev | 2026-11-29 | Controller movement no longer ends typing (run 20:07) |
| Hand pickup + Alyx pull, grip spots | merged (hand-pickup) | in dev, not run in game | 2026-11-29 | grab_test |
| Player body offset | merged (body-offset) | in dev, not run in game | 2026-11-30 | |
| Game internals reference (dumps/) | merged (game-internals, internals-reference) | done | 2026-11-27 | Local only, gitignored |
| Blender hand poses add-on | merged (blender-hand-poses) | in dev | 2026-11-29 | |
| Graphics comfort | feature/vr-graphics-comfort | suspended by user | 2026-11-27 | unmerged |
| VR controls plan (holsters, actions needing VR controls, 14 decisions) | claude/project-thread-0l7nwl | PR #10, decisions recorded | 2026-11-30 | docs/VR-CONTROLS-PLAN.md §5. User: 1C, 2C, 3B now/C later, 4A now/B later, 5B both hands carry, 6A+C touch wins then ray then pull, 7 pinned (user tests), 8B (C maybe later), 9 redo map once, 10B hip follows body, 11C, 13 walls stop hands and objects, 14C later. Open: 12 (user tests). Hotbar = 9 slots. |
| Dev tools integration | feature/tools-integration | PR into dev | 2026-11-29 | docs/TOOLS.md; graphify soft hooks in .claude/settings.json; graphify-out/ gitignored. Open (need user OK): claude-mem has no `claude` CLI on PATH (observations not summarised) and keys memory per folder name, so each clone gets separate memory (fix: `CLAUDE_MEM_PROJECT_NAME_SOURCE=git-remote` in `~/.claude-mem/settings.json`). |
| Overnight groundwork (dormant) | feature/groundwork | PR into dev, not merged | 2026-11-30 | Contains tools-integration. Not used by the plugin: body.hpp (hip/body yaw + holster zones), radial.hpp (hold-E radial), gestures.hpp (swing/dig/scrub/near-head); groundwork_test PASS. scripts/build-game-tables.py -> dumps/derived/game_tables.json (local). Docs: GAME-DATA-TABLES.md (hotbar = 9 slots, capacity = item count 2 + clothes), BUTTON-MAP-DRAFT.md (draft, needs user decisions). |
| Shoulder backpack (let go over a shoulder = into the inventory) | feature/shoulder-backpack | PR into dev, not run in game | 2026-11-30 | Built on feature/groundwork (body.hpp). Uses the game's collect: playerTryToCollect, else addObjectToInventory. Menu: Hand pickup > Shoulder backpack. Only the use hand (pickup is one-handed today). |
| Tear packets open with both hands (MRE, medkit pack) | Built 2026-11-30, awaiting headset test | `tear.hpp`, `tear_game.hpp`, menu VR settings > Tearing packets; branch feature/tear-open | User test: hold an MRE, grip it with the other hand, pull apart ~1 s. Next: hold-to-mouth tear, box/lid opening (survey in thread) |
| Multi-action objects (ATV Sit, crates Open, hold-grip action list) | feature/multi-interaction | built, awaiting headset test | 2026-11-30 | `votv_hand_aim.lua` use lock, menu VR settings > Object actions, survey `docs/MULTI-ACTIONS.md`. Next: user test: hold grip on the ATV, let go = Sit. Then decide fingertip-poke = first action |
| Pickup rework (no floating carry, in-world pull glow, Alyx catch) | feature/pickup-rework(-menu) | built, awaiting headset test | 2026-11-30 | `grab.hpp`, `grab_game.hpp`, menu Hand pickup > Pull far objects (+ Catch and carry). Next: user test: palm-aim glow, flick and open hand then grip to catch, far grip drops instead of floating. Open: how to move the ATV by hand |
| World notes (held note's page printed on the paper) | feature/world-notes | build 1, awaiting headset test | 2026-11-30 | `notes.hpp`, `notes_game.hpp`, notes_test. Game's own way: mat_paperDraw + canvas render target (prop_paper_drawable), font_note. Menu VR settings > Notes. Next (build 2): page flipping, reading menu off for uneditable notes. |
| Menu pointer dot (main menu + inventory) | feature/menu-pointer | PR #24, awaiting headset test | 2026-11-30 | Inventory dot: cache the live inventory widget; main-menu "slightly left" unproven |
| Pause menu: laser cursor + screen stays put | fix/pause-menu | built, awaiting headset test | 2026-11-30 | Pointer + green dot on the pause menu (ui_menu_C); game aim while a cursor screen is open (ctl_ui_still, Game HUD and pause menu page). Contains PR #24 |
| Menu placement + cursor offsets | feature/menu-offsets | built, awaiting headset test | 2026-11-30 | Main menu own UEVR screen placement (mm_ui_*, applied while the 2D screen is on, HUD values restored after); cursor X/Y offsets for main menu (ptr_menu_cursor_*) and pause menu/inventory (ptr_game_cursor_*); click paths in docs/MENU-PATHS.md |
| Eating (food to the mouth = a bite) | feature/eating | built, awaiting headset test | 2026-11-30 | `eat.hpp`, `eat_game.hpp`, eat_test. Game's own eat: actionOptionIndex(Use=4) on the carried food (prop_food_C etc.), one bite per eat_bite_ms while within eat_mouth_cm of the mouth; drops before the last bite (game doesn't release destroyed carries). Menu VR settings > Eating. Next: user test; canned food may need opening first |
| Either hand + both hands (grab and pull with either hand, two-hand hold, swap hands) | feature/both-hands | built, awaiting headset test | 2026-11-30 | `grab_game.hpp` (machine follows the hand that pressed; second hand joins the held object), `grab.hpp` two_frame. One carry in the game (mainPlayer_C.grabHandle), so both hands share one object. Menu Hand pickup > Both hands. Left-hand carry and pull aim the look ray at the target (lua ray is the right controller). Next: user test |
