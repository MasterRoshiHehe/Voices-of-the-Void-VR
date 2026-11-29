# VR hand poses (Blender add-on and JSON format)

Finger poses for the VR hands are authored in Blender, not tuned in game. The add-on lives in
`src/blender-hand-poses/vr_hand_poses/` (MIT). The mod does not read the JSON yet (see Next in STATUS.md).

## Setup

1. Double-click `Export-Hand-Mesh.bat`. It writes `hand-mesh\kerfur_hands.glb` (the Kerfur Omega Kel-skin
   mesh the mod shows as hands, exported from the game's paks with CUE4Parse, source `src/handmesh`) and
   `hand-mesh\vr_hand_poses.zip`. `hand-mesh\` is game-derived and gitignored.
2. Blender 3.6 or newer: Edit > Preferences > Add-ons > Install (4.2+: the dropdown > Install from Disk),
   pick `vr_hand_poses.zip`, tick "VR Hand Poses (VOTV VR)".
3. 3D View > Sidebar (N) > **VR Hands**.

## Use

1. **VR hands**: set Hand mesh to `kerfur_hands.glb`, press Load VR hands. It imports with the glTF
   "Blender" bone heuristic (keeps the file's joint orientations), guesses the mapping from bone names,
   hides everything but the hands and enters Pose Mode. Right / Left picks the hand you work on.
2. **Finger mapping**: one row per finger segment (1 = knuckle, 3 = tip) plus the hand (wrist) bone.
   Click a bone in the viewport and press the arrow next to a slot, or type/search the name. Highlight
   selects a finger's bones so you can see which part of the mesh they move. Copy mapping to other hand
   swaps `_R`/`_L`. A bone can only sit in one slot.
3. **Pose presets**: Add standard set makes open, trigger_touch, trigger, grip, fist, thumb_rest,
   thumb_press, thumbstick, hold_small, hold_large, hold_flashlight for the current hand, all at rest.
   Pick one, Show, rotate the finger bones (R in Pose Mode), Save pose. New from pose saves the current
   pose under a new name. "Used for" says which controller state it is for; Holding object takes an
   object tag (free text). Copy to other hand mirrors a preset across the body's centre plane; check it.
4. **Save for the mod**: Export JSON. Mapping and presets are also stored in the .blend, and Import JSON
   loads a file back.

## Skeleton (from the game dump)

`kerfurOmegaV1_Skeleton` (102 bones). Each hand: `hand_R` / `hand_L` with four digits
`finger_<1..4>_<1..3>_<R|L>` (plus `_end` tips), no `thumb_*` bones. The game does not name which digit is
the thumb, so the auto-fill guess is finger_1 = thumb, 2 = index, 3 = middle, 4 = ring, pinky empty. Check
it with Highlight. Other rigs (UE mannequin `index_01_r`, Blender `index.01.R`) auto-fill by name too.

## JSON format (`votv_hand_poses.json`, format version 1)

```json
{
 "format": "votv-vr-hand-poses", "version": 1,
 "generator": "VR Hand Poses 1.0.0",
 "skeleton": "kerfurOmegaV1_Skeleton",
 "mesh": "kerfur_hands.glb",
 "axes": "ue_component: Blender world with Y mirrored; quat [x,y,z,w]; positions cm",
 "mapping": {
  "R": {"hand": "hand_R", "thumb": ["finger_1_1_R", "finger_1_2_R", "finger_1_3_R"],
        "index": [...], "middle": [...], "ring": [...], "pinky": ["", "", ""]},
  "L": {...}
 },
 "rest": {"finger_2_1_R": {"parent": "hand_R", "head": [x, y, z]}},
 "presets": [
  {"name": "trigger", "side": "R", "binding": "trigger", "object_tag": "", "note": "",
   "bones": {"finger_2_1_R": {"delta": [x, y, z, w], "blender_local": [w, x, y, z]}}}
 ]
}
```

- `mapping`: per hand, the hand bone and three bone names per finger (knuckle to tip); `""` = unmapped.
- `binding`: `none`, `open`, `trigger_touch`, `trigger`, `grip`, `grip_trigger`, `thumb_rest`,
  `thumb_press`, `thumbstick`, `hold` (with `object_tag`).
- `rest.head`: each mapped bone's rest position in UE component space (cm). The mod compares one of these
  with `GetBoneLocationByName` at the reference pose to confirm the axis convention before using deltas.
- `delta` (what the mod uses): the bone's rotation change from the reference pose, **in component space**,
  UE axes, quaternion `[x, y, z, w]`, cumulative (includes its parents' bend). Computed with every other bone
  at rest, so the hand bone never moves. Independent of how Blender rolled the bones on import.
  Apply per bone: `target_cs = handNow_cs * inverse(handRef_cs) * delta * ref_cs(bone)`, where `ref_cs` is
  the bone's reference component rotation and `handNow/handRef` are the hand bone's current and reference
  component rotations. Blend presets by slerping `delta` from identity (or between two presets).
- `blender_local`: the pose-bone quaternion `[w, x, y, z]` in Blender's bone space, only for re-importing
  into the add-on.
- Axis conversion: CUE4Parse writes glTF (UE x, y, z -> glTF x, z, y), Blender's importer turns that Z-up,
  so Blender world = UE component space with Y mirrored. Vectors `(x, -y, z) * 100`, quaternions
  `(-x, y, -z, w)`.

## PolyOne hands (in game, 2026-11-29)

The in-game hands are PolyOne Studio's "Free Pack - VR Hands (Rigged)" (CC-BY 4.0, credits in README).
`src/handmesh/polyone_convert.py` turns the FBX into `scripts/votv_hand_mesh.txt`; `votv_controls.dll`
(`hand_mesh.hpp`) builds each hand as a ProceduralMeshComponent that `votv_hands.lua` spawns
(`hands_style=4`) and skins it every frame. Default poses are built in (no Blender needed): relaxed open hand,
trigger curls the index, grip curls middle/ring/pinky and half the thumb, A/B/X/Y or stick click press the thumb.
Tuning in `votv_controls.txt`: `handsp_relax`, `handsp_trigger`, `handsp_grip`, `handsp_thumb_press`,
`handsp_thumb_grip`, `handsp_speed`; placement `handsp_x/y/z/pitch/yaw/roll`. Thumb buttons come from UEVR's
per-hand actions (A/B right, X/Y left; `handsp_thumb_src=1` falls back to the pad bit masks
`handsp_thumb_bits_r/l`); each change is logged as `hands: thumb press L=.. R=..`.
Flashlight grip (light on, left hand): absolute joint angles `handsp_hold_<thumb|index|middle|ring|pinky>=a,b,c`
(knuckle to tip, degrees) and `handsp_hold_thumb_swing=z,x`, fitted around the game's flashlight with
`src/handmesh/grip_fit`; placement `flash_hold_x/y/z`, `flash_hold_tilt`, `flash_hold_beam`, `flash_model_x`. The Blender add-on auto-maps
the PolyOne bones (`J_Right_HandIndex1` ...) when you load `Hands VR.fbx`; reading its JSON presets in game is
still to do.
