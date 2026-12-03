-- VOTV VR: visible hands and a hand-held flashlight (UEVR Lua). Controls thread, 2026-11-27.
--
-- User 2026-11-27 02:07: "hands aren't in the game yet" and "if the game has a 3d model of a flash light I would
-- like that to show as well when I turn it on"; 02:33: "my flash light ... is just stuck to where I am looking".
--
-- Hands: one copy of the game's own first-person arms mesh (the pawn's `arms` SkeletalMesh, FP_arms, bones
-- shoulder/upperarm/forearm/hand per side, no fingers) per controller, the other side's arm hidden by bone, placed
-- so its hand bone sits on the controller (offset measured from the mesh once after attaching, plus live
-- settings). Collision off, no shadow. The game's own arms (tool animations) are left alone.
-- Flashlight: the player's light (`light_R` SpotLight on the pawn) is driven by a controller (left by default),
-- and a copy of the game's flashlight mesh (/Game/meshes/flashlight/flashlight) is held there, visible only while
-- the light is on. Each part has an on/off setting.
--
-- Settings come from scripts\votv_controls.txt via the controls plugin ("votv_cfg" Lua events; UEVR 1.05 Lua has
-- no file access): hands_show, hands_x/y/z (extra cm), flash_on, flash_hand (0 left, 1 right), flash_x/y/z (cm),
-- flash_model. Idle until the controls plugin is seen. Log lines: "[votv-hands]".


-- Perf timing (optimization pass 2026-12-01): how long this script's engine-tick callbacks take. One summary line per
-- callback every 30 s, and a line at once for any single call over 20 ms (max 10 per 30 s), to name the script behind
-- the 2-second stutter. Clock: os.clock (wall clock on Windows) if this Lua has it, else KismetMathLibrary.Now.
local perf_wrap
do
    local name = "hands"
    local function plog(s) pcall(function() uevr.params.functions.log_info("[votv-perf] " .. name .. " " .. s) end) end
    local clock, kml_now = nil, nil
    if pcall(function() return os.clock() end) then clock = function() return os.clock() end; plog("timing clock: os.clock")
    else
        clock = function()
            if kml_now == nil then kml_now = uevr.api:find_uobject("Class /Script/Engine.KismetMathLibrary"):get_class_default_object() end
            return kml_now:Now().Ticks / 1e7
        end
        plog("timing clock: KismetMathLibrary.Now (no os.clock)")
    end
    perf_wrap = function(what, f)
        local n, sum, max, slow, lines, acc = 0, 0, 0, 0, 0, 0
        return function(engine, delta)
            local ok0, t0 = pcall(clock)
            local ok, err = pcall(f, engine, delta)
            if ok0 then
                local ok1, t1 = pcall(clock)
                if ok1 then
                    local ms = (t1 - t0) * 1000
                    n = n + 1; sum = sum + ms; if ms > max then max = ms end
                    if ms > 20 then slow = slow + 1; if lines < 10 then lines = lines + 1; plog(string.format("%s took %.0f ms", what, ms)) end end
                end
            end
            acc = acc + (delta or 0)
            if acc >= 30 then
                if n > 0 then plog(string.format("%s: %d calls, mean %.3f ms, max %.1f ms, %d over 20 ms", what, n, sum / n, max, slow)) end
                n, sum, max, slow, lines, acc = 0, 0, 0, 0, 0, 0
            end
            if not ok then error(err, 0) end
        end
    end
end

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-hands] " .. tostring(s)) end) end

local cfg = { hands_show = 1, hands_x = 0, hands_y = 0, hands_z = 0, hands_pitch = 0, hands_yaw = 0, hands_roll = 0, hands_source = 0, hands_bounds = 20, hands_auto_yaw = 90, hands_r_yaw = -90, hands_r_roll = 90, hands_l_yaw = -90, hands_l_roll = -90, hands_style = 1, hands_scale = 1,
              handsp_x = -6, handsp_y = 0, handsp_z = 0, handsp_pitch = 0, handsp_yaw = 0, handsp_roll = 90,
              flash_hold = 1, flash_hold_x = 9, flash_hold_y = 0, flash_hold_z = 2, flash_hold_beam = 18.3, flash_hold_tilt = 20, flash_hold_pitch = 0, flash_hold_yaw = 0, flash_hold_roll = 0,
              flash_on = 1, flash_hand = 0, flash_x = 8, flash_y = 0, flash_z = 0, flash_model = 1, flash_model_yaw = 180, flash_intensity = 500, hands_force_mat = 0, hands_mat = 1, flash_copy_game = 1, flash_lens_slot = -1, flash_model_x = -23.3,
              -- body holster, glow, lit lens, self-blind (flashlight thread 2026-11-29; see the block above make_holster)
              flash_holster = 1, flash_holster_x = 12, flash_holster_y = -20, flash_holster_z = -55, flash_holster_pitch = -75,
              flash_holster_yaw = 0, flash_holster_roll = 0, flash_holster_r = 15, flash_holster_follow = 45, flash_holster_settle = 0.5,
              flash_stow_off = 1, flash_glow = 1, flash_glow_int = 150, flash_glow_radius = 30, flash_glow_x = 5, flash_lit = 1,
              flash_blind = 1, flash_blind_ev = 5, flash_blind_cone = 15, flash_blind_dist = 250, flash_blind_up = 8, flash_blind_down = 1.5, hand_log_s = 0,
              -- broom hand placement (votv_controls.dll Broom > Hand position): on top of handsp_* while that hand holds a broom
              grab_broom_hand_x = 0, grab_broom_hand_y = 0, grab_broom_hand_z = 0, grab_broom_hand_pitch = 0, grab_broom_hand_yaw = 0, grab_broom_hand_roll = 0 }
local active = false
local st_grab = nil   -- "grab <side>" from votv_controls.dll: grip pressed at the holster
local st_broom = nil  -- "<left> <right>" from votv_controls.dll: 1 = that hand holds a broom by its handle

local function parse_cfg(text)
    for k, v in string.gmatch(text, "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
        if cfg[k] ~= nil then
            local n = tonumber(v)
            if n ~= nil and cfg[k] ~= n then cfg[k] = n; log("setting " .. k .. "=" .. v); cfg._dirty = true end
        end
    end
end

pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then parse_cfg(tostring(data)); active = true
        elseif name == "votv_ctl" then active = true
        elseif name == "votv_flash" then st_grab = tostring(data)
        elseif name == "votv_broom_hand" then st_broom = tostring(data) end
    end)
end)

local api = uevr.api
local function find(path)
    local ok, o = pcall(function() return api:find_uobject(path) end)
    return ok and o or nil
end
local struct_cls = {}   -- optimization pass 2026-12-01: class looked up once, not per call
local function struct(path) local c = struct_cls[path]; if c == nil then c = find(path); struct_cls[path] = c end; return c and StructObject.new(c) or nil end
local function vec(x, y, z) local v = struct("ScriptStruct /Script/CoreUObject.Vector"); v.X = x; v.Y = y; v.Z = z; return v end
local function rot(p, y, r) local v = struct("ScriptStruct /Script/CoreUObject.Rotator"); v.Pitch = p; v.Yaw = y; v.Roll = r; return v end

local kml, ksl = nil, nil
local function libs()
    if kml == nil then local c = find("Class /Script/Engine.KismetMathLibrary"); if c then pcall(function() kml = c:get_class_default_object() end) end end
    if ksl == nil then local c = find("Class /Script/Engine.KismetStringLibrary"); if c then pcall(function() ksl = c:get_class_default_object() end) end end
    return kml ~= nil and ksl ~= nil
end
local function fname(s) return ksl:Conv_StringToName(s) end
local function identity() return kml:MakeTransform(vec(0, 0, 0), rot(0, 0, 0), vec(1, 1, 1)) end

local function mc_state(comp, hand)
    local s = UEVR_UObjectHook.get_or_add_motion_controller_state(comp)
    if s == nil then return nil end
    s:set_hand(hand)
    if not pcall(function() s:set_permanent(true) end) then pcall(function() s:set_permanant(true) end) end
    return s
end
local function set_offset(s, x, y, z)
    pcall(function() s:set_location_offset(Vector3f.new(x, y, z)) end)
end

local st = { pawn = nil, hands = {}, hand_states = {}, hand_base = {}, calibrated = {}, light = nil, light_state = nil,
             torch = nil, torch_state = nil, torch_vis = nil, t = 0, retry = 0, fails = 0 }

local function add_comp(pawn, class_path)
    local cls = find(class_path)
    if cls == nil then return nil end
    return pawn:AddComponentByClass(cls, true, identity(), false)
end

