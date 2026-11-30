# Objects with several actions (multi-action survey)

Built 2026-11-30 from the decompiled Blueprints (`dumps/blueprints`, every class with `getActionOptions`, 286 classes). Thread "Integrate multi-action objects like ATV and crates", branch `feature/multi-interaction`. Raw table: `runs/multi_actions_survey.tsv` on the dev PC (not in git).

## How the flat game does it

- **Tap E** on a loose physics object = Grab (physics carry, `useAction` -> `pickupObject`); on a fixed object = its use (`player_use`). The ATV is a physics Pawn, so a tap drags it.
- **Hold E** for `holdDelay` (0.2 s, settings 0.25 s) = the action list (`timeUseTimer` -> `buildActionList` -> `getActionOptions` on `lookAtActor`). Mouse wheel scrolls it; **releasing E** runs the lit entry (`releaseEtoUse`, default on) via `useSelectedAction` -> `actionOptionIndex(enum)` or `actionName(string)`. One entry only: release runs it.
- **R** = pick up into the hand (press) / into the inventory (hold), swapped by a setting.
- Action names come from `enum_interactionActions`: 0 Grab, 1 Hold, 2 Collect, 3 Put, 4 Use, 5 Toggle, 6 Pat, 7 Take, 8 Activate, 9 Sit, 10 Open, 11 Close, 12 Equip, 13 Create, 14 Edit. Some objects use their own strings instead (ATV `sit`/`upgrades`).
- So every loose prop with a Use entry is already a two-action object: tap = grab/move, hold = use (crate/box `Use` = open).

## ATV

- Main body list: **Sit**, **Upgrades** (`actionName` strings). Radio: Use. Container (rear box): Use. Spare tire: Take. Wheels and tire sockets: no list (handled by held tools).
- Sit (ATV ubergraph at `actionName` "sit") refuses with a hint when: holding something in `holdingActor_main`/`_offHand` ("Cannot drive while holding an object"), falling faster than 800, or anything overlapping `playerHit` ("Cannot get on"). Then it possesses the ATV. `player_use` is empty, so Sit is only reachable through the hold-E list.
- VR failure (run 2026-11-30_19-35-25): grip taps on the ATV were 0.12-0.18 s (= Grab, the floating drag). The one 0.99 s hold (19:48:58) lost the target: `lookAtActor` went ATV -> none 0.21 s after E down, before the 0.2-0.25 s list timer, because the hand ray moves while the grip is squeezed. Fix in this branch: the use lock in `votv_hand_aim.lua` (below).

## Objects with two or more listed actions (40)

Loose = physics prop (tap E also grabs it, so it has one more action than listed).

| Class | Actions in the list | Loose |
|---|---|---|
| ATV | Take, Use, sit, upgrades |  |
| bed_bunkMattress | Use, Take |  |
| coordRadarDish | Grab, Use |  |
| drone | Use, Take |  |
| droneConsole | Close, Open, Use |  |
| faucet | Take, Toggle |  |
| generator | Grab, Use |  |
| kerfurOmega | Turn_off, Follow, Idle, Patrol, Fix_servers, Get_reports, Fix_transformers, Take_object, Pat |  |
| laptop | Activate, Use |  |
| p_kerfus | Activate, Use, Pat | yes |
| portablePcTop | Use, Close |  |
| poster | Take, Use |  |
| prop_backpack | Use, Equip | yes |
| prop_batteryCharger | Grab, Hold, Collect, Use | yes |
| prop_bbq | Take, Use | yes |
| prop_butterchurn | Use, Take | yes |
| prop_cookingPad | Activate, Toggle | yes |
| prop_deskLamp | Use, Toggle | yes |
| prop_dingus | Pat, Toggle | yes |
| prop_equipment_scuba | Equip, Use | yes |
| prop_kerfurOmega_col | Activate, Edit | yes |
| prop_micRepeater | Use, Toggle, Activate, Close, Create | yes |
| prop_microwave | Use, Activate | yes |
| prop_pizza | Close, Use, Open | yes |
| prop_portablePc | Open, Use, Close | yes |
| prop_poseableMannequin | Take, Toggle | yes |
| prop_rdrone | Activate, Toggle | yes |
| prop_roomba | Toggle, Use | yes |
| prop_signalSender | Activate, Use | yes |
| prop_spotlightHead | Use, use, rotateUp, rotateDown | yes |
| prop_tableclock | Toggle, Use | yes |
| prop_treasureChest | Take, Use | yes |
| prop_vending | Take, Use | yes |
| prop_vidcam | Use, Take | yes |
| prop_vidcamTripod | rotY+, rotY-, rotZ+, rotZ-, rotX+, rotX-, grab | yes |
| prop_workbench | Grab, craft, use | yes |
| radiotower | Grab, Use |  |
| rug | Take, Use |  |
| sleepingbagWrap | Use, Take |  |
| sticker | Put, Take |  |

