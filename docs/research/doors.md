# Doors: push-to-open with the VR hand (research, 2026-11-30)

Source: dumps/blueprints (build CL-18319896). Research only; nothing built.

## Exclude (not hand-pushable hinges)
- `door_C` (/Game/objects/door, : triggerBase__C) + `door_scaled_C`, `door_pryable_C` (crowbarOpen): sliding automatic base doors (Timeline_0/move/openJammed, keycardName, passlocks, jammed).
- `gratedoor_C`, `dreamfillDoor_C`, `TheDoor_C` (SetRelativeRotation scripted), `bunkerHatch_C` (static meshes, no logic), `hallwayDoor_C` / `goopdoor_C` (fake: E plays locked sound), `garageDoor` anim BP, `fridge_C` (a Character).
- `locker_C` (+ `_personal`, `_death`; : actor_save_C): Timeline `a` RLerps the `axis` component; E -> actionOptionIndex(action 4) -> `open(Bool)`; blocked by `blockedBy`>0 (planks, "Blocked" hint), `locked`, `pryable`/crowbarOpen. No physics. Hand option: on hand touch call `actionOptionIndex(player, hit, 4, door)` so all lock checks run; never set rotation.

## Main target: `prop_swinger_C` (/Game/objects/prop_swinger, : prop_C)
Every physics hinge in the game is this class or a child:
| Class | Overrides |
|---|---|
| prop_swinger_C (used as ChildActor in swingdoor_C, toiletStall_C, cargoliftDoor_C, kitchen_C x6, breakroomCounter_C, prop_garbageBin_C, prop_minioven_C, prop_wallMedkitBox_C, murderKerfur, cremator, radiotower, tractorShed) | defaults: isLockable=F, locked=F, isHeavy=F, swingLimitAngle=45, force=-100, jointStiffness=10, spring=0, axis=Z, openOnDamage=T. ChildActorTemplates may override (not dumped). |
| prop_fridgeDoor_C / prop_fridgeDoor2_C (in prop_fridge_C door_t/door_b) | isLockable, isBackwards, limit 60 |
| prop_microwaveDoor_C | isLockable, limit 60 |
| prop_swinger_firedoor_C | isLockable, limit 60, stiffness 25 |
| prop_safeDoor_C | isLockable, locked=T (cleared by checkPass on code entry), force -25 |
| swinger_murderhouseDoor_C | locked=T, limit 112.5 |
| prop_swinger_transformerDoor_C | isVertical, limit 75, stiffness 100 |
| prop_swinger_crematorDoor_C, prop_swinger_villageGate_C (in villageGates_C) | isHeavy |

Components: leaf = inherited `StaticMesh` (prop_C, simulated physics; init() sets it to ignore channel 0 WorldStatic). `PhysicsConstraint` (child of StaticMesh) joins the host's attach-parent primitive to StaticMesh (set()). Arrows `mirrorAxis` (hinge side), `forward` (closed direction x2 limit), `offset`. Audio open/close/locked.

Vars: opened, swinged, locked, isLockable, isHeavy, isFree, swingLimitAngle, swingOffset, isBackwards, axis (ERigControlAxis), force, spring, jointStiffness, openOnDamage, bypassLockOnDamage, swingOutOnDamageForce, player. Delegates doorOpened/doorClosed/doorOpenDamage.

