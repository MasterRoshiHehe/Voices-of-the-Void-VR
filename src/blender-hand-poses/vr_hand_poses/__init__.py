# VR Hand Poses: Blender add-on for the Voices of the Void VR mod.
# Loads the VR hand mesh (Kerfur Omega Kel-skin, exported locally by Export-Hand-Mesh.bat), lets you map
# which bones are which finger segment, author named pose presets per hand, and export everything as JSON
# for the mod (format: docs/HAND-POSES.md). MIT, part of github.com/MasterRoshiHehe/Voices-of-the-Void-VR.

bl_info = {
    "name": "VR Hand Poses (VOTV VR)",
    "author": "Voices of the Void VR mod",
    "version": (1, 0, 0),
    "blender": (3, 6, 0),
    "location": "3D View > Sidebar (N) > VR Hands",
    "description": "Map VR hand fingers, author pose presets, export them for the VOTV VR mod",
    "category": "Animation",
}

import json
import os
import re

import bpy
from bpy.props import (BoolProperty, CollectionProperty, EnumProperty, FloatVectorProperty, IntProperty,
                       PointerProperty, StringProperty)
from mathutils import Matrix, Quaternion

FORMAT = "votv-vr-hand-poses"
FORMAT_VERSION = 1
FINGERS = ("thumb", "index", "middle", "ring", "pinky")
SEGMENTS = (1, 2, 3)
SIDES = (("R", "Right", "Right hand"), ("L", "Left", "Left hand"))
MASK_GROUP = "VRHP_hands"
MASK_MOD = "VRHP hands only"

# Kerfur Omega (kerfurOmegaV1_Skeleton, checked in the game's skeleton dump): hand_R/L with four digits
# finger_<1..4>_<1..3>_<R|L> and no thumb_* bones. Which digit is the thumb is not named, so this is only a
# starting guess (finger_1 = thumb): check it with "Highlight" and fix it in the mapping.
KERFUR_DEFAULT = {"thumb": 1, "index": 2, "middle": 3, "ring": 4, "pinky": None}

BINDINGS = (
    ("none", "None", "Not tied to a controller state"),
    ("open", "Open / rest", "No buttons touched"),
    ("trigger_touch", "Trigger touch", "Finger resting on the trigger"),
    ("trigger", "Trigger pressed", "Trigger fully pressed"),
    ("grip", "Grip pressed", "Grip fully pressed"),
    ("grip_trigger", "Grip + trigger", "Both pressed (fist)"),
    ("thumb_rest", "Thumb rest", "Thumb on the thumb rest / face, not pressing"),
    ("thumb_press", "Face button", "Thumb pressing A/B/X/Y"),
    ("thumbstick", "Thumbstick", "Thumb on the stick"),
    ("hold", "Holding object", "Used while holding an object (see object tag)"),
)

STANDARD_PRESETS = (
    ("open", "open", ""), ("trigger_touch", "trigger_touch", ""), ("trigger", "trigger", ""),
    ("grip", "grip", ""), ("fist", "grip_trigger", ""), ("thumb_rest", "thumb_rest", ""),
    ("thumb_press", "thumb_press", ""), ("thumbstick", "thumbstick", ""),
    ("hold_small", "hold", "small"), ("hold_large", "hold", "large"), ("hold_flashlight", "hold", "flashlight"),
)


# ---------------------------------------------------------------- properties

def _handmap_annotations():
    ann = {"hand": StringProperty(name="Hand", description="Hand (wrist) bone; presets never move it")}
    for f in FINGERS:
        for s in SEGMENTS:
            ann[f"{f}_{s}"] = StringProperty(name=f"{f.title()} {s}",
                                             description=f"{f.title()} segment {s} (1 = knuckle, 3 = tip)")
    return ann


VRHP_HandMap = type("VRHP_HandMap", (bpy.types.PropertyGroup,), {"__annotations__": _handmap_annotations()})


class VRHP_BoneRot(bpy.types.PropertyGroup):
    rot: FloatVectorProperty(name="Rotation", size=4, default=(1.0, 0.0, 0.0, 0.0),
                             description="Blender bone-space rotation (w, x, y, z), as in Pose Mode")


class VRHP_Preset(bpy.types.PropertyGroup):
    name: StringProperty(name="Name", default="pose")
    side: EnumProperty(name="Hand", items=SIDES, default="R")
    binding: EnumProperty(name="Used for", items=BINDINGS, default="none",
                          description="Controller state the mod should use this pose for")
    object_tag: StringProperty(name="Object tag", description="For 'Holding object': which object type (free text)")
    note: StringProperty(name="Note")
    bones: CollectionProperty(type=VRHP_BoneRot)


def _armature_poll(self, obj):
    return obj.type == 'ARMATURE'