## Loose props with one listed action (103): tap = grab, hold = this action

- **Activate**: prop_camera_bad, prop_generatorP, prop_kerfurOmega, prop_kerfurOmega_col_gamer
- **Edit**: prop_winder
- **Equip**: prop_equipment
- **Grab**: prop_microwaveDoor, prop_torchHolder
- **Pat**: prop_unwiseArir
- **Take**: prop_discBox, prop_dynamiteBox, prop_floppyBox, prop_wallAttachable
- **Toggle**: combineHarvester, prop_cablecomponent, prop_mdetect, prop_smokeDetec, prop_towerreceiver, prop_wireComponent_switch
- **Use**: 3dPrinterAnim, bed, prop_3cats, prop_arcade, prop_arirGun, prop_arirLamp, prop_arirPhone, prop_bandageBag, prop_batts, prop_beacon, prop_biotoilet, prop_bloodPipe, prop_bombbox, prop_boolsavetest, prop_box, prop_breadmold_bread, prop_bucket, prop_burgerHallucinate, prop_calculator, prop_cancermeds, prop_cannedFood, prop_cockroachNest, prop_coffeeMaker, prop_coffeevending, prop_container, prop_container_brickstack, prop_controllerVibroTest, prop_cookietray, prop_donut, prop_doughball, prop_driveRack, prop_dronesack, prop_duc, prop_flag, prop_floorlamp, prop_focusTest, prop_food, prop_food_mre, prop_food_shrimp, prop_garbageBin, prop_garbageBin2, prop_gdetec, prop_glowstick_col, prop_igp, prop_jar_honey, prop_lamp, prop_lightIntWall1, prop_mailbox, prop_medkit, prop_medkit_pack, prop_miner, prop_minioven, prop_newInventoryTest, prop_notebook, prop_picture_h, prop_pizza_nobox, prop_pointSack, prop_popcorn, prop_pumpkinpie, prop_radio_internet, prop_reelbox, prop_rug, prop_safeDoor, prop_saltLamp, prop_sauce, prop_scareTest, prop_skypiece, prop_sleepingbag, prop_sleeppills, prop_snack, prop_snowballRoll, prop_spookyPumpkin, prop_thiccfus, prop_toiletPaperRoll, prop_torch, prop_tv2, prop_tv_plasma, prop_ubaitBox, prop_vaccine, prop_varg, prop_watoy, prop_wireComponent_button, relativeField, woodchipper

## Fixed objects with one action (66): tap = that action

- **Enter**: area_transition
- **Grab**: printedObject, wisp_b
- **Open**: evilbook
- **Take**: baocoin, candle, ceilingstars, destroyedTapedoor, eriePlushLive, jumperCable, portal_phys_tapedoor, pryingCrowbar, xmaslight
- **Toggle**: conveyor_2x2, conveyor_turnR_2, prop_shower, sink
- **Use**: analogDScreenTest, atm, bed_m, buttons, cargoLift, cockroachMaster, cord, cremator, cubemapRenderer, devCampfire, dirthole_rake, door, doorbell, goopdoor, groundHose, growingPlant, halloweenPumpkin, hallwayDoor, hook, keyhole, kitchen, ladder, lightswitch, locker, lstskl, murderKerfuroDig, panel_radar, panel_SATconsole, panelBase, passwordLock, powerControl, punchingBag, rope_broken, serverBox, signalDriveEraser, sitBox, skl, telescope, testPawnChar, toilet, transformerMGPanel, trigger_button, trigger_buttonBox, trigger_valvePipe, tutorialHint, wallunit_tapes, warpbox, winerack, wire

## VR scheme (proposal, consistent with the controls decisions of PR #10)

1. **Grip on an object = the physical action** (grab, carry, push; doors per the physical-doors work). Same as decision 1C/2C/5B.
2. **Hold grip still for a moment = the game's own action list** (decision 3B: round menu at the hand later; for now the game's list). Right stick up/down scrolls, letting go runs the lit entry. Use lock keeps the list on the object (done in this branch).
3. **Fingertip poke (point pose) on an object = its first listed action** (open a crate, switch a lamp, sit on the ATV), by calling the game's own `actionOptionIndex` / `actionName` with the touched component. Not built yet: needs the user's OK.
4. Object-specific physical versions later (ATV: grab both handlebars = Sit; pizza box/laptop lid: lift to open), one per build.