-- Hands, v3 (run 17:25, user: "white boxes ... only rendered in one eye ... nothing that resembles hands").
-- v2 used the first-person arms mesh, whose viewmodel material and helper bones don't suit a world-space copy.
-- v3 can copy the player's third-person body, but run 17:30 showed it has no arms (bones: lowlegs thighs pelvis
-- chest head head_end), so the default source is back to the first-person arms (hands_source=0), whose hands are
-- the game's own low-poly white gloves; the per-eye flicker is addressed with a larger bounds scale.
-- (Source 1: pawn.playermodel, else mesh_playerVisible), with its materials,
-- and keeps only one hand: the bone tree is read from the mesh, the hand bone is found by name, and every bone
-- outside that hand's subtree is shrunk to 1% and parked on the hand, so arms and body collapse inside it.
-- The hand bone sits at the component origin, which UEVR drives to the controller grip.
-- Live: hands_x/y/z (cm), hands_pitch/yaw/roll (deg), hands_show, hands_source (1 body, 0 first-person arms).
local COMP = 1   -- EBoneSpaces::ComponentSpace

local function source_mesh(pawn)
    local names = cfg.hands_source == 0 and { "arms" } or { "playermodel", "mesh_playerVisible", "arms" }
    for _, n in ipairs(names) do
        local c, m = nil, nil
        pcall(function() c = pawn[n]; m = c and c.SkeletalMesh end)
        if m ~= nil then return c, m, n end
    end
end