def _hands_only_update(self, context):
    set_hands_only(context, self.hands_only)


class VRHP_Settings(bpy.types.PropertyGroup):
    mesh_path: StringProperty(name="Hand mesh", subtype='FILE_PATH',
                              description="kerfur_hands.glb from Export-Hand-Mesh.bat (also .gltf/.fbx/.psk)")
    armature: PointerProperty(name="Armature", type=bpy.types.Object, poll=_armature_poll)
    side: EnumProperty(name="Hand", items=SIDES, default="R")
    hands_only: BoolProperty(name="Show hands only", default=True, update=_hands_only_update,
                             description="Hide every vertex not weighted to the hand and finger bones")
    map_R: PointerProperty(type=VRHP_HandMap)
    map_L: PointerProperty(type=VRHP_HandMap)
    presets: CollectionProperty(type=VRHP_Preset)
    preset_index: IntProperty(default=0)
    json_path: StringProperty(name="JSON file", subtype='FILE_PATH', default="//votv_hand_poses.json")
    skeleton: StringProperty(name="Skeleton", default="kerfurOmegaV1_Skeleton",
                             description="Name written to the JSON so the mod can check it matches")


def S(context):
    return context.scene.vrhp


def hand_map(st, side):
    return st.map_R if side == "R" else st.map_L


def mapped_bones(st, side, include_hand=False):
    m = hand_map(st, side)
    out = [m.hand] if include_hand and m.hand else []
    for f in FINGERS:
        for s in SEGMENTS:
            b = getattr(m, f"{f}_{s}")
            if b:
                out.append(b)
    return out


def get_arm(context):
    arm = S(context).armature
    if arm is None or arm.name not in context.scene.objects:
        return None
    return arm


def ensure_pose_mode(context, arm):
    if context.object is not arm or context.mode != 'POSE':
        if context.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        for o in context.view_layer.objects:
            o.select_set(False)
        arm.hide_set(False)
        arm.select_set(True)
        context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode='POSE')


# ---------------------------------------------------------------- mapping

def autofill(st, arm, side):
    names = {b.name for b in arm.data.bones}
    lower = {n.lower(): n for n in names}
    m = hand_map(st, side)
    sl = side.lower()

    def find(*cands):
        for c in cands:
            if c.lower() in lower:
                return lower[c.lower()]
        return ""

    word = 'Right' if side == 'R' else 'Left'
    m.hand = find(f"hand_{side}", f"hand_{sl}", f"hand.{side}", f"hand.{sl}", f"{word}Hand", f"J_{word}_Hand")
    kerfur = any(re.fullmatch(rf"finger_\d_\d_{side}", n) for n in names)
    for f in FINGERS:
        for s in SEGMENTS:
            if kerfur:
                d = KERFUR_DEFAULT[f]
                b = find(f"finger_{d}_{s}_{side}") if d else ""
            else:  # UE mannequin / common rigs
                b = find(f"J_{word}_Hand{f.title()}{s}",  # PolyOne Studio VR hands
                         f"{f}_0{s}_{sl}", f"{f}_0{s}_{side}", f"{f}_{s}_{side}", f"{f}{s}_{side}",
                         f"{f}.0{s}.{side}", f"{f}.{s}.{side}")
            setattr(m, f"{f}_{s}", b)
    return kerfur


def swap_side(name):
    for a, b in (("_R", "_L"), ("_L", "_R"), ("_r", "_l"), ("_l", "_r"), (".R", ".L"), (".L", ".R")):
        if name.endswith(a):
            return name[: -len(a)] + b
    return name.replace("Right", "\0").replace("Left", "Right").replace("\0", "Left")


# ---------------------------------------------------------------- hands-only mask

def hand_bone_set(st, arm):
    out = set()
    for side, _, _ in SIDES:
        h = hand_map(st, side).hand
        if h and h in arm.data.bones:
            b = arm.data.bones[h]
            out.add(b.name)
            out.update(c.name for c in b.children_recursive)
        out.update(mapped_bones(st, side))
    return out


def arm_meshes(arm):
    return [o for o in bpy.data.objects if o.type == 'MESH' and
            (o.parent is arm or any(md.type == 'ARMATURE' and md.object is arm for md in o.modifiers))]


def build_mask(context):
    st, arm = S(context), get_arm(context)
    if arm is None:
        return 0
    bones = hand_bone_set(st, arm)
    n = 0
    for ob in arm_meshes(arm):
        src = [g.index for g in ob.vertex_groups if g.name in bones]
        vg = ob.vertex_groups.get(MASK_GROUP) or ob.vertex_groups.new(name=MASK_GROUP)
        keep = []
        for v in ob.data.vertices:
            w = sum(g.weight for g in v.groups if g.group in src)
            if w > 0.05:
                keep.append(v.index)
        vg.remove(list(range(len(ob.data.vertices))))
        if keep:
            vg.add(keep, 1.0, 'REPLACE')
        md = ob.modifiers.get(MASK_MOD) or ob.modifiers.new(MASK_MOD, 'MASK')
        md.vertex_group = MASK_GROUP
        md.show_viewport = md.show_render = st.hands_only
        n += len(keep)
    return n


