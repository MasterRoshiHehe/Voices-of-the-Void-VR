# Game data tables (props, tools, equipment) and hotbar rules

Written 2026-11-30 from the dumps of game build CL-18319896 (`dumps/INDEX.md`). Groundwork only: nothing in the mod
reads these yet. The data itself is the game's, so it stays in the gitignored `dumps/derived/`; only the generator
(`scripts/build-game-tables.py`) and these findings are in git.

## Rebuild the table

From the main folder (`F:\Moddings\VOTV\Claude`), after a game update or on a new PC:

```
.venv\Scripts\python -I F:\Moddings\VOTV\dumps\_scripts\pakread.py "F:\Games\Voices of the Void\VotV\Content\Paks\VotV-WindowsNoEditor.pak" extract "^VotV/Content/main/(datatables|enums)/.*\.uexp$" dumps\_pak
(list the datatables .uasset paths without extension, one per line, into dumps\derived\tables_list.txt)
dotnet dumps\_tools\bpdump\bin\Release\net8.0\bpdump.dll tables dumps\_pak dumps\derived\tables_list.txt dumps\derived\datatables.json
(VotV/Content/main/enums/enum_spawnmenuTabs and enum_toolCategory into dumps\derived\enum_list.txt)
dotnet dumps\_tools\bpdump\bin\Release\net8.0\bpdump.dll props dumps\_pak dumps\derived\enum_list.txt dumps\derived\enums.txt
.venv\Scripts\python -I scripts\build-game-tables.py
```

`bpdump tables` (DataTable rows, field GUID suffixes stripped) and the map/text cases in `props` were added to the
local bpdump on 2026-11-30. `scripts\build-game-tables.py --self-test` checks the parser without game files.

## dumps/derived/game_tables.json

| Key | From | Fields |
|---|---|---|
| `props` (2,651 rows) | `list_props` (the spawn-menu / prop catalogue; `prop_C.propPicker` points here) | `class` (actor class, null = plain `prop_C` with that mesh), `mesh`, `category` (spawn-menu tab: Props, Entities, Food, Tools...), `mass_x` (mass multiplier on the mesh's physics mass), `volume_x` (inventory volume multiplier), `heavy` (dragged, not carried), `can_hold`, `can_collect` (fits in the inventory), `price`, `hidden` |
| `tools` (76) | `props` rows in the Tools tab | hand tools and guns (crowbar, wrench, hammer, welder, guns...) |
| `equipment_slots` (32) | `list_equipmentSpecials` | `slot` (head / torso / legs / feet / back / waist, or none), `group` (one item per group: flashlight, gloves, fullbodysuit), `unique`, `incompatibles` |
| `equipment_classes` (44) | `blueprints/objects/prop_equipment*` | every worn-equipment class |
| `equipment_expand` | CDO defaults of those classes | `expandHotbar` (jacket 8, pants 6), `expandVolume` (fanny pack 50000, big 100000) |

Not in the table: object size and absolute mass. Both come from the static mesh (bounds, body setup); reading them
needs a mesh-bounds pass over `_pak` (not done). At run time `PrimitiveComponent::GetMass` and the actor bounds are
cheaper and always right for the build.

`list_tools` is not equipment: it's the sandbox tool gun's modes (`tool_*_C`, categories Build / Physics / Debug...).

## Hotbar and equipment rules (how the game does it)

Sources: `main/mainPlayer.txt` (`updateEquipment`, `InpActEvt_hotbar_*`, the wheel handler in the ubergraph near
offset BA1C), `umg/test/ui_FreeLayoutInventory.txt` (`setHotbarSelectedIndex`, `setHotbarCapacity`,
`checkHotbarCapacityAndDrop`).

- **Slots and selection.** Hotbar keys are `hotbar_1` .. `hotbar_9` (no `hotbar_0` event in mainPlayer), so 9
  selectable slots, not 10 as `VR-CONTROLS-PLAN.md` §0 says. The wheel steps `hotbarSelectedSlot` by 1 and wraps
  `(slot + 9) % 9`; the `reverseHotbar` setting flips the direction; while E is held (`input_use`) the wheel goes to
  the action menu instead. `setHotbarSelectedIndex` does nothing while Alt is held, an animation plays or an
  interface (computer) is open; otherwise it calls `better_holdItem_mainHand(slotArray_A[slot])` and
  `better_holdItem_offHand(slotArray_A[offhand slot index])`. One of `hotbarSlots` is `uicomp_offhandSlot`.
  For holsters this means: "select slot N" is the whole draw, and the game puts the item in the hand.
- **Capacity is an item count, not a slot count.** `updateEquipment` sets capacity = 2 + the `expandHotbar` of
  every worn item (`inventoryComponent_player.slotArray_B`), so 2 bare, 10 with the jacket, 16 with jacket and
  pants. `checkHotbarCapacityAndDrop` compares the total item amount in the hotbar slots to it and drops items one
  at a time from the last slot down until it fits. A holster model that assumes 9 always-usable slots is wrong
  without the clothes.
- **Inventory volume** = 50000 + the worn items' `expandVolume` (`setMaxVolume`).
- **Worn equipment** lives in `slotArray_B`; `updateEquipment` rebuilds `equipmentTags` / `equipmentNames` and sets
  the `equipped_*` flags by item name: `p_emf` (EMF), `p_gei` (Geiger), `portableMD` (metal detector), `watches`
  and `compass` (HUD clock / compass), flashlight classes, `jetpack`, `fannypack`, `fallboots`, `glasses`,
  `krampushat`, `kelclothes_jacket/pants`, `scuba` (air HUD). Hiking boots change the walkable floor angle
  (55.1 vs 40.1 degrees). Slot conflicts come from `equipment_slots` (`slot`, `group`).
