-- VOTV VR: the inventory bag in the hand (UEVR Lua). Bag thread, 2026-12-02.
--
-- User 2026-12-02: pull a black trash bag off the shoulder to open the inventory; it is not a game object, it can't
-- leave the hand except by putting it back at its slot. Once a backpack is bought and worn, the backpack shows instead.
-- votv_controls.dll (bag.hpp / bag_game.hpp) owns the slots, the grips and the inventory screen; it sends
-- "votv_bag" = "out <side>" (0 left, 1 right) or "in". This script only shows the model in that hand.
-- Model: the game's own meshes, /Game/meshes/chipsPile/garbageBag (the filled trash bag, prop_garbageBag_C) and
-- /Game/meshes/backpack2/backpack2 (the store backpack, prop_backpack_C). The dll loads them (UEVR Lua can't load
-- assets). Backpack or bag: mainPlayer_C.equipmentNames (filled by updateEquipment from the equipment slots) holds
-- "backpack" when one is worn. The hand holds the model by the top centre of its bounds, then the bag_* /
-- bpk_* offsets (cm, degrees, size) from the VR menu. No collision, never simulated: the game doesn't know it exists.
-- Log lines: "[votv-bag]".

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-bag] " .. tostring(s)) end) end

local cfg = { bag_on = 1, bag_look = 0,
              bag_x = -5, bag_y = 0, bag_z = 0, bag_pitch = 0, bag_yaw = 0, bag_roll = 0, bag_scale = 1,
              bpk_x = -5, bpk_y = 0, bpk_z = 0, bpk_pitch = 0, bpk_yaw = 0, bpk_roll = 0, bpk_scale = 1 }
local active, want, applied = false, "in", nil

pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then
            active = true
            for k, v in string.gmatch(tostring(data), "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
                if cfg[k] ~= nil then local n = tonumber(v); if n ~= nil and cfg[k] ~= n then cfg[k] = n; applied = nil end end
            end
        elseif name == "votv_bag" then active = true; want = tostring(data) end
    end)
end)

local api = uevr.api
local function find(path) local ok, o = pcall(function() return api:find_uobject(path) end); return ok and o or nil end
local structs = {}
local function struct(path) local c = structs[path]; if c == nil then c = find(path); structs[path] = c end; return c and StructObject.new(c) or nil end
local function vec(x, y, z) local v = struct("ScriptStruct /Script/CoreUObject.Vector"); v.X = x; v.Y = y; v.Z = z; return v end
local function rot(p, y, r) local v = struct("ScriptStruct /Script/CoreUObject.Rotator"); v.Pitch = p; v.Yaw = y; v.Roll = r; return v end
local kml, ksl = nil, nil
local function libs()
    if kml == nil then local c = find("Class /Script/Engine.KismetMathLibrary"); if c then pcall(function() kml = c:get_class_default_object() end) end end
    if ksl == nil then local c = find("Class /Script/Engine.KismetStringLibrary"); if c then pcall(function() ksl = c:get_class_default_object() end) end end
    return kml ~= nil and ksl ~= nil
end
local function identity() return kml:MakeTransform(vec(0, 0, 0), rot(0, 0, 0), vec(1, 1, 1)) end
local function hit() return struct("ScriptStruct /Script/Engine.HitResult") end

local MESH = { "StaticMesh /Game/meshes/chipsPile/garbageBag.garbageBag", "StaticMesh /Game/meshes/backpack2/backpack2.backpack2" }
local NAME = { "trash bag", "backpack" }
local st = { pawn = nil, anchor = {}, model = {}, top = {}, shown = nil }

local function add_comp(pawn, cls_path)
    local cls = find(cls_path)
    if cls == nil then return nil end
    return pawn:AddComponentByClass(cls, true, identity(), false)
end

local function setup(pawn)
    st.pawn, st.anchor, st.model, st.top, st.shown, applied = pawn, {}, {}, {}, nil, nil
    if not libs() then log("setup: Kismet libraries not found"); return end
    for side = 0, 1 do
        local a = add_comp(pawn, "Class /Script/Engine.SceneComponent")
        if a == nil then log("setup: anchor component failed"); return end
        local s = UEVR_UObjectHook.get_or_add_motion_controller_state(a)
        if s ~= nil then
            s:set_hand(side)
            if not pcall(function() s:set_permanent(true) end) then pcall(function() s:set_permanant(true) end) end
        end
        st.anchor[side] = a
    end
    log("setup: hand anchors made")
end