def set_hands_only(context, on):
    arm = get_arm(context)
    if arm is None:
        return
    for ob in arm_meshes(arm):
        md = ob.modifiers.get(MASK_MOD)
        if md:
            md.show_viewport = md.show_render = on


# ---------------------------------------------------------------- pose helpers

def read_pose(arm, bones):
    return {b: arm.pose.bones[b].matrix_basis.to_quaternion() for b in bones if b in arm.pose.bones}


def apply_rots(arm, rots):
    for b, q in rots.items():
        pb = arm.pose.bones.get(b)
        if pb is None:
            continue
        pb.rotation_mode = 'QUATERNION'
        pb.rotation_quaternion = q


def preset_rots(p):
    return {br.name: Quaternion(br.rot) for br in p.bones}


def store_rots(p, rots):
    p.bones.clear()
    for b, q in rots.items():
        br = p.bones.add()
        br.name = b
        br.rot = (q.w, q.x, q.y, q.z)


def active_preset(st):
    if 0 <= st.preset_index < len(st.presets):
        return st.presets[st.preset_index]
    return None


def bl_to_ue_quat(q):
    # Blender world (imported glTF, right-handed Z-up) -> UE component space (left-handed Z-up) = mirror Y.
    return [-q.x, q.y, -q.z, q.w]


def bl_to_ue_vec(v, scale):
    return [v.x * scale, -v.y * scale, v.z * scale]


def rot3(m):
    return m.to_3x3().normalized()


# ---------------------------------------------------------------- operators

class VRHP_OT_load_hands(bpy.types.Operator):
    bl_idname = "vrhp.load_hands"
    bl_label = "Load VR hands"
    bl_description = "Import the hand mesh, map the fingers by name and show only the hands"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st = S(context)
        path = bpy.path.abspath(st.mesh_path)
        if not path or not os.path.isfile(path):
            self.report({'ERROR'}, "Set 'Hand mesh' to kerfur_hands.glb (run Export-Hand-Mesh.bat in the mod folder first)")
            return {'CANCELLED'}
        if context.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        before = set(bpy.data.objects)
        ext = os.path.splitext(path)[1].lower()
        try:
            if ext in (".glb", ".gltf"):
                # BLENDER heuristic keeps the file's own joint orientations (no bone re-rolling).
                bpy.ops.import_scene.gltf(filepath=path, bone_heuristic='BLENDER')
            elif ext == ".fbx":
                bpy.ops.import_scene.fbx(filepath=path)
            elif ext in (".psk", ".pskx"):
                if not hasattr(bpy.ops.import_scene, "psk"):
                    self.report({'ERROR'}, "No .psk importer installed; use the .glb instead")
                    return {'CANCELLED'}
                bpy.ops.import_scene.psk(filepath=path)
            else:
                self.report({'ERROR'}, f"Unsupported file type {ext}")
                return {'CANCELLED'}
        except Exception as e:  # importer errors are user-facing
            self.report({'ERROR'}, f"Import failed: {e}")
            return {'CANCELLED'}
        new = [o for o in bpy.data.objects if o not in before]
        arms = [o for o in new if o.type == 'ARMATURE']
        if not arms:
            self.report({'ERROR'}, "The file has no armature")
            return {'CANCELLED'}
        arm = max(arms, key=lambda a: len(a.data.bones))
        normalize_rig(context, arm, [o for o in new if o.type == 'MESH' and o.data.users <= 1 and not arm_meshes_has(arm, o)],
                      bake=ext in (".glb", ".gltf"))
        st.armature = arm
        return finish_setup(self, context, arm)


def arm_meshes_has(arm, ob):
    return ob in arm_meshes(arm)