### Vanilla flow
- `set()` (construct + BeginPlay): if !isLockable -> `open(false)` at once, so plain swingers are always free leaves.
- Closed = constraint angular limit on the axis set to Locked (`close()`: SetAngularTwist/Swing1/Swing2Limit(2,0), reference frame reset, tick off, close sound, doorClosed).
- `open(damage)`: returns if locked (unless damage && bypassLockOnDamage). SetAngularDriveParams(spring, jointStiffness, 0), orientation target = swingLimitAngle, limit Limited(1) or Free(0 if isFree) +/-swingLimitAngle, re-centres reference frame/orientation by swingOffset/isBackwards, opened=true, tick on if isLockable, open sound (first time), doorOpened.
- `ReceiveTick` (lockable+opened): when mirrorAxis-vs-forward dot >= 0.999 and swinged -> `close()` (re-latches), drops player; otherwise swinged=true.
- E: mainPlayer useAction -> int_player `playerGrabbed(player, hit)`. Locked -> audio_locked + player.dropGrabObject. Else binds player.objectDropped->dropped; isHeavy -> open(false) and the player's heavy drag (heavyPull/heavyPull_loc constraints to pullComp, grabsHeavy). Else binds player.input_mouseXY->`mouseAssign`, next tick releases grabHandle, breaks heavyPull/heavyGrab/heavyPull_loc, sets player.deactivateMouseInput=true, open(false). Not a grabHandle drag: `mouseAssign` does StaticMesh.AddTorqueInRadians(axisVector * mouse(X or Y if isVertical) * force * sign(dot(playerDir, mirrorAxis side)), accelChange=true). Release: dropped() unbinds, deactivateMouseInput=false, simulate_useReleased, player=None.
- Damage >= 1 with openOnDamage: locked=false, open(true), AddAngularImpulseInDegrees(getAxis()*swingOutOnDamageForce).
- swingdoor_C slams its leaf with SetPhysicsAngularVelocityInDegrees(up*500 / -3000) on a timer: proof that driving the leaf body directly works.

### Other physics-hinge doors (plain prop_C leaves)
`lobbyDoor_C` (hingeL/hingeR -> prop_lobbyDoor1_C), `treehouseDoor_C`, `farmFenceGate_C` (joint_L/R -> prop_C): actor-level PhysicsConstraint, always free; vanilla = ordinary prop grab (grabHandle). No lock logic. Pushing the leaf body works directly.

## Locks to respect
prop_swinger.locked (padlock_lock/unlock from prop_padlock; safe code via prop_safeDoor.checkPass), isHeavy (crematorDoor, villageGate: vanilla needs heavy drag; allow push but scale down or skip), locker blockedBy/locked/pryable. door_C keycard/passlocks/jammed are out of scope.

## Recommended plugin route
1. Each tick, overlap/sweep a small sphere at the hand; take the hit component's owner. If it IsA prop_swinger_C and hit comp == its StaticMesh:
   - if `locked`: play `audio_locked` once per touch (rate-limit), no force.
   - else if !`opened`: call `open(false)` (it re-checks locked itself).
   - apply hand push: StaticMesh.`AddImpulseAtLocation(handVel * k, contactPoint, None)` (or AddForceAtLocation each tick). Linear impulse at the contact gives the right lever arm and sign for free, no axis/side maths.
2. Plain prop_C leaves (lobby/treehouse/farm gate): same impulse, no open().
3. Lockers: call `actionOptionIndex(player, hit, 4, comp)` on a deliberate push only (toggle, not continuous).

Pitfalls
- Impulse on a closed lockable leaf does nothing (angular limit Locked). open() first.
- The leaf's angular drive (velocity strength = jointStiffness, max force 0 = unlimited) damps motion toward rest; firedoor 25, transformer 100 need larger k. Make k a live setting per class.
- Auto-close: tick re-latches when the leaf returns to the closed orientation; fine, but a push near closed may relatch at once. Opening sound plays on each open(false).
- Do not call `playerGrabbed`/`mouseAssign`: they bind player delegates, set deactivateMouseInput and drop held items.
- Don't SetRelativeRotation/SetWorldRotation the leaf: breaks the constraint and sleeping body.
- Leaf ignores WorldStatic only; hand collision would need its own primitive; impulse route avoids adding one.
- Wake the body: AddImpulse wakes it; SetPhysicsAngularVelocity needs bAddToCurrent and also wakes.
- Hosted swingers are ChildActors: owner = prop_swinger actor, not the host; save/load uses the host (kitchen, prop_fridge).
- Don't push while the player is grabbing that same actor (player.grabbing_actor).