-- Run 17:46: on kerfurOmega_KelSkin the plain hand_R/hand_L were found but nothing showed: that rig has control
-- bones (hand_R) and deform bones (hand_FK_R ...). Pick the hand bone whose subtree holds the finger bones.
local function find_hand_bone(comp, side)
    local nb = comp:GetNumBones()
    local names, parent = {}, {}
    for i = 0, nb - 1 do names[i] = comp:GetBoneName(i):to_string() end
    for i = 0, nb - 1 do parent[names[i]] = comp:GetParentBone(fname(names[i])):to_string() end
    local function under(b, anc) local p = parent[b]; local n = 0
        while p ~= nil and p ~= "None" and n < 64 do if p == anc then return true end; p = parent[p]; n = n + 1 end
        return false end
    local cands = {}
    for i = 0, nb - 1 do
        local b = names[i]; local l = b:lower()
        local is_hand = l:find("hand") ~= nil and not l:find("ik") and not l:find("twist") and not l:find("pole") and not l:find("end") and not l:find("layer")
        local right = l:find("_r$") or l:find("%.r$") or l:find("right") or l:find("^r_")
        local left = l:find("_l$") or l:find("%.l$") or l:find("left") or l:find("^l_")
        if is_hand and ((side == 1 and right) or (side == 0 and left)) then cands[#cands + 1] = b end
    end
    local best, best_f = nil, -1
    for _, c in ipairs(cands) do
        local f = 0
        for i = 0, nb - 1 do local l = names[i]:lower(); if (l:find("finger") or l:find("thumb") or l:find("index")) and under(names[i], c) then f = f + 1 end end
        if f > best_f or (f == best_f and best and #c < #best) then best, best_f = c, f end
    end
    if best ~= nil then log(string.format("hands: hand bone candidates %s -> %s (%d finger bones under it)", table.concat(cands, ","), best, best_f)) end
    return best, nb, cands
end

local function pose_hand(side)
    local comp = st.hands[side]
    local keep = st.hand_bone[side]
    if comp == nil or keep == nil then return end
    local nb = comp:GetNumBones()
    -- the hand subtree: bones whose parent chain reaches the hand bone
    -- Run 17:51: hand_R sat exactly on the controller, visible, even with the glove material, yet nothing showed:
    -- the skin is probably weighted to the deform chain (hand_FK_*) while hand_R carries control bones. Keep every
    -- hand candidate's subtree (hand_R and hand_FK_R) and put each candidate on the controller.
    local seeds = { keep }
    for _, c in ipairs((st.hand_cands and st.hand_cands[side]) or {}) do if c ~= keep then seeds[#seeds + 1] = c end end
    local keepset = {}
    for _, sd in ipairs(seeds) do keepset[sd] = true end
    local names = {}
    for i = 0, nb - 1 do names[i] = comp:GetBoneName(i):to_string() end
    for i = 0, nb - 1 do   -- parents come before children in UE bone order
        local n = names[i]
        local p = comp:GetParentBone(fname(n)):to_string()
        if keepset[p] then keepset[n] = true end
    end
    -- Run 17:56 (user): "tiiny dots that are following my hands": the hand draws but far too small. Rigs exported
    -- with an armature scale carry a bone scale in the reference pose, so forcing scale 1 shrinks the skin.
    -- Read each kept hand bone's own component-space scale once (before any change) and put that back, times
    -- hands_scale (live).
    st.ref_scale = st.ref_scale or {}
    st.ref_scale[side] = st.ref_scale[side] or {}
    for _, sd in ipairs(seeds) do
        if st.ref_scale[side][sd] == nil then
            local ok, v = pcall(function() return comp:GetBoneScaleByName(fname(sd), COMP) end)
            st.ref_scale[side][sd] = (ok and v) and { X = v.X, Y = v.Y, Z = v.Z } or { X = 1, Y = 1, Z = 1 }
            log(string.format("hands: %s reference scale (%.3f %.3f %.3f)", sd, st.ref_scale[side][sd].X, st.ref_scale[side][sd].Y, st.ref_scale[side][sd].Z))
        end
    end
    -- Run 18:09 (user: "fix the position of the hands"): rotation now starts from the hand bone's own
    -- reference-pose rotation (the rig's T/A pose: fingers out to the side), turned hands_auto_yaw (live, default
    -- 90; right hand -, left hand +) so the fingers point forward, then the live hands_pitch/yaw/roll on top.
    st.ref_rot = st.ref_rot or {}
    st.ref_rot[side] = st.ref_rot[side] or {}
    for _, sd in ipairs(seeds) do
        if st.ref_rot[side][sd] == nil then
            local ok, r = pcall(function() return comp:GetBoneRotationByName(fname(sd), COMP) end)
            st.ref_rot[side][sd] = (ok and r) and { Pitch = r.Pitch, Yaw = r.Yaw, Roll = r.Roll } or { Pitch = 0, Yaw = 0, Roll = 0 }
            log(string.format("hands: %s reference rotation p%.1f y%.1f r%.1f", sd, st.ref_rot[side][sd].Pitch, st.ref_rot[side][sd].Yaw, st.ref_rot[side][sd].Roll))
        end
    end
    local tiny, zero = vec(0.01, 0.01, 0.01), vec(0, 0, 0)
    for i = 0, nb - 1 do
        local n = names[i]
        if not keepset[n] then
            pcall(function() local f = fname(n); comp:SetBoneLocationByName(f, zero, COMP); comp:SetBoneScaleByName(f, tiny, COMP) end)
        end
    end
    for _, sd in ipairs(seeds) do
        local ok, err = pcall(function()
            local f = fname(sd)
            local mx = side == 1 and 1 or -1
            comp:SetBoneLocationByName(f, vec(cfg.hands_x, mx * cfg.hands_y, cfg.hands_z), COMP)
            local r0 = st.ref_rot[side][sd]
            local base = kml:ComposeRotators(rot(r0.Pitch, r0.Yaw, r0.Roll), rot(0, -mx * cfg.hands_auto_yaw, 0))
            local final = kml:ComposeRotators(base, rot(cfg.hands_pitch, mx * cfg.hands_yaw, mx * cfg.hands_roll))
            -- Mark 18:11 (first working vr.jpg, controllers held upright): both hands lay flat, palms down,
            -- fingers along the controllers' right axis. Per-hand turn in the controller frame, yaw then roll:
            -- right yaw -90 roll 180, left yaw -90 roll 0 (fingers along the controller, palms facing inward).
            local py = side == 1 and cfg.hands_r_yaw or cfg.hands_l_yaw
            local pr = side == 1 and cfg.hands_r_roll or cfg.hands_l_roll
            final = kml:ComposeRotators(final, rot(0, py, 0))
            final = kml:ComposeRotators(final, rot(0, 0, pr))
            comp:SetBoneRotationByName(f, final, COMP)
            local r, k = st.ref_scale[side][sd], cfg.hands_scale
            comp:SetBoneScaleByName(f, vec(r.X * k, r.Y * k, r.Z * k), COMP)
        end)
        if not ok then log("hands: posing " .. sd .. " failed: " .. tostring(err)) end
    end
end

local function make_hand(pawn, side)
    local src, mesh, src_name = source_mesh(pawn)
    if mesh == nil then log("hands: no player mesh found"); return end
    local comp = add_comp(pawn, "Class /Script/Engine.PoseableMeshComponent")
    if comp == nil then log("hands: AddComponentByClass(PoseableMeshComponent) failed"); return end
    comp:SetSkeletalMesh(mesh, true)
    pcall(function() local n = src:GetNumMaterials(); for i = 0, n - 1 do comp:SetMaterial(i, src:GetMaterial(i)) end end)
    pcall(function() comp:SetCollisionEnabled(0) end)
    pcall(function() comp:SetCastShadow(false) end)
    pcall(function() comp:SetBoundsScale(cfg.hands_bounds) end)   -- the shrunk pose is far from the ref pose; avoid per-eye culling
    st.hands[side] = comp
    st.hand_states[side] = mc_state(comp, side)
    st.calibrated[side] = true
    local hb, nb = find_hand_bone(comp, side)
    st.hand_bone[side] = hb
    log(string.format("hands: %s hand from %s (%d bones), hand bone %s", side == 1 and "right" or "left", src_name, nb or -1, tostring(hb)))
    if hb == nil then
        local list = {}
        for i = 0, math.min((nb or 0), 80) - 1 do list[#list + 1] = comp:GetBoneName(i):to_string() end
        log("hands: no hand bone found; bones: " .. table.concat(list, " "))
        comp:SetVisibility(false, false)
        return
    end
    pose_hand(side)
end

-- Hands, v4 "built" style (run 17:34, user: the game's first-person hands look "more like broken wii remotes").
-- The game has no proper hand model (its body mesh has no arms; the first-person arms are blocky with no fingers),
-- so each hand is built from the engine's always-loaded cube: a palm, four fingers in two segments and a thumb,
-- under a frame that UEVR drives to the controller grip. Using separate finger parts also lets fingers curl
-- later (grip/trigger, then physical button presses). Material: the game arms' own material, so the colour
-- matches the game. Live: hands_style (1 built, 0 game arms), hands_scale, hands_x/y/z, hands_pitch/yaw/roll.
local FINGERS = { -- y offset (cm, right hand), length of the two segments (cm)
    { y = -2.7, a = 4.2, b = 3.2 }, { y = -0.9, a = 4.6, b = 3.4 }, { y = 0.9, a = 4.4, b = 3.2 }, { y = 2.7, a = 3.6, b = 2.6 } }
local cube = nil
local function part(pawn, parent, mat, x, y, z, sx, sy, sz, yaw)
    local c = add_comp(pawn, "Class /Script/Engine.StaticMeshComponent")
    if c == nil then return nil end
    c:SetStaticMesh(cube)
    if mat ~= nil then pcall(function() c:SetMaterial(0, mat) end) end
    pcall(function() c:SetCollisionEnabled(0) end)
    pcall(function() c:SetCastShadow(false) end)
    local h = struct("ScriptStruct /Script/Engine.HitResult")
    c:K2_AttachToComponent(parent, fname("None"), 0, 0, 0, false)
    c:K2_SetRelativeLocation(vec(x, y, z), false, h, false)
    c:K2_SetRelativeRotation(rot(0, yaw or 0, 0), false, h, false)
    c:SetRelativeScale3D(vec(sx / 100, sy / 100, sz / 100))
    return c
end

local function make_built_hand(pawn, side)
    -- Run 17:42: /Engine/BasicShapes/Cube isn't loaded in the shipping game; try other always-present cubes.
    for _, path in ipairs({ "StaticMesh /Engine/BasicShapes/Cube.Cube", "StaticMesh /Engine/EngineMeshes/Cube.Cube",
                            "StaticMesh /Engine/EditorMeshes/EditorCube.EditorCube", "StaticMesh /Engine/EngineMeshes/Sphere.Sphere" }) do
        if cube == nil then cube = find(path); if cube ~= nil then log("hands: built hands use " .. path) end end
    end
    if cube == nil then log("hands: engine cube mesh not loaded"); return end
    local mat = nil
    pcall(function() mat = pawn.arms:GetMaterial(0) end)
    local root = add_comp(pawn, "Class /Script/Engine.SceneComponent")
    local frame = add_comp(pawn, "Class /Script/Engine.SceneComponent")
    if root == nil or frame == nil then log("hands: AddComponentByClass(SceneComponent) failed"); return end
    st.hand_states[side] = mc_state(root, side)
    st.roots[side] = root
    frame:K2_AttachToComponent(root, fname("None"), 0, 0, 0, false)
    local m = side == 1 and 1 or -1
    local parts = {}
    -- palm: 9 x 8 x 2.4 cm, centred a little forward of and below the grip point
    parts[#parts + 1] = part(pawn, frame, mat, 1.5, 0, -2.5, 9, 8, 2.4)
    for _, f in ipairs(FINGERS) do
        parts[#parts + 1] = part(pawn, frame, mat, 6 + f.a / 2, m * f.y, -2.5, f.a, 1.6, 1.6)
        parts[#parts + 1] = part(pawn, frame, mat, 6 + f.a + f.b / 2 + 0.2, m * f.y, -2.5, f.b, 1.5, 1.5)
    end
    -- thumb on the inner side, angled forward
    parts[#parts + 1] = part(pawn, frame, mat, 2.5, -m * 5.2, -2.0, 5.5, 1.8, 1.8, -m * 35)
    st.hands[side] = frame
    st.hand_parts = st.hand_parts or {}
    st.hand_parts[side] = parts
    st.calibrated[side] = true
    log(string.format("hands: built %s hand (%d parts) on the controller", side == 1 and "right" or "left", #parts))
end

local function pose_built(side)
    local frame = st.hands[side]
    if frame == nil then return end
    local m = side == 1 and 1 or -1
    local h = struct("ScriptStruct /Script/Engine.HitResult")
    pcall(function()
        frame:K2_SetRelativeLocation(vec(cfg.hands_x, m * cfg.hands_y, cfg.hands_z), false, h, false)
        frame:K2_SetRelativeRotation(rot(cfg.hands_pitch, m * cfg.hands_yaw, m * cfg.hands_roll), false, h, false)
        frame:SetRelativeScale3D(vec(cfg.hands_scale, cfg.hands_scale, cfg.hands_scale))
    end)
end


-- Hands, v5 "mannequin" style (user 16:40: "try this first"): Epic's UE4 mannequin ships inside the game's pak
-- (DynamicGravityCharacter plugin content) with fully rigged fingers, but the game never loads it. Try to get it:
-- (1) already in memory, (2) KismetSystemLibrary soft-path load, then pose a copy as in v3 (one hand subtree kept).
-- Every attempt is logged; if none works the built hands are used instead.
local MANNEQUIN = "/DynamicGravityCharacter/Mannequin/Character/Mesh/SK_Mannequin.SK_Mannequin"
local mannequin, mannequin_tried = nil, false
local function load_mannequin()
    if mannequin_tried then return mannequin end
    mannequin_tried = true
    mannequin = find("SkeletalMesh " .. MANNEQUIN)
    log("mannequin: in memory: " .. tostring(mannequin ~= nil))
    if mannequin ~= nil then return mannequin end
    local kslib = nil
    local c = find("Class /Script/Engine.KismetSystemLibrary")
    if c ~= nil then pcall(function() kslib = c:get_class_default_object() end) end
    if kslib == nil then log("mannequin: KismetSystemLibrary not found"); return nil end
    local ok, err = pcall(function()
        local sp = kslib:MakeSoftObjectPath(MANNEQUIN)
        log("mannequin: MakeSoftObjectPath ok")
        local ref = kslib:Conv_SoftObjPathToSoftObjRef(sp)
        log("mannequin: soft reference ok")
        local o = nil
        if not pcall(function() o = kslib:LoadAsset_Blocking(ref) end) then log("mannequin: LoadAsset_Blocking not available") end
        if o == nil then o = kslib:Conv_SoftObjectReferenceToObject(ref) end
        mannequin = o
    end)
    log("mannequin: soft-path load " .. (ok and (mannequin ~= nil and "succeeded" or "returned nothing") or ("failed: " .. tostring(err))))
    if mannequin == nil then mannequin = find("SkeletalMesh " .. MANNEQUIN) end
    return mannequin
end

local function make_mannequin_hand(pawn, side, mesh)
    local comp = add_comp(pawn, "Class /Script/Engine.PoseableMeshComponent")
    if comp == nil then return false end
    comp:SetSkeletalMesh(mesh, true)
    pcall(function() comp:SetCollisionEnabled(0) end)
    pcall(function() comp:SetCastShadow(false) end)
    pcall(function() comp:SetBoundsScale(cfg.hands_bounds) end)
    -- Run 17:48: KelSkin hand found (16 finger bones) but nothing visible, while the same posing showed the game
    -- arms. Log its materials; hands_force_mat=1 (live) swaps in the game arms' material to tell a material
    -- problem apart from a geometry/placement one.
    pcall(function()
        local n, list = comp:GetNumMaterials(), {}
        for i = 0, n - 1 do local m = comp:GetMaterial(i); list[#list + 1] = i .. "=" .. (m and m:get_fname():to_string() or "nil") end
        log("hands: mesh materials " .. table.concat(list, " "))
        if cfg.hands_force_mat ~= 0 then
            local am = pawn.arms:GetMaterial(0)
            for i = 0, n - 1 do comp:SetMaterial(i, am) end
            log("hands: materials replaced with the game arms' material (hands_force_mat=1)")
        end
    end)
    st.hands[side] = comp
    st.hand_states[side] = mc_state(comp, side)
    st.calibrated[side] = true
    local hb, nb, cands = find_hand_bone(comp, side)
    st.hand_bone[side] = hb
    st.hand_cands = st.hand_cands or {}
    st.hand_cands[side] = cands
    log(string.format("hands: %s mannequin hand (%d bones), hand bone %s", side == 1 and "right" or "left", nb or -1, tostring(hb)))
    if hb == nil then comp:SetVisibility(false, false); return false end
    pose_hand(side)
    return true
end


-- Hands, v6 "PolyOne" style (user 2026-11-29: switch to PolyOne Studio's "Free Pack - VR Hands (Rigged)", CC-BY 4.0,
-- https://skfb.ly/pMPEH). The game can't load a new skeletal mesh without a cooked pak, but it ships the
-- ProceduralMeshComponent plugin: one ProceduralMeshComponent per hand on the controller frame, marked by
-- BoundsScale 9000 + side; votv_controls.dll (hand_mesh.hpp) finds it, builds the mesh from scripts\votv_hand_mesh.txt
-- and curls the fingers from trigger / grip / face buttons. Mesh origin = wrist, +X fingers, +Z back of the hand.
-- Live: handsp_x/y/z (cm), handsp_pitch/yaw/roll (deg, yaw and roll mirrored on the left hand), hands_scale,
-- frame placement as the built hands (hands_x/y/z/pitch/yaw/roll).
st.poly, st.hold, st.roots = {}, {}, {}
-- Flashlight grip (user 2026-11-29: "flashlight actually held in the hand with a matching hand pose"; round 2: full
-- wrap, thumb over the top, no clipping, head past the index finger). While the light is on, the flashlight hand turns
-- so the barrel runs along the controller's forward axis and the plugin blends it into the hold pose
-- (handsp_hold_* in votv_controls.txt). GRIP = a point on the barrel axis in mesh space (cm); the axis lies across
-- the palm, tilted flash_hold_tilt degrees (index end towards the fingers, as in a real power grip). Fitted offline
-- around the game's flashlight mesh (barrel radius 3.1 cm, grip section at model x = -5) on 2026-11-29.
local GRIP = { x = 6, z = -3.67 }
local function place_poly(side)
    local c = st.poly[side]
    if c == nil then return end
    local m = side == 1 and 1 or -1
    local h = struct("ScriptStruct /Script/Engine.HitResult")
    pcall(function()
        if st.hold[side] then
            -- barrel axis (thumb side) -> forward, mesh Z (back of hand) -> outwards (+Y right hand), so mesh X
            -- (fingers) points down, tipped forward by the tilt; then the grip point goes onto the controller (plus
            -- flash_hold_x/y/z).
            local s, k = math.sin(math.rad(cfg.flash_hold_tilt)), math.cos(math.rad(cfg.flash_hold_tilt))
            c:K2_SetRelativeRotation(kml:MakeRotFromXZ(vec(s, 0, -k), vec(0, m, 0)), false, h, false)
            c:K2_SetRelativeLocation(vec(cfg.flash_hold_x - s * GRIP.x, m * cfg.flash_hold_y - m * GRIP.z, cfg.flash_hold_z + k * GRIP.x), false, h, false)
        elseif st.broom and st.broom[side] and kml then
            -- holding a broom (votv_controls.dll): handsp_* plus grab_broom_hand_* (y, yaw, roll mirrored on the left hand).
            -- The extra turn is applied in the mesh's own axes (ComposeRotators: first the broom turn, then handsp); the dll
            -- keeps the broom relative to the mesh without it, so the broom turns with the hand.
            c:K2_SetRelativeLocation(vec(cfg.handsp_x + cfg.grab_broom_hand_x, m * (cfg.handsp_y + cfg.grab_broom_hand_y), cfg.handsp_z + cfg.grab_broom_hand_z), false, h, false)
            c:K2_SetRelativeRotation(kml:ComposeRotators(rot(cfg.grab_broom_hand_pitch, m * cfg.grab_broom_hand_yaw, m * cfg.grab_broom_hand_roll),
                rot(cfg.handsp_pitch, m * cfg.handsp_yaw, m * cfg.handsp_roll)), false, h, false)
        else
            c:K2_SetRelativeLocation(vec(cfg.handsp_x, m * cfg.handsp_y, cfg.handsp_z), false, h, false)
            c:K2_SetRelativeRotation(rot(cfg.handsp_pitch, m * cfg.handsp_yaw, m * cfg.handsp_roll), false, h, false)
        end
    end)
end

-- Where the light sits on the flashlight hand's mesh: on the barrel axis, flash_hold_beam ahead of the grip point
-- (just past the flashlight's head; the model hangs off the light at flash_model_x).
local function light_on_hand(side)
    local m = side == 1 and 1 or -1
    local h = struct("ScriptStruct /Script/Engine.HitResult")
    local s, k = math.sin(math.rad(cfg.flash_hold_tilt)), math.cos(math.rad(cfg.flash_hold_tilt))
    st.light:K2_SetRelativeLocation(vec(GRIP.x + s * cfg.flash_hold_beam, -m * k * cfg.flash_hold_beam, GRIP.z), false, h, false)
    local r = rot(0, -m * (90 - cfg.flash_hold_tilt), 0)
    -- flash_hold_pitch/yaw/roll: extra turn set in the in-headset menu (Flashlight > Held flashlight); mirrored for the left hand
    if kml then r = kml:ComposeRotators(rot(cfg.flash_hold_pitch, m * cfg.flash_hold_yaw, m * cfg.flash_hold_roll), r) end
    st.light:K2_SetRelativeRotation(r, false, h, false)
end

local function make_poly_hand(pawn, side)
    local root = add_comp(pawn, "Class /Script/Engine.SceneComponent")
    local frame = add_comp(pawn, "Class /Script/Engine.SceneComponent")
    local c = add_comp(pawn, "Class /Script/ProceduralMeshComponent.ProceduralMeshComponent")
    if root == nil or frame == nil or c == nil then log("hands: PolyOne: AddComponentByClass failed (ProceduralMeshComponent class " .. tostring(find("Class /Script/ProceduralMeshComponent.ProceduralMeshComponent") ~= nil) .. ")"); return false end
    st.hand_states[side] = mc_state(root, side)
    st.roots[side] = root   -- run 18:16: missing here, so the holster never saw the hand (distance 1e9)
    frame:K2_AttachToComponent(root, fname("None"), 0, 0, 0, false)
    c:K2_AttachToComponent(frame, fname("None"), 0, 0, 0, false)
    pcall(function() c:SetCollisionEnabled(0) end)
    pcall(function() c:SetCastShadow(false) end)
    local mat = nil
    -- hands_mat=1: the player body material (mesh_playerVisible = kerfurOmega_KelSkin, slot "inst_kel4_body",
    -- texture tex_kel3_skin); the dll maps the UVs onto its glove/skin area (handsp_skin). The game's own FP arms
    -- material (inst_kel_body) is WhiteSquareTexture, hence the white hands. hands_mat=0 = old arms material.
    if cfg.hands_mat ~= 0 then pcall(function()
        local src = pawn.mesh_playerVisible
        for i = 0, src:GetNumMaterials() - 1 do
            local m = src:GetMaterial(i)
            if m ~= nil and m:get_fname():to_string():lower():find("body") then mat = m; break end
        end
    end) end
    if mat == nil then pcall(function() mat = pawn.arms:GetMaterial(0) end) end
    if mat ~= nil then pcall(function() c:SetMaterial(0, mat) end) end
    log("hands: PolyOne material " .. (mat and mat:get_fname():to_string() or "nil"))
    pcall(function() c:SetBoundsScale(9000 + side) end)   -- marker for votv_controls.dll (it resets it to 20)
    pcall(function() c.BoundsScale = 9000 + side end)
    st.poly[side] = c
    st.hands[side] = frame
    st.calibrated[side] = true
    place_poly(side)
    log(string.format("hands: PolyOne %s hand spawned, waiting for votv_controls.dll to build the mesh", side == 1 and "right" or "left"))
    return true
end

local function calibrate_hand(side) end   -- v1 leftover, nothing to measure in v2
local function apply_hand_offsets() for side = 0, 1 do if st.hand_bone and st.hand_bone[side] then pose_hand(side) else pose_built(side); place_poly(side) end end end

-- ===== Flashlight: body holster, glow, lit lens, self-blind (flashlight thread, 2026-11-29) =====
-- User 2026-11-29: "flash light should have a physical holster placement on the body, so I can pull it out and then
-- ... turn it on and off with the press of a button on the matching controller"; "when I look at the flashlights
-- bulb, it looks like it is shut off"; "if I point the flashlight to my face, I should be blinded"; "the vr hands
-- doesn't receive light from the flashlight".
-- Holster (flash_holster=1, PolyOne hands only): a point on the body, flash_holster_x/y/z cm (forward / right /
-- down) from the head in the body's yaw. The body yaw follows the head yaw outside flash_holster_follow degrees and
-- settles towards it at flash_holster_settle per second while the head is level, so looking down at the holster
-- doesn't move it. The stowed flashlight hangs there (beam pitched flash_holster_pitch). Grip on the flash_hand
-- within flash_holster_r cm: votv_controls.dll keeps that grip from the game and sends "grab", which draws or stows
-- (the flashlight stays in the hand after the grip is let go: the left grip is also the button layer). Stowing turns
-- the light off (flash_stow_off) the way the game's F tap does (mainPlayer_C.flashlight = false; "Flashlight Update").
-- While drawn, the dll makes that hand's stick click the game's flashlight key (tap on/off, hold = beam mode; user
-- 18:36, was the trigger; left: only with the stick centred, else run), and the
-- right stick click no longer sends F (ctl_stick_flashlight).
-- Glow (flash_glow): a small point light just ahead of the lens, as the game's own crank flashlight has
-- (prop_equipment_flashlight_c.PointLight: intensity 150, radius 20, no shadows, 5 cm ahead), so the lens, the
-- holding hand and anything close get light. Lit lens (flash_lit): while on, the model swaps to the game's own
-- /Game/meshes/flashlight/inst_flashlight_lit (tex_fleshlight_glow). Self-blind (flash_blind): when the beam points
-- at the head (within flash_blind_cone degrees, closer than flash_blind_dist cm) and the face looks into it, the
-- player camera's exposure bias rises up to flash_blind_ev stops (rate flash_blind_up per s, fades at
-- flash_blind_down), the same Camera.PostProcessSettings the game itself writes (mainPlayer_C, DOF and blendables).
local function norm180(a) a = a % 360; if a > 180 then a = a - 360 end; return a end
local function holster_mode() return cfg.flash_holster ~= 0 and cfg.hands_style == 4 and st.poly[cfg.flash_hand] ~= nil and st.holster ~= nil end
local function dist3(a, b) return math.sqrt((a.X - b.X) ^ 2 + (a.Y - b.Y) ^ 2 + (a.Z - b.Z) ^ 2) end

local function load_object(kind, path)
    local o = find(kind .. " " .. path)
    if o ~= nil then return o end
    -- run 18:08: "lit lens material NOT found"; each step now logs, so the next run shows which one fails
    local step = "KismetSystemLibrary"
    local ok, err = pcall(function()
        local k = find("Class /Script/Engine.KismetSystemLibrary"):get_class_default_object()
        step = "MakeSoftObjectPath"; local sp = k:MakeSoftObjectPath(path)
        step = "Conv_SoftObjPathToSoftObjRef"; local ref = k:Conv_SoftObjPathToSoftObjRef(sp)
        step = "LoadAsset_Blocking"; local ok2, e2 = pcall(function() o = k:LoadAsset_Blocking(ref) end)
        if not ok2 then log("load " .. path .. ": LoadAsset_Blocking failed: " .. tostring(e2)) end
        step = "Conv_SoftObjectReferenceToObject"; if o == nil then o = k:Conv_SoftObjectReferenceToObject(ref) end
    end)
    o = o or find(kind .. " " .. path)
    log("load " .. path .. ": " .. (o ~= nil and "ok" or (ok and "returned nothing" or ("failed at " .. step .. ": " .. tostring(err)))))
    return o
end

-- Head: a scene component UEVR drives to the HMD (motion controller state hand 2). If UEVR doesn't move it (it
-- stays on the pawn or sits on a controller), the game camera is used instead; logged once.
local function make_head(pawn)
    local c = add_comp(pawn, "Class /Script/Engine.SceneComponent")
    if c == nil then return end
    st.head = c
    pcall(function() st.head_state = mc_state(c, 2) end)
    st.head_ok, st.head_t = nil, 0
end
local function head_pose(pawn)
    if st.head ~= nil and st.head_ok ~= false then
        local l = st.head:K2_GetComponentLocation()
        if st.head_ok == nil then
            local a = pawn:K2_GetActorLocation()
            local on_hand = false
            for side = 0, 1 do if st.roots[side] ~= nil and dist3(l, st.roots[side]:K2_GetComponentLocation()) < 2 then on_hand = true end end
            if st.t > 3 then
                st.head_ok = dist3(l, a) > 1 and not on_hand
                local cl = pawn.Camera:K2_GetComponentLocation()
                log(string.format("flashlight: head tracking %s (HMD component %.0f cm from the pawn, %.0f cm from the game camera)",
                    st.head_ok and "from the HMD" or "falls back to the game camera", dist3(l, a), dist3(l, cl)))
            end
        end
        if st.head_ok ~= false then return l, st.head:K2_GetComponentRotation() end
    end
    local cam = pawn.Camera
    return cam:K2_GetComponentLocation(), cam:K2_GetComponentRotation()
end

local function make_holster(pawn)
    local c = add_comp(pawn, "Class /Script/Engine.SceneComponent")
    if c == nil then log("flashlight: holster component failed"); return end
    st.holster, st.drawn, st.body_rel = c, false, nil
    log("flashlight: holster made (stowed)")
end

local function place_holster(pawn, delta)
    local hl, hr = head_pose(pawn)
    local pyaw = pawn:K2_GetActorRotation().Yaw
    local rel = norm180(hr.Yaw - pyaw)
    if st.body_rel == nil then st.body_rel = rel end
    local d, dz = norm180(rel - st.body_rel), cfg.flash_holster_follow
    if d > dz then st.body_rel = st.body_rel + d - dz elseif d < -dz then st.body_rel = st.body_rel + d + dz end
    if math.abs(hr.Pitch) < 30 then st.body_rel = st.body_rel + norm180(rel - st.body_rel) * math.min(1, delta * cfg.flash_holster_settle) end
    local yaw = pyaw + st.body_rel
    local c, s = math.cos(math.rad(yaw)), math.sin(math.rad(yaw))
    local x, y = cfg.flash_holster_x, cfg.flash_holster_y
    local loc = vec(hl.X + c * x - s * y, hl.Y + s * x + c * y, hl.Z + cfg.flash_holster_z)
    st.holster:K2_SetWorldLocationAndRotation(loc, rot(cfg.flash_holster_pitch, yaw + cfg.flash_holster_yaw, cfg.flash_holster_roll), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
    return loc
end

-- Light (and the model and glow hanging off it) on the hand when drawn, else in the holster at the same grip point.
local function attach_light()
    if st.light == nil then return end
    if holster_mode() and not st.drawn then
        local h = struct("ScriptStruct /Script/Engine.HitResult")
        st.light:K2_AttachToComponent(st.holster, fname("None"), 0, 0, 0, false)
        st.light:K2_SetRelativeLocation(vec(cfg.flash_hold_beam, 0, 0), false, h, false)
        st.light:K2_SetRelativeRotation(rot(0, 0, 0), false, h, false)
    elseif st.poly[cfg.flash_hand] ~= nil and st.light_state == nil then
        st.light:K2_AttachToComponent(st.poly[cfg.flash_hand], fname("None"), 0, 0, 0, false)
        light_on_hand(cfg.flash_hand)
    end
end

local function game_flashlight_off(pawn)
    local on = false
    pcall(function() on = pawn.flashlight == true end)
    if not on then return end
    local ok, err = pcall(function() pawn.flashlight = false; pawn["Flashlight Update"](pawn) end)
    log("flashlight: stowed while on, turned off the game's way " .. (ok and "ok" or ("FAILED: " .. tostring(err))))
end

local function equipped(pawn)
    local e = true
    pcall(function() local v = pawn.equipped_Flashlight; if v ~= nil then e = v == true end end)
    return e
end

local function update_holster(pawn, delta)
    if not holster_mode() then st.near = false; return end
    local loc = place_holster(pawn, delta)
    local eq = equipped(pawn)
    if not eq and st.drawn then st.drawn = false; attach_light(); log("flashlight: not equipped any more, back to the holster") end
    -- distance from the hand (controller) to the stowed flashlight's barrel: grip point to lens (run 18:08: a grab at
    -- one point 15 cm wide never fired)
    local root = st.roots[cfg.flash_hand]
    local hd = 1e9
    if root ~= nil then
        local p = root:K2_GetComponentLocation()
        local f = st.holster:GetForwardVector()
        local t = (p.X - loc.X) * f.X + (p.Y - loc.Y) * f.Y + (p.Z - loc.Z) * f.Z
        t = math.max(-8, math.min(cfg.flash_hold_beam, t))
        hd = dist3(p, { X = loc.X + f.X * t, Y = loc.Y + f.Y * t, Z = loc.Z + f.Z * t })
        -- drawn: the flashlight is on the hand, so stowing = the hand back at the holster's grip point
        if st.drawn then hd = dist3(p, loc) end
    end
    local was = st.near
    st.near = eq and hd < cfg.flash_holster_r
    if st.near ~= was then log(string.format("flashlight: hand %s the holster (%.0f cm)", st.near and "at" or "left", hd)) end
    st.diag_t = (st.diag_t or 0) + delta
    if cfg.hand_log_s > 0 and st.diag_t > 5 and not st.drawn then
        st.diag_t = 0
        local hl = head_pose(pawn)
        log(string.format("flashlight: holster %.0f cm below the head, hand %.0f cm from it, equipped %s", hl.Z - loc.Z, hd, tostring(eq)))
    end
    if st_grab ~= nil then
        local side, flag = st_grab:match("grip (%d) (%d)")
        side, flag = tonumber(side), tonumber(flag)
        st_grab = nil
        if side == cfg.flash_hand then log(string.format("flashlight: grip pressed, hand %.0f cm from the holster, %s", hd, st.drawn and "drawn" or "stowed")) end
        if side == cfg.flash_hand and eq and (flag == 1 or hd < cfg.flash_holster_r) then
            st.drawn = not st.drawn
            if not st.drawn and cfg.flash_stow_off ~= 0 then game_flashlight_off(pawn) end
            attach_light()
            log("flashlight: " .. (st.drawn and "drawn from" or "put back in") .. " the holster")
        end
    end
end

local function make_glow(pawn)
    if cfg.flash_glow == 0 or st.light == nil then return end
    local g = add_comp(pawn, "Class /Script/Engine.PointLightComponent")
    if g == nil then log("flashlight: glow light failed"); return end
    pcall(function() g:SetMobility(2) end)
    pcall(function() g:SetCastShadows(false) end)
    pcall(function() g:SetSourceRadius(10) end)
    pcall(function() g:SetIntensity(cfg.flash_glow_int) end)
    pcall(function() g:SetAttenuationRadius(cfg.flash_glow_radius) end)
    pcall(function() g:SetLightColor(st.light:GetLightColor(), true) end)
    g:K2_AttachToComponent(st.light, fname("None"), 0, 0, 0, false)
    g:K2_SetRelativeLocation(vec(cfg.flash_glow_x, 0, 0), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
    g:SetVisibility(false, false)
    st.glow = g
    log("flashlight: glow light made")
end

local function update_blind(pawn, delta)
    local target = 0
    if cfg.flash_blind ~= 0 and st.light_on and st.light ~= nil then
        local hl, hr = head_pose(pawn)
        local ll, lf = st.light:K2_GetComponentLocation(), st.light:GetForwardVector()
        local dx, dy, dz = hl.X - ll.X, hl.Y - ll.Y, hl.Z - ll.Z
        local d = math.sqrt(dx * dx + dy * dy + dz * dz)
        if d > 1 and d < cfg.flash_blind_dist then
            local ang = math.deg(math.acos(math.max(-1, math.min(1, (dx * lf.X + dy * lf.Y + dz * lf.Z) / d))))
            local hf = kml:GetForwardVector(hr)
            local face = -(dx * hf.X + dy * hf.Y + dz * hf.Z) / d   -- 1 = looking straight into the light
            if ang < cfg.flash_blind_cone and face > 0.2 then
                target = (1 - ang / cfg.flash_blind_cone) * math.sqrt(1 - d / cfg.flash_blind_dist) * math.min(1, (face - 0.2) / 0.5)
            end
        end
    end
    local rate = target > (st.blind or 0) and cfg.flash_blind_up or cfg.flash_blind_down
    st.blind = (st.blind or 0) + (target - (st.blind or 0)) * math.min(1, delta * rate)
    if st.blind < 0.002 and not st.blind_set then return end
    local cam = pawn.Camera
    local pps = cam.PostProcessSettings
    if st.blind_saved == nil then st.blind_saved = { on = pps.bOverride_AutoExposureBias, bias = pps.AutoExposureBias } end
    if st.blind < 0.002 then
        pps.bOverride_AutoExposureBias = st.blind_saved.on; pps.AutoExposureBias = st.blind_saved.bias
        if st.blind_copy then cam.PostProcessSettings = pps end
        st.blind_set = false; log("flashlight: glare over")
        return
    end
    local base = st.blind_saved.on and st.blind_saved.bias or 0
    pps.bOverride_AutoExposureBias = true
    pps.AutoExposureBias = base + st.blind * cfg.flash_blind_ev
    if st.blind_copy then cam.PostProcessSettings = pps end
    if not st.blind_set then
        st.blind_set = true
        -- struct access may be a copy; if the write didn't reach the camera, write the whole struct back from now on
        local now = cam.PostProcessSettings.AutoExposureBias
        if math.abs((now or 0) - pps.AutoExposureBias) > 0.01 then st.blind_copy = true; cam.PostProcessSettings = pps end
        log(string.format("flashlight: glare start (beam in the face), exposure bias %.2f %s", pps.AutoExposureBias, st.blind_copy and "(struct written back)" or "(in place)"))
    end
end


-- Run 16:55 (user): "my player body is stuck to my left hand" with only the flashlight attached, so moving the
-- game's own light_R drags other parts of the player with it. The game's light stays where it is (dark: its
-- intensity is moved to ours each tick) and our own SpotLight on the controller shines instead.
local function make_flashlight(pawn)
    local light = nil
    pcall(function() light = pawn.light_R end)
    if light == nil then log("flashlight: pawn.light_R not found"); return end
    -- Run 17:51 (user): good from a distance, keypad washes out close up. The game's light probably isn't
    -- inverse-squared (intensity 0.2 only works that way), and that flag only applies before the light registers,
    -- so the light is added deferred, its falloff copied, then finished.
    local mine = nil
    pcall(function()
        mine = pawn:AddComponentByClass(find("Class /Script/Engine.SpotLightComponent"), true, identity(), true)
        mine.bUseInverseSquaredFalloff = light.bUseInverseSquaredFalloff
        mine.LightFalloffExponent = light.LightFalloffExponent
        pawn:FinishAddComponent(mine, true, identity())
        log(string.format("flashlight: falloff copied: inverse-squared %s exponent %s", tostring(mine.bUseInverseSquaredFalloff), tostring(mine.LightFalloffExponent)))
    end)
    if mine == nil then mine = add_comp(pawn, "Class /Script/Engine.SpotLightComponent") end
    if mine == nil then log("flashlight: AddComponentByClass(SpotLightComponent) failed"); return end
    -- Run 16:59: our light gave no light. Runtime-added lights must be Movable, and the game's light may use
    -- light units and an IES profile (Narrow10000 is referenced by the player), so copy those too.
    pcall(function() mine:SetMobility(2) end)
    pcall(function() mine.IntensityUnits = light.IntensityUnits end)
    pcall(function() mine:SetIESTexture(light.IESTexture) end)
    -- Run 17:19: the game light reads intensity 0.2 (unitless) with an IES profile; copying that gave no
    -- visible light. Our light uses its own brightness instead: flash_intensity (live), IES brightness off.
    -- flash_copy_game=1 (user 16:45: "can't you just copy the games default brightness?"): copy the game light's
    -- IES brightness setup exactly (property writes plus setters), then log what our light ended up with.
    if cfg.flash_copy_game ~= 0 then
        pcall(function() mine.bUseIESBrightness = light.bUseIESBrightness end)
        pcall(function() mine:SetUseIESBrightness(light.bUseIESBrightness) end)
        pcall(function() mine.IESBrightnessScale = light.IESBrightnessScale end)
        pcall(function() mine:SetIESBrightnessScale(light.IESBrightnessScale) end)
    else
        pcall(function() mine:SetUseIESBrightness(false) end)
    end
    pcall(function() mine:SetSourceRadius(light.SourceRadius) end)
    pcall(function() mine:SetIntensity(cfg.flash_copy_game ~= 0 and light.Intensity or cfg.flash_intensity) end)
    pcall(function()
        log(string.format("flashlight: game light IESbright %s scale %s IES %s | ours IESbright %s scale %s IES %s intensity %s units %s",
            tostring(light.bUseIESBrightness), tostring(light.IESBrightnessScale), tostring(light.IESTexture and light.IESTexture:get_fname():to_string()),
            tostring(mine.bUseIESBrightness), tostring(mine.IESBrightnessScale), tostring(mine.IESTexture and mine.IESTexture:get_fname():to_string()),
            tostring(mine.Intensity), tostring(mine.IntensityUnits)))
    end)
    pcall(function() mine:SetAttenuationRadius(light.AttenuationRadius) end)
    pcall(function() mine:SetOuterConeAngle(light.OuterConeAngle) end)
    pcall(function() mine:SetInnerConeAngle(light.InnerConeAngle) end)
    pcall(function() mine:SetLightColor(light:GetLightColor(), true) end)
    pcall(function() mine:SetCastShadows(light.CastShadows) end)
    st.game_light, st.light, st.light_int = light, mine, 0
    pcall(function()
        log(string.format("flashlight: game light intensity %s units %s radius %s cones %s/%s IES %s mobility %s",
            tostring(light.Intensity), tostring(light.IntensityUnits), tostring(light.AttenuationRadius),
            tostring(light.InnerConeAngle), tostring(light.OuterConeAngle), tostring(light.IESTexture ~= nil), tostring(light.Mobility)))
    end)
    if cfg.hands_style == 4 and cfg.flash_hold ~= 0 and st.poly[cfg.flash_hand] ~= nil then
        if cfg.flash_holster ~= 0 then make_head(pawn); make_holster(pawn) end
        attach_light()
        make_glow(pawn)
        log("flashlight: light " .. (holster_mode() and "in the body holster" or ("held in the " .. (cfg.flash_hand == 1 and "right" or "left") .. " hand")))
        return
    end
    st.light_state = mc_state(mine, cfg.flash_hand)
    set_offset(st.light_state, cfg.flash_x, cfg.flash_y, cfg.flash_z)
    log("flashlight: own light on the " .. (cfg.flash_hand == 1 and "right" or "left") .. " controller (game light left in place, dimmed)")
end

-- Each tick: our light is on when the game's is, and takes over its intensity (the game may change it: battery,
-- hold-F beam modes); the game's light is kept at 0 so only ours shines.
local function sync_light()
    local g, m = st.game_light, st.light
    if g == nil or m == nil then return end
    local on = g:IsVisible()
    local gi = g.Intensity
    if gi ~= nil and gi > 0 then st.game_int = gi; g:SetIntensity(0) end
    if on ~= st.light_on then
        st.light_on = on; m:SetVisibility(on, false); log("flashlight light " .. (on and "on" or "off"))
        if st.glow ~= nil then pcall(function() st.glow:SetVisibility(on and cfg.flash_glow ~= 0, false) end) end
        if st.torch ~= nil and st.lit_mat ~= nil then pcall(function() st.torch:SetMaterial(0, (on and cfg.flash_lit ~= 0) and st.lit_mat or st.plain_mat) end) end
    end
    -- copy the game's intensity only when our light got the game's falloff mode too; otherwise it would be dark
    local same_falloff = false
    pcall(function() same_falloff = m.bUseInverseSquaredFalloff == g.bUseInverseSquaredFalloff end)
    local want = (cfg.flash_copy_game ~= 0 and same_falloff and st.game_int) or cfg.flash_intensity
    if want ~= nil and m.Intensity ~= want then m:SetIntensity(want) end
end

local function make_torch_model(pawn)
    local mesh = find("StaticMesh /Game/meshes/flashlight/flashlight.flashlight")
    if mesh == nil then return false end   -- not loaded yet; retried
    local comp = add_comp(pawn, "Class /Script/Engine.StaticMeshComponent")
    if comp == nil then log("flashlight: AddComponentByClass(StaticMeshComponent) failed"); return true end
    comp:SetStaticMesh(mesh)
    pcall(function()
        local n, list = comp:GetNumMaterials(), {}
        for i = 0, n - 1 do local m = comp:GetMaterial(i); list[#list + 1] = i .. "=" .. (m and m:get_fname():to_string() or "nil") end
        log("flashlight model materials: " .. table.concat(list, " "))
    end)
    if cfg.flash_lens_slot >= 0 then pcall(function() comp:SetMaterial(cfg.flash_lens_slot, comp:GetMaterial(0)) end) end
    pcall(function() st.plain_mat = comp:GetMaterial(0) end)
    st.lit_mat = load_object("MaterialInstanceConstant", "/Game/meshes/flashlight/inst_flashlight_lit.inst_flashlight_lit")
    log("flashlight: lit lens material " .. (st.lit_mat ~= nil and "loaded" or "NOT found"))
    if st.lit_mat ~= nil and st.light_on and cfg.flash_lit ~= 0 then pcall(function() comp:SetMaterial(0, st.lit_mat) end) end
    pcall(function() comp:SetCollisionEnabled(0) end)
    pcall(function() comp:SetCastShadow(false) end)
    comp:SetVisibility(false, false)
    st.torch = comp
    -- Run 16:49 (user): the model pointed back at the player. It now hangs off the light itself (which UEVR
    -- drives from the controller), turned by flash_model_yaw (live, default 180 degrees).
    if st.light ~= nil then
        comp:K2_AttachToComponent(st.light, fname("None"), 0, 0, 0, false)   -- keep relative location/rotation/scale
        comp:K2_SetRelativeRotation(rot(0, cfg.flash_model_yaw, 0), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
        -- Run 17:30: the model's top rendered white. Its only material is the normal inst_flashlight, so the
        -- likely cause is our light sitting inside the model and blowing it out. Keep the model behind the light.
        comp:K2_SetRelativeLocation(vec(cfg.flash_model_x, 0, 0), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
    else
        st.torch_state = mc_state(comp, cfg.flash_hand)
    end
    log("flashlight: model attached to the light, turned " .. cfg.flash_model_yaw .. " deg")
    return true
end

local function setup(pawn)
    st.pawn = pawn
    st.hands, st.hand_states, st.hand_base, st.calibrated, st.hand_bone = {}, {}, {}, {}, {}
    st.poly, st.hold, st.roots = {}, {}, {}
    st.head, st.head_state, st.head_ok, st.holster, st.drawn, st.near, st.body_rel, st.glow = nil, nil, nil, nil, false, false, nil, nil
    st.lit_mat, st.plain_mat, st.blind, st.blind_set, st.blind_saved, st.blind_copy = nil, nil, 0, false, nil, nil
    st.light, st.light_state, st.torch, st.torch_state, st.torch_vis = nil, nil, nil, nil, nil
    st.game_light, st.light_on, st.light_int = nil, nil, 0
    if not libs() then log("setup: Kismet libraries not found"); return end
    if cfg.hands_show ~= 0 then
        -- Style 3 (2026-11-27 pak search for the user): the game has no rigged Dr. Kel with fingers (his models
        -- are posed static meshes, kel3Pose_stand etc., and the player body kel_lmao has 6 bones), but the player
        -- Blueprint references kerfurOmega_KelSkin, a Kel-skinned Kerfur Omega with finger bones, so it's loaded.
        local mm = nil
        if cfg.hands_style == 4 then
            local ok = make_poly_hand(pawn, 1) and make_poly_hand(pawn, 0)
            if ok then apply_hand_offsets(); if cfg.flash_on ~= 0 then make_flashlight(pawn) end; return end
            log("hands: PolyOne hands failed, falling back to built hands")
        end
        if cfg.hands_style == 3 then
            mm = find("SkeletalMesh /Game/meshes/kerfurAnthro/sk/kerfurOmega_KelSkin.kerfurOmega_KelSkin")
            log("hands: kerfurOmega_KelSkin in memory: " .. tostring(mm ~= nil))
        end
        if mm == nil and cfg.hands_style >= 2 then mm = load_mannequin() end
        if mm ~= nil then make_mannequin_hand(pawn, 1, mm); make_mannequin_hand(pawn, 0, mm)
        elseif cfg.hands_style >= 1 then make_built_hand(pawn, 1); make_built_hand(pawn, 0); apply_hand_offsets()
        else make_hand(pawn, 1); make_hand(pawn, 0) end
    end
    if cfg.flash_on ~= 0 then make_flashlight(pawn) end
end


local diag_t = 0
local function hand_diag(delta)
    if cfg.hand_log_s <= 0 then return end
    diag_t = diag_t + delta
    if diag_t < 3 then return end
    diag_t = 0
    for side = 0, 1 do
        local c, b = st.hands[side], st.hand_bone and st.hand_bone[side]
        if c ~= nil and b ~= nil then
            pcall(function()
                local cl = c:K2_GetComponentLocation()
                local bl = c:GetBoneLocationByName(fname(b), 0)   -- world space
                local bo = c.Bounds
                log(string.format("hands diag %s: visible %s, comp (%.0f %.0f %.0f), bone %s (%.0f %.0f %.0f) %.1f cm from comp, bounds r %.0f",
                    side == 1 and "R" or "L", tostring(c:IsVisible()), cl.X, cl.Y, cl.Z, b, bl.X, bl.Y, bl.Z,
                    math.sqrt((bl.X - cl.X) ^ 2 + (bl.Y - cl.Y) ^ 2 + (bl.Z - cl.Z) ^ 2), bo and bo.SphereRadius or -1))
            end)
        end
    end
end

-- Sleep (mainGamemode.txt 3AC9..3CD5): the game possesses a playerSleepingPawn_C and shows a fixed camera outside
-- the base (sleepCam) until wake (421A..4289, back to mainPlayer). Our hands, holster and flashlight model stay on
-- mainPlayer but UEVR keeps them on the controllers/HMD, so they floated in that view (user 2026-12-01: "I can see my
-- hands in it"). Hidden while asleep, shown again on wake (the flashlight model and glow redo their own visibility).
local function set_asleep(on)
    st.asleep = on
    local show = not on and cfg.hands_show ~= 0
    for side = 0, 1 do
        -- PolyOne: only the mesh (the hand roots can carry our flashlight light, whose visibility sync_light owns)
        if st.poly[side] ~= nil then pcall(function() st.poly[side]:SetVisibility(show, false) end)
        elseif st.hands[side] ~= nil then pcall(function() st.hands[side]:SetVisibility(show, true) end) end
    end
    if on then
        for _, k in ipairs({ "torch", "glow", "light" }) do if st[k] ~= nil then pcall(function() st[k]:SetVisibility(false, false) end) end end
    else
        st.torch_vis, st.light_on = nil, nil   -- the tick below re-applies the model, light and glow from the game's state
    end
    log(on and "sleep: hands, holster and flashlight model hidden (the game shows its sleep camera, the player isn't there)"
           or "sleep: woke up, hands shown again")
end

uevr.sdk.callbacks.on_post_engine_tick(perf_wrap("post tick", function(engine, delta)
    if not active then return end
    local ok, err = pcall(function()
        local pawn = api:get_local_pawn(0)
        local asleep = pawn ~= nil and pawn:get_full_name():find("playerSleepingPawn") ~= nil
        if asleep ~= (st.asleep == true) and st.pawn ~= nil and UEVR_UObjectHook.exists(st.pawn) then set_asleep(asleep) end
        if pawn == nil or not pawn:get_full_name():find("mainPlayer") then return end
        if pawn ~= st.pawn or not UEVR_UObjectHook.exists(st.pawn) then setup(pawn) end
        -- drop references to anything destroyed (level change, respawn) before using it
        local function gone(o) return o ~= nil and not UEVR_UObjectHook.exists(o) end
        if gone(st.light) or gone(st.game_light) or gone(st.torch) or gone(st.holster) or gone(st.hands[0]) or gone(st.hands[1]) then setup(pawn) end
        st.t = st.t + delta
        -- calibrate each hand copy on the first tick after UEVR placed it
        for side = 0, 1 do
            if st.hands[side] ~= nil and not st.calibrated[side] and st.t > 0.5 then calibrate_hand(side); cfg._dirty = true end
        end
        if st_broom ~= nil then   -- which hands hold the broom (votv_controls.dll, on change and every second)
            local l, r = st_broom:match("(%d) (%d)")
            st_broom = nil
            st.broom = st.broom or {}
            for side, v in pairs({ [0] = l == "1", [1] = r == "1" }) do
                if (st.broom[side] == true) ~= v then st.broom[side] = v; place_poly(side); log("hands: " .. (side == 1 and "right" or "left") .. " hand " .. (v and "holds the broom: broom hand position on" or "let go of the broom: normal placement")) end
            end
        end
        if cfg._dirty then cfg._dirty = false; apply_hand_offsets()
            if st.light_state then st.light_state:set_hand(cfg.flash_hand); set_offset(st.light_state, cfg.flash_x, cfg.flash_y, cfg.flash_z)
            elseif st.light ~= nil then pcall(attach_light) end
            if st.glow ~= nil then pcall(function()
                st.glow:SetIntensity(cfg.flash_glow_int); st.glow:SetAttenuationRadius(cfg.flash_glow_radius)
                st.glow:K2_SetRelativeLocation(vec(cfg.flash_glow_x, 0, 0), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
                st.glow:SetVisibility(st.light_on == true and cfg.flash_glow ~= 0, false)
            end) end
            if st.torch_state then st.torch_state:set_hand(cfg.flash_hand) end
            if st.torch and st.torch_state == nil then pcall(function()
                st.torch:K2_SetRelativeRotation(rot(0, cfg.flash_model_yaw, 0), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
                st.torch:K2_SetRelativeLocation(vec(cfg.flash_model_x, 0, 0), false, struct("ScriptStruct /Script/Engine.HitResult"), false)
            end) end
            for side = 0, 1 do if st.hands[side] then pcall(function() st.hands[side]:SetVisibility(cfg.hands_show ~= 0, true) end) end end
        end
        -- flashlight model: create once the mesh is loaded, then show it only while the light is on
        if cfg.flash_on ~= 0 and cfg.flash_model ~= 0 and st.torch == nil and st.t - st.retry > 3 then
            st.retry = st.t
            make_torch_model(pawn)
        end
        pcall(sync_light)
        do local ok2, e2 = pcall(update_holster, pawn, delta); if not ok2 and not st.holster_err then st.holster_err = true; log("holster error " .. tostring(e2)) end end
        do local ok2, e2 = pcall(update_blind, pawn, delta); if not ok2 and not st.blind_err then st.blind_err = true; log("glare error " .. tostring(e2)) end end
        pcall(hand_diag, delta)
        -- lit lens: votv_controls.dll loads the material; pick it up by name, keep it referenced in model slot 1
        -- Run 2026-12-01_22-14-35 ([votv-perf]): this lookup failed every 2 s for the whole run, and a find_uobject that finds
        -- nothing walks every object in memory: ~155 ms each time = the 2-second hitch. Now 3 tries, then it stops (logged).
        if st.torch ~= nil and st.lit_mat == nil and cfg.flash_lit ~= 0 and (st.lit_tries or 0) < 3 and st.t - (st.lit_t or 0) > 2 then
            st.lit_t = st.t
            st.lit_tries = (st.lit_tries or 0) + 1
            st.lit_mat = find("MaterialInstanceConstant /Game/meshes/flashlight/inst_flashlight_lit.inst_flashlight_lit")
            if st.lit_mat == nil and st.lit_tries >= 3 then log("flashlight: lit lens material not in memory after 3 lookups; stopped looking (each failed lookup costs a ~155 ms hitch)") end
            if st.lit_mat ~= nil then
                pcall(function() st.torch:SetMaterial(1, st.lit_mat) end)
                if st.light_on then pcall(function() st.torch:SetMaterial(0, st.lit_mat) end) end
                log("flashlight: lit lens material found")
            end
        end
        if st.torch ~= nil and st.game_light ~= nil then
            -- holster: the model is on the body or in the hand whenever the flashlight is equipped
            local on = cfg.flash_model ~= 0 and ((holster_mode() and equipped(pawn)) or st.game_light:IsVisible())
            if on ~= st.torch_vis then st.torch_vis = on; st.torch:SetVisibility(on, false); log("flashlight model " .. (on and "shown" or "hidden")) end
        end
        -- hold pose: tell votv_controls.dll through BoundsScale (20 free, 21 holding) once it has consumed the 9000 marker
        for side = 0, 1 do
            local c = st.poly[side]
            if c ~= nil then
                local want = cfg.flash_hold ~= 0 and cfg.flash_hand == side and st.light_state == nil
                    and ((holster_mode() and st.drawn) or (not holster_mode() and st.light_on == true))
                if want ~= (st.hold[side] == true) then st.hold[side] = want; place_poly(side); log("hands: " .. (want and "holding" or "released") .. " the flashlight") end
                pcall(function()
                    -- 20 free, 21 holding the flashlight, +2 = hand at the holster (votv_controls.dll: grip there = grab)
                    local bs, target = c.BoundsScale, 20 + (want and 1 or 0) + ((st.near and cfg.flash_hand == side) and 2 or 0)
                    if bs ~= nil and bs < 100 and math.abs(bs - target) > 0.1 then c:SetBoundsScale(target) end
                end)
            end
        end
    end)
    if not ok then st.fails = st.fails + 1; if st.fails <= 5 then log("tick error " .. tostring(err)) end end
end))

log("loaded (idle until the controls plugin is seen)")