def normalize_rig(context, arm, stray, bake=True):
    """Make the imported rig easy to pose. CUE4Parse's glTF keeps the UE reference pose's 100x scale on the root
    bone, so the rest skeleton is tiny (hand_R at 1.5 cm) while the skinned mesh is full size, and the importer
    gives every bone a large Icosphere shape. Bake the reference pose into the rest pose (mesh deformed first, so
    it stays put), drop the bone shapes, and give bones lengths that fit the hand."""
    if context.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    if not bake:  # FBX (PolyOne hands): the file's pose is just a demo pose; rest = bind pose, keep it
        for pb in arm.pose.bones:
            pb.custom_shape = None
            pb.matrix_basis = Matrix()
        arm.show_in_front = True
        context.view_layer.update()
        return
    # 1. Freeze the meshes in their current (reference-pose) shape.
    for ob in arm_meshes(arm):
        if ob.data.shape_keys:
            ob.shape_key_clear()  # morph targets are not needed for hand poses
        for md in [m for m in ob.modifiers if m.type == 'ARMATURE' and m.object is arm]:
            name = md.name
            with context.temp_override(object=ob, active_object=ob, selected_objects=[ob]):
                bpy.ops.object.modifier_apply(modifier=name)
            nm = ob.modifiers.new(name, 'ARMATURE')
            nm.object = arm
            while ob.modifiers[0] != nm:
                with context.temp_override(object=ob, active_object=ob):
                    bpy.ops.object.modifier_move_up(modifier=nm.name)
    # 2. Current pose becomes the rest pose.
    for o in context.view_layer.objects:
        o.select_set(False)
    arm.select_set(True)
    context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='POSE')
    bpy.ops.pose.select_all(action='SELECT')
    bpy.ops.pose.armature_apply(selected=False)
    for pb in arm.pose.bones:
        pb.custom_shape = None
        pb.matrix_basis = Matrix()
    bpy.ops.object.mode_set(mode='OBJECT')
    for o in stray:  # the importer's bone-shape Icosphere
        if o.name in bpy.data.objects and not any(pb.custom_shape is o for pb in arm.pose.bones):
            bpy.data.objects.remove(o)
    # 3. Bone lengths: reach the first child; tips get 60 % of their parent. Direction and roll are kept.
    bpy.ops.object.mode_set(mode='EDIT')
    ebs = arm.data.edit_bones
    for eb in ebs:
        eb.use_connect = False  # so a parent's new length never drags its child
    order = sorted(ebs, key=lambda e: len(e.parent_recursive))
    for eb in order:
        kids = [c for c in eb.children if (c.head - eb.head).length > 1e-5]
        if kids:
            ln = min((c.head - eb.head).length for c in kids)
        elif eb.parent is not None:
            ln = eb.parent.length * 0.6
        else:
            ln = eb.length
        ln = max(ln, 0.003)
        roll = eb.roll
        eb.length = ln
        eb.roll = roll
    bpy.ops.object.mode_set(mode='OBJECT')
    arm.data.display_type = 'OCTAHEDRAL'
    arm.show_in_front = True
    context.view_layer.update()


def finish_setup(op, context, arm):
    st = S(context)
    if not hand_map(st, "R").hand and not hand_map(st, "L").hand:
        kerfur = False
        for side, _, _ in SIDES:
            kerfur = autofill(st, arm, side) or kerfur
        if kerfur:
            op.report({'WARNING'}, "Kerfur rig: thumb guessed as finger_1. Use Highlight to check every finger.")
    n = build_mask(context)
    ensure_pose_mode(context, arm)
    op.report({'INFO'}, f"Hands ready: {arm.name}, {n} hand vertices kept")
    return {'FINISHED'}


class VRHP_OT_use_active(bpy.types.Operator):
    bl_idname = "vrhp.use_active"
    bl_label = "Use active armature"
    bl_description = "Use the selected armature that is already in the scene"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        ob = context.object
        if ob is None or ob.type != 'ARMATURE':
            self.report({'ERROR'}, "Select an armature first")
            return {'CANCELLED'}
        S(context).armature = ob
        return finish_setup(self, context, ob)


class VRHP_OT_autofill(bpy.types.Operator):
    bl_idname = "vrhp.autofill"
    bl_label = "Auto-fill by bone names"
    bl_description = "Guess the mapping for this hand from the bone names (overwrites it)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        if arm is None:
            return {'CANCELLED'}
        autofill(st, arm, st.side)
        build_mask(context)
        return {'FINISHED'}


class VRHP_OT_assign(bpy.types.Operator):
    bl_idname = "vrhp.assign"
    bl_label = "Use selected bone"
    bl_description = "Put the active (selected) bone into this slot"
    bl_options = {'REGISTER', 'UNDO'}
    key: StringProperty()

    def execute(self, context):
        st = S(context)
        pb = context.active_pose_bone
        b = pb.name if pb else (context.active_bone.name if context.active_bone else "")
        if not b:
            self.report({'ERROR'}, "Select a bone in Pose Mode first (click it in the viewport)")
            return {'CANCELLED'}
        m = hand_map(st, st.side)
        for k in ["hand"] + [f"{f}_{s}" for f in FINGERS for s in SEGMENTS]:
            if k != self.key and getattr(m, k) == b:
                setattr(m, k, "")  # one bone, one slot
                self.report({'INFO'}, f"{b} moved from {k} to {self.key}")
        setattr(m, self.key, b)
        build_mask(context)
        return {'FINISHED'}