-- one model component per look, made once its mesh is in memory (the dll loads them)
local function model(i)
    if st.model[i] ~= nil then return st.model[i] end
    local mesh = find(MESH[i])
    if mesh == nil then return nil end
    local c = add_comp(st.pawn, "Class /Script/Engine.StaticMeshComponent")
    if c == nil then log("model: StaticMeshComponent failed"); return nil end
    c:SetStaticMesh(mesh)
    pcall(function() c:SetCollisionEnabled(0) end)
    pcall(function() c:SetSimulatePhysics(false) end)
    pcall(function() c:SetCastShadow(false) end)
    c:SetVisibility(false, false)
    local ok, b = pcall(function() return mesh:GetBounds() end)
    if ok and b ~= nil then
        st.top[i] = { X = b.Origin.X, Y = b.Origin.Y, Z = b.Origin.Z + b.BoxExtent.Z }
        log(string.format("model: %s ready, size %.0f x %.0f x %.0f cm, held at the top centre (%.1f, %.1f, %.1f)", NAME[i],
            b.BoxExtent.X * 2, b.BoxExtent.Y * 2, b.BoxExtent.Z * 2, st.top[i].X, st.top[i].Y, st.top[i].Z))
    else
        st.top[i] = { X = 0, Y = 0, Z = 0 }
        log("model: " .. NAME[i] .. " ready, bounds unknown, held at its pivot")
    end
    st.model[i] = c
    return c
end

local function worn_backpack(pawn)
    local yes = false
    pcall(function()
        for _, n in ipairs(pawn.equipmentNames or {}) do
            local s = (type(n) == "string") and n or n:to_string()
            if s == "backpack" then yes = true end
        end
    end)
    return yes
end

local function place(i, side)
    local c, a = st.model[i], st.anchor[side]
    local p = i == 1 and "bag_" or "bpk_"
    local sc = math.max(0.05, cfg[p .. "scale"])
    local r = rot(cfg[p .. "pitch"], cfg[p .. "yaw"], cfg[p .. "roll"])
    c:K2_AttachToComponent(a, ksl:Conv_StringToName("None"), 0, 0, 0, false)
    c:SetWorldScale3D(vec(sc, sc, sc))
    -- the mesh's top centre (rotated and scaled) lands on the grip point
    local t = st.top[i]
    local tr = kml:GreaterGreater_VectorRotator(vec(t.X * sc, t.Y * sc, t.Z * sc), r)
    c:K2_SetRelativeLocation(vec(cfg[p .. "x"] - tr.X, cfg[p .. "y"] - tr.Y, cfg[p .. "z"] - tr.Z), false, hit(), false)
    c:K2_SetRelativeRotation(r, false, hit(), false)
end

local function show(look, side)
    for i = 1, 2 do if st.model[i] ~= nil then st.model[i]:SetVisibility(false, false) end end
    st.shown = nil
    if look == nil then return end
    local c = model(look)
    if c == nil then return false end
    place(look, side)
    c:SetVisibility(true, false)
    st.shown = look .. " " .. side
    return true
end

local missing_logged = false
uevr.sdk.callbacks.on_post_engine_tick(function(engine, delta)
    if not active then return end
    local ok, err = pcall(function()
        local pawn = api:get_local_pawn(0)
        if pawn == nil or not pawn:get_full_name():find("mainPlayer") then return end
        if pawn ~= st.pawn or not UEVR_UObjectHook.exists(st.pawn) then setup(pawn) end
        if st.anchor[0] == nil or not UEVR_UObjectHook.exists(st.anchor[0]) then setup(pawn); return end
        local side = tonumber(want:match("^out (%d)"))
        local key = "in"
        local look = nil
        if side ~= nil and cfg.bag_on ~= 0 then
            if cfg.bag_look == 1 then look = 1 elseif cfg.bag_look == 2 then look = 2
            else look = worn_backpack(pawn) and 2 or 1 end
            key = look .. " " .. side
        end
        if key == applied then return end
        if look == nil then show(nil); applied = key; log("bag put away (model hidden)"); return end
        if show(look, side) then
            applied = key; missing_logged = false
            log(string.format("%s in the %s hand (%s)", NAME[look], side == 1 and "right" or "left",
                cfg.bag_look == 0 and (look == 2 and "a backpack is worn" or "no backpack worn") or "look set in the menu"))
        elseif not missing_logged then
            missing_logged = true
            log(NAME[look] .. " mesh not in memory yet, waiting for votv_controls.dll to load it")
        end
    end)
    if not ok and tostring(err) ~= st.last_err then st.last_err = tostring(err); log("tick error: " .. tostring(err)) end
end)

log("loaded")
