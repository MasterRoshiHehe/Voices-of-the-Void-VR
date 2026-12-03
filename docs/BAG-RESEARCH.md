# Shoulder inventory object: bag before backpack (research, 2026-12-01)

Research only, no code changed. Source: decompiled game (dumps/blueprints, dumps/derived/datatables.json, dumps/assets/asset_index.tsv).
"Verified" = read in the game files. "Not traced" = still open.

## 1. What the game has (verified)

### How the player's own inventory works
- `mainPlayer_C.updateEquipment()` (blueprints/main/mainPlayer.txt ~line 7708): starts at **pocket volume 50,000** and **2 hotbar slots**,
  then adds `expandVolume` / `expandHotbar` from every item in the equipment slots (`inventoryComponent_player.slotArray_B`),
  then `inventoryComponent_player.setMaxVolume(...)` and `ui_FLI_inventory.setHotbarCapacity(...)`, then broadcasts
  delegate **`equipmentUpdated(player)`**.
- So the player always has an inventory ("pockets") from the start. Nothing has to be bought to open it.
- Extra space comes from equipment: fanny pack `expandVolume` 50,000 (big fanny pack 100,000), kel jacket `expandHotbar` 8, kel pants 6.
- Equipment slot rules: `list_equipmentSpecials.occupySlotClass` (head, torso, legs, feet, waist, back), checked in
  `inventoryComponent_player.canPutItemInSlot`.

### The backpack (the thing bought later)
- Store row `list_store/backpack`: **150 points**, object `prop_backpack_C`, shop category 4 (containers), size 50.
- `prop_backpack_C : prop_container_C`: its own container, `maxVolume` 100,000, fabric open/close sounds, mesh **`backpack2`**
  (`/Game/meshes/backpack2/backpack2`). Actions: open (E), equip (shift+E or action 12) -> `Add Object To Free Hotbar Slot`.
- `list_equipmentSpecials/backpack`: unique, slot class **`back`**.
- Unlike the fanny pack, the backpack has no `expandVolume`: it does not enlarge the pocket inventory, it is a separate box of storage.
- `prop_backpack1_C` (mesh `backpack1`) is a different, world-placed backpack: locked, set heavy at game start, has a `slapperSummoner`.
  Not the store item; ignore for this feature.

### Bag-like items found
| Item (row name) | Class | Mesh | In store | What it is | Fit as "inventory bag" |
|---|---|---|---|---|---|
| garbBag | `prop_garbageBag_C` | `/Game/meshes/chipsPile/garbageBag` | no (made by bagging trash) | **filled black trash bag**; made when an empty bag is used on a trash pile / garbage clump; breaks back into a garbage clump (breakable, health 50) | **Best match** for "black plastic bag" |
| garbBag_f | `prop_garbBagFold_C` | `garbageBag_fold` | yes, 1 point | empty folded trash bag (single use) | Good: small, could "unfold" when pulled out |
| garbBag_r | `prop_garbBagRoll_C` | `garbageBag_roll` | yes, 16 points | roll of 12 trash bags | No (roll, not a bag) |
| dronesack | `prop_dronesack_C` | `dronesack_detached` | no | the delivery drone's sack (story object, respawns at the drone, "stop destroying the drone sack") | No |
| pasck(_xs/s/m/l) | `prop_pointSack_C` | `moneysacks_sackM` etc. | no | money sacks: using one gives points and destroys it | No (would read as money) |
| fannypack / fannypack_0 | `prop_equipment_fannypack(_big)_C` | - | fannypack 500 points | waist-slot pocket expander | Good for a **hip pouch** later |
| bandage_p, coffee/cement bags, sleeping bags, body bag, punching bag | various | - | - | not storage | No |

- The game also has a **"garbage" container look** in `list_containerAppearances`: open/close sound `impact_bag_Cue`,
  inventory background `inst_invBack_bag`, border `inst_invBord_bag` (textures `tex_invBack_garbagebag`, `tex_inventoryBorder_garbagebag`).
  Which object uses it: not traced. Could give the trash-bag version a matching sound when it opens.

## 2. Proposal: what to show before and after buying

| Player state (from equipment slots) | Object pulled from the shoulder | Why |
|---|---|---|
| no backpack in the `back` slot | **black trash bag** (`garbageBag` mesh, the filled one), plastic rustle `impact_bag_Cue` on open/close | the player only has pockets; a trash bag is the cheap thing everyone has; the game sells them |
| backpack in the `back` slot | **backpack** (`backpack2` mesh, same as the store one), `clothContainerOpen/Close` sounds | matches what the player bought |
| (later) fanny pack in `waist` slot | small pouch at the hip, opens the same pocket inventory | the fanny pack really adds pocket space |

Option to weigh: the folded empty bag (`garbageBag_fold`) on the shoulder that shakes open when pulled. More work (two meshes), nicer feel.

How the mod would switch (follows the game's own logic):
- Listen to `mainPlayer_C.equipmentUpdated` (or hook `updateEquipment`), read `inventoryComponent_player.slotArray_B`, and look for an item
  named `backpack` (the equipment row) in a slot whose class is `back`. Found -> backpack mesh, else trash bag.
- Check once at load too (save may already have a backpack equipped).
- The mesh is only a visual stand-in in the hand; opening it opens the normal player inventory (`inventory` input), so no game data changes.
- Menu: new rows under Hand pickup > Shoulder backpack: "Bag look" = Auto / Always trash bag / Always backpack.

Not traced yet (must check before building):
- How the game opens an **equipped** backpack's own 100,000 storage (inventory screen, or only by opening the prop). Decides whether pulling the
  backpack should open the pocket inventory, the backpack container, or both.
- Whether a backpack only counts when worn in the `back` slot or also when sitting in a hotbar slot (its `equip()` puts it in the hotbar).
- Mesh scale/pivot of `garbageBag` in the hand (needs a look in game).

## 3. How other VR games do inventory

| Pattern | Games (examples) | Good | Bad |
|---|---|---|---|
| Reach over shoulder, pull backpack to the front, hold it open, items in slots/grid | The Walking Dead: Saints & Sinners, Green Hell VR, Into the Radius | very physical; matches your idea | two hands busy while browsing; needs a menu UI anyway for 50+ items |
| Wrist pockets (small items snap into a slot on the wrist) | Half-Life: Alyx | fast, no menu | only 1-2 items |
| Body holsters on hips/chest/back (each spot holds one item) | Boneworks, Bonelab, Blade & Sorcery, H3VR quickbelt | instant, great for tools | few slots; the mod already does this for the hotbar |
| Vest/belt pouches you put items into | Into the Radius, Pavlov | believable | small, fiddly |
| Case/briefcase you grab and open in front | Resident Evil 4 VR (attache case) | clear grid, fits a menu-heavy game | breaks immersion a bit |
| Wrist menu / watch screen | Lone Echo, Population: One, Skyrim VR | no hands needed | least immersive |

Fit for VOTV: shoulder bag (this plan) for the full inventory + the existing hip/body holsters for the hotbar + the shoulder stash
(already built: let go of an object over a shoulder = into inventory). Optional later: a wrist pocket for one small item
(keycard, cassette), and a hip pouch that appears only once the fanny pack is bought.