class VRHP_OT_highlight(bpy.types.Operator):
    bl_idname = "vrhp.highlight"
    bl_label = "Highlight"
    bl_description = "Select this finger's bones in the viewport so you can see which part it is"
    finger: StringProperty()

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        if arm is None:
            return {'CANCELLED'}
        ensure_pose_mode(context, arm)
        m = hand_map(st, st.side)
        keys = ["hand"] if self.finger == "hand" else [f"{self.finger}_{s}" for s in SEGMENTS]
        names = [getattr(m, k) for k in keys if getattr(m, k)]
        for b in arm.data.bones:
            b.select = b.select_head = b.select_tail = b.name in names
        if names and names[0] in arm.data.bones:
            arm.data.bones.active = arm.data.bones[names[0]]
        return {'FINISHED'}


class VRHP_OT_mirror_map(bpy.types.Operator):
    bl_idname = "vrhp.mirror_map"
    bl_label = "Copy mapping to other hand"
    bl_description = "Copy this hand's mapping to the other hand, swapping the _R/_L suffix"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        src = hand_map(st, st.side)
        dst = hand_map(st, "L" if st.side == "R" else "R")
        missing = []
        for k in ["hand"] + [f"{f}_{s}" for f in FINGERS for s in SEGMENTS]:
            v = getattr(src, k)
            w = swap_side(v) if v else ""
            if w and arm is not None and w not in arm.data.bones:
                missing.append(w)
                w = ""
            setattr(dst, k, w)
        build_mask(context)
        if missing:
            self.report({'WARNING'}, f"Not found on the other side: {', '.join(missing)}")
        return {'FINISHED'}


class VRHP_OT_rebuild_mask(bpy.types.Operator):
    bl_idname = "vrhp.rebuild_mask"
    bl_label = "Rebuild hands-only view"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        self.report({'INFO'}, f"{build_mask(context)} hand vertices kept")
        return {'FINISHED'}


class VRHP_OT_reset_hand(bpy.types.Operator):
    bl_idname = "vrhp.reset_hand"
    bl_label = "Reset hand to rest"
    bl_description = "Clear the rotation of every mapped bone of this hand"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        if arm is None:
            return {'CANCELLED'}
        apply_rots(arm, {b: Quaternion() for b in mapped_bones(st, st.side, include_hand=True)})
        return {'FINISHED'}


class VRHP_OT_preset_new(bpy.types.Operator):
    bl_idname = "vrhp.preset_new"
    bl_label = "New from pose"
    bl_description = "Save the current finger pose of this hand as a new preset"
    bl_options = {'REGISTER', 'UNDO'}
    name: StringProperty(name="Name", default="pose")
    binding: EnumProperty(name="Used for", items=BINDINGS, default="none")

    def invoke(self, context, event):
        return context.window_manager.invoke_props_dialog(self)

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        if arm is None:
            return {'CANCELLED'}
        bones = mapped_bones(st, st.side)
        if not bones:
            self.report({'ERROR'}, "Map the fingers first")
            return {'CANCELLED'}
        p = st.presets.add()
        p.name, p.side, p.binding = self.name, st.side, self.binding
        store_rots(p, read_pose(arm, bones))
        st.preset_index = len(st.presets) - 1
        return {'FINISHED'}


class VRHP_OT_preset_standard(bpy.types.Operator):
    bl_idname = "vrhp.preset_standard"
    bl_label = "Add standard set"
    bl_description = "Add the standard presets (open, trigger, grip, fist, thumb, holding...) for this hand, at rest, to pose one by one"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        if arm is None:
            return {'CANCELLED'}
        have = {(p.name, p.side) for p in st.presets}
        bones = mapped_bones(st, st.side)
        added = 0
        for name, binding, tag in STANDARD_PRESETS:
            if (name, st.side) in have:
                continue
            p = st.presets.add()
            p.name, p.side, p.binding, p.object_tag = name, st.side, binding, tag
            store_rots(p, {b: Quaternion() for b in bones})
            added += 1
        self.report({'INFO'}, f"Added {added} presets for the {'right' if st.side == 'R' else 'left'} hand")
        return {'FINISHED'}


class VRHP_OT_preset_apply(bpy.types.Operator):
    bl_idname = "vrhp.preset_apply"
    bl_label = "Show"
    bl_description = "Pose the hand with the selected preset (edit it, then press Save pose)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        p = active_preset(st)
        if arm is None or p is None:
            return {'CANCELLED'}
        st.side = p.side
        ensure_pose_mode(context, arm)
        rest = {b: Quaternion() for b in mapped_bones(st, p.side)}
        rest.update(preset_rots(p))
        apply_rots(arm, rest)
        return {'FINISHED'}


class VRHP_OT_preset_save(bpy.types.Operator):
    bl_idname = "vrhp.preset_save"
    bl_label = "Save pose"
    bl_description = "Overwrite the selected preset with the current pose of its hand"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        p = active_preset(st)
        if arm is None or p is None:
            return {'CANCELLED'}
        store_rots(p, read_pose(arm, mapped_bones(st, p.side)))
        self.report({'INFO'}, f"Saved '{p.name}' ({p.side})")
        return {'FINISHED'}


class VRHP_OT_preset_remove(bpy.types.Operator):
    bl_idname = "vrhp.preset_remove"
    bl_label = "Delete preset"
    bl_options = {'REGISTER', 'UNDO'}

    def invoke(self, context, event):
        return context.window_manager.invoke_confirm(self, event)

    def execute(self, context):
        st = S(context)
        if active_preset(st) is None:
            return {'CANCELLED'}
        st.presets.remove(st.preset_index)
        st.preset_index = max(0, min(st.preset_index, len(st.presets) - 1))
        return {'FINISHED'}


class VRHP_OT_preset_copy_side(bpy.types.Operator):
    bl_idname = "vrhp.preset_copy_side"
    bl_label = "Copy to other hand"
    bl_description = ("Copy the selected preset to the other hand by bone name (_R/_L). The Kerfur's hands are "
                      "not exact mirrors in bone space, so show the copy and check it")
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st, arm = S(context), get_arm(context)
        p = active_preset(st)
        if arm is None or p is None:
            return {'CANCELLED'}
        other = "L" if p.side == "R" else "R"
        # Mirror in world space: the delta about the armature's X=0 plane, then back into the target bone's space.
        src = preset_rots(p)
        snap = {pb.name: pb.matrix_basis.copy() for pb in arm.pose.bones}
        rots = {}
        try:
            for pb in arm.pose.bones:
                pb.matrix_basis = Matrix()
            apply_rots(arm, src)
            context.view_layer.update()
            # Mirror plane: the armature axis along which the two hand bones lie furthest apart.
            hr, hl = arm.data.bones.get(hand_map(st, "R").hand), arm.data.bones.get(hand_map(st, "L").hand)
            sep = (hr.head_local - hl.head_local) if hr and hl else Matrix.Identity(3)[0]
            axis = [0, 0, 0]
            axis[max(range(3), key=lambda i: abs(sep[i]))] = 1
            flip = Matrix.Scale(-1, 3, axis)
            deltas = {}
            for b in src:
                pb = arm.pose.bones.get(b)
                if pb is None:
                    continue
                d = rot3(pb.matrix) @ rot3(pb.bone.matrix_local).inverted()
                deltas[swap_side(b)] = flip @ d @ flip
            for pb in arm.pose.bones:
                pb.matrix_basis = Matrix()
            # Parents first: each child's basis is solved after its parent is posed.
            order = sorted((b for b in deltas if b in arm.pose.bones), key=lambda n: len(arm.pose.bones[n].parent_recursive))
            for b in order:
                pb = arm.pose.bones[b]
                context.view_layer.update()
                target = (deltas[b] @ rot3(pb.bone.matrix_local)).to_4x4()
                target.translation = pb.matrix.translation
                pb.matrix = target
                context.view_layer.update()
                rots[b] = pb.matrix_basis.to_quaternion()
        finally:
            for pb in arm.pose.bones:
                pb.matrix_basis = snap[pb.name]
        q = st.presets.add()
        q.name, q.side, q.binding, q.object_tag, q.note = p.name, other, p.binding, p.object_tag, p.note
        store_rots(q, rots)
        st.preset_index = len(st.presets) - 1
        return {'FINISHED'}


def build_export(context):
    st, arm = S(context), get_arm(context)
    mw = arm.matrix_world
    scale = 100.0  # glTF metres -> UE centimetres
    data = {
        "format": FORMAT, "version": FORMAT_VERSION,
        "generator": "VR Hand Poses %d.%d.%d" % bl_info["version"],
        "skeleton": st.skeleton,
        "mesh": os.path.basename(bpy.path.abspath(st.mesh_path)) if st.mesh_path else "",
        "axes": "ue_component: Blender world with Y mirrored; quat [x,y,z,w]; positions cm",
        "mapping": {}, "rest": {}, "presets": [],
    }
    for side, _, _ in SIDES:
        m = hand_map(st, side)
        data["mapping"][side] = {"hand": m.hand, **{f: [getattr(m, f"{f}_{s}") for s in SEGMENTS] for f in FINGERS}}
    snap = {pb.name: pb.matrix_basis.copy() for pb in arm.pose.bones}
    try:
        for pb in arm.pose.bones:
            pb.matrix_basis = Matrix()
        context.view_layer.update()
        for side, _, _ in SIDES:
            for b in mapped_bones(st, side, include_hand=True):
                if b not in arm.data.bones:
                    continue
                bone = arm.data.bones[b]
                data["rest"][b] = {"parent": bone.parent.name if bone.parent else "",
                                   "head": [round(v, 4) for v in bl_to_ue_vec(mw @ bone.head_local, scale)]}
        for p in st.presets:
            rots = preset_rots(p)
            for pb in arm.pose.bones:
                pb.matrix_basis = Matrix()
            apply_rots(arm, rots)
            context.view_layer.update()
            bones = {}
            for b, q in rots.items():
                pb = arm.pose.bones.get(b)
                if pb is None:
                    continue
                posed = (rot3(mw) @ rot3(pb.matrix)).to_quaternion()
                rest = (rot3(mw) @ rot3(pb.bone.matrix_local)).to_quaternion()
                d = posed @ rest.inverted()
                if d.w < 0:
                    d.negate()
                bones[b] = {"delta": [round(v, 6) for v in bl_to_ue_quat(d)],
                            "blender_local": [round(v, 6) for v in (q.w, q.x, q.y, q.z)]}
            data["presets"].append({"name": p.name, "side": p.side, "binding": p.binding,
                                    "object_tag": p.object_tag, "note": p.note, "bones": bones})
    finally:
        for pb in arm.pose.bones:
            pb.matrix_basis = snap[pb.name]
        context.view_layer.update()
    return data


class VRHP_OT_export(bpy.types.Operator):
    bl_idname = "vrhp.export"
    bl_label = "Export JSON"
    bl_description = "Write the finger mapping and all presets for the mod"

    def execute(self, context):
        st = S(context)
        if get_arm(context) is None:
            self.report({'ERROR'}, "Load the hands first")
            return {'CANCELLED'}
        path = bpy.path.abspath(st.json_path)
        if not path:
            return {'CANCELLED'}
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        data = build_export(context)
        with open(path, "w", encoding="utf-8") as fh:
            json.dump(data, fh, indent=1)
        self.report({'INFO'}, f"Exported {len(data['presets'])} presets to {path}")
        return {'FINISHED'}


class VRHP_OT_import(bpy.types.Operator):
    bl_idname = "vrhp.import_json"
    bl_label = "Import JSON"
    bl_description = "Load a mapping and presets from a JSON file (replaces the current ones)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st = S(context)
        path = bpy.path.abspath(st.json_path)
        try:
            with open(path, encoding="utf-8") as fh:
                data = json.load(fh)
        except (OSError, ValueError) as e:
            self.report({'ERROR'}, f"Can't read {path}: {e}")
            return {'CANCELLED'}
        if data.get("format") != FORMAT:
            self.report({'ERROR'}, "Not a VR hand poses file")
            return {'CANCELLED'}
        for side, _, _ in SIDES:
            src = data.get("mapping", {}).get(side, {})
            m = hand_map(st, side)
            m.hand = src.get("hand", "")
            for f in FINGERS:
                segs = list(src.get(f, [])) + ["", "", ""]
                for i, s in enumerate(SEGMENTS):
                    setattr(m, f"{f}_{s}", segs[i] or "")
        st.presets.clear()
        for pd in data.get("presets", []):
            p = st.presets.add()
            p.name, p.side = pd.get("name", "pose"), pd.get("side", "R")
            p.binding = pd.get("binding", "none") if pd.get("binding") in {b[0] for b in BINDINGS} else "none"
            p.object_tag, p.note = pd.get("object_tag", ""), pd.get("note", "")
            store_rots(p, {b: Quaternion(v["blender_local"]) for b, v in pd.get("bones", {}).items()})
        st.preset_index = 0
        if get_arm(context):
            build_mask(context)
        self.report({'INFO'}, f"Loaded {len(st.presets)} presets")
        return {'FINISHED'}


# ---------------------------------------------------------------- UI

class VRHP_UL_presets(bpy.types.UIList):
    def draw_item(self, context, layout, data, item, icon, active_data, active_propname, index):
        row = layout.row(align=True)
        row.label(text=item.side)
        row.prop(item, "name", text="", emboss=False)
        row.label(text=dict((b[0], b[1]) for b in BINDINGS)[item.binding])

    def filter_items(self, context, data, propname):
        items = getattr(data, propname)
        side = S(context).side
        flags = [self.bitflag_filter_item if it.side == side and
                 (not self.filter_name or self.filter_name.lower() in it.name.lower()) else 0 for it in items]
        return flags, []


class VRHP_PT_base:
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "VR Hands"


class VRHP_PT_setup(VRHP_PT_base, bpy.types.Panel):
    bl_label = "1. VR hands"

    def draw(self, context):
        st, lay = S(context), self.layout
        lay.prop(st, "mesh_path")
        lay.operator("vrhp.load_hands", icon='IMPORT')
        row = lay.row(align=True)
        row.prop(st, "armature", text="")
        row.operator("vrhp.use_active", text="", icon='EYEDROPPER')
        if get_arm(context):
            lay.prop(st, "hands_only")
            lay.row().prop(st, "side", expand=True)


class VRHP_PT_mapping(VRHP_PT_base, bpy.types.Panel):
    bl_label = "2. Finger mapping"

    @classmethod
    def poll(cls, context):
        return get_arm(context) is not None

    def draw(self, context):
        st, lay, arm = S(context), self.layout, get_arm(context)
        m = hand_map(st, st.side)
        lay.label(text=f"{'Right' if st.side == 'R' else 'Left'} hand. Click a bone, then the arrow.")
        row = lay.row(align=True)
        row.label(text="Hand")
        row.prop_search(m, "hand", arm.data, "bones", text="")
        row.operator("vrhp.assign", text="", icon='RESTRICT_SELECT_OFF').key = "hand"
        row.operator("vrhp.highlight", text="", icon='HIDE_OFF').finger = "hand"
        for f in FINGERS:
            box = lay.box()
            head = box.row()
            head.label(text=f.title())
            head.operator("vrhp.highlight", text="Highlight", icon='HIDE_OFF').finger = f
            for s in SEGMENTS:
                r = box.row(align=True)
                r.label(text=str(s))
                r.prop_search(m, f"{f}_{s}", arm.data, "bones", text="")
                r.operator("vrhp.assign", text="", icon='RESTRICT_SELECT_OFF').key = f"{f}_{s}"
        lay.operator("vrhp.autofill", icon='FILE_REFRESH')
        lay.operator("vrhp.mirror_map", icon='MOD_MIRROR')
        lay.operator("vrhp.rebuild_mask", icon='MOD_MASK')


class VRHP_PT_presets(VRHP_PT_base, bpy.types.Panel):
    bl_label = "3. Pose presets"

    @classmethod
    def poll(cls, context):
        return get_arm(context) is not None

    def draw(self, context):
        st, lay = S(context), self.layout
        lay.row().prop(st, "side", expand=True)
        lay.template_list("VRHP_UL_presets", "", st, "presets", st, "preset_index", rows=6)
        row = lay.row(align=True)
        row.operator("vrhp.preset_new", icon='ADD')
        row.operator("vrhp.preset_standard", icon='PRESET')
        p = active_preset(st)
        if p is not None:
            box = lay.box()
            row = box.row(align=True)
            row.operator("vrhp.preset_apply", icon='ARMATURE_DATA')
            row.operator("vrhp.preset_save", icon='FILE_TICK')
            box.prop(p, "name")
            box.prop(p, "binding")
            if p.binding == "hold":
                box.prop(p, "object_tag")
            box.prop(p, "note")
            row = box.row(align=True)
            row.operator("vrhp.preset_copy_side", icon='MOD_MIRROR')
            row.operator("vrhp.preset_remove", text="", icon='TRASH')
        lay.operator("vrhp.reset_hand", icon='LOOP_BACK')
        lay.label(text="Pose with R (rotate) in Pose Mode, then Save pose.")


class VRHP_PT_export(VRHP_PT_base, bpy.types.Panel):
    bl_label = "4. Save for the mod"

    def draw(self, context):
        st, lay = S(context), self.layout
        lay.prop(st, "json_path")
        row = lay.row(align=True)
        row.operator("vrhp.export", icon='EXPORT')
        row.operator("vrhp.import_json", icon='IMPORT')
        lay.prop(st, "skeleton")
        lay.label(text="Mapping and presets are also saved in the .blend.")


classes = (VRHP_HandMap, VRHP_BoneRot, VRHP_Preset, VRHP_Settings,
           VRHP_OT_load_hands, VRHP_OT_use_active, VRHP_OT_autofill, VRHP_OT_assign, VRHP_OT_highlight,
           VRHP_OT_mirror_map, VRHP_OT_rebuild_mask, VRHP_OT_reset_hand, VRHP_OT_preset_new,
           VRHP_OT_preset_standard, VRHP_OT_preset_apply, VRHP_OT_preset_save, VRHP_OT_preset_remove,
           VRHP_OT_preset_copy_side, VRHP_OT_export, VRHP_OT_import,
           VRHP_UL_presets, VRHP_PT_setup, VRHP_PT_mapping, VRHP_PT_presets, VRHP_PT_export)


def register():
    for c in classes:
        bpy.utils.register_class(c)
    bpy.types.Scene.vrhp = PointerProperty(type=VRHP_Settings)


def unregister():
    del bpy.types.Scene.vrhp
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
