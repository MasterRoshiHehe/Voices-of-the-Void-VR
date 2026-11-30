-- VOTV VR: player body offset (UEVR Lua). Body offset thread, 2026-11-30.
--
-- User 2026-11-30: "Add a debug menu setting for moving the player body back/forward and left/right as currently it
-- is way too far behind me".
--
-- How the game places the body (dumps/blueprints/main/mainPlayer.txt, checked 2026-11-30):
--   CollisionCylinder > playermodel > lag1 > lag_fl1 > pmPivot > Mesh (CharacterMesh0) > mesh_playerVisible
--   (kerfurOmega_KelSkin, OnlyOwnerSee = the body you see when you look down). The parents carry no rotation, so
--   Mesh's relative X/Y are the pawn's forward/right.
--   Every tick (ubergraph F257..F3A0) the game pulls Mesh back: target X = -25 - speed/25 cm, VInterpTo speed 5,
--   clamped to 50 cm. Flat-screen that keeps the body out of the camera; in VR it puts it behind you.
-- What this does: Mesh (with the visible body and its clothes) gets body_x/y/z cm added on top of the game's value
-- after each tick, and the game's own value is put back before the next tick, so the game's interpolation keeps
-- running from its own numbers (lean-back while walking still works, just shifted). Skipped while ragdolled.
--
-- Settings (scripts\votv_controls.txt via votv_controls.dll, "votv_cfg" Lua event, live): body_on (0/1),
-- body_x (cm forward, + = forward), body_y (cm right, + = right), body_z (cm up). Menu page "Player body".
-- Log lines: "[votv-body]".

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-body] " .. tostring(s)) end) end

local cfg = { body_on = 1, body_x = 25, body_y = 0, body_z = 0 }
local active = false

pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then
            for k, v in string.gmatch(tostring(data), "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
                local n = tonumber(v)
                if cfg[k] ~= nil and n ~= nil and cfg[k] ~= n then cfg[k] = n; log("setting " .. k .. "=" .. v) end
            end
            active = true
        elseif name == "votv_ctl" then active = true end
    end)
end)

local api = uevr.api
local vstruct = nil
local function vec(x, y, z)
    if vstruct == nil then vstruct = api:find_uobject("ScriptStruct /Script/CoreUObject.Vector") end
    local v = StructObject.new(vstruct); v.X = x; v.Y = y; v.Z = z; return v
end
local hit = nil
local function hitres()
    if hit == nil then hit = StructObject.new(api:find_uobject("ScriptStruct /Script/Engine.HitResult")) end
    return hit
end

-- st.mesh: the Mesh we offset; st.game: the game's own relative location; st.set: what we wrote on top of it
local st = { pawn = nil, mesh = nil, game = nil, set = nil, logged = false, fails = 0 }

local function near(a, b) return math.abs(a.X - b.X) < 0.01 and math.abs(a.Y - b.Y) < 0.01 and math.abs(a.Z - b.Z) < 0.01 end

local function ragdolled(pawn)
    local ok, r = pcall(function() return pawn.isRagdoll end)
    return ok and r == true
end

-- before the game ticks: give the game back its own value (unless it moved the mesh itself since)
uevr.sdk.callbacks.on_pre_engine_tick(function(engine, delta)
    if st.set == nil then return end
    pcall(function()
        if UEVR_UObjectHook.exists(st.mesh) then
            local r = st.mesh.RelativeLocation
            if near(r, st.set) then st.mesh:K2_SetRelativeLocation(vec(st.game.X, st.game.Y, st.game.Z), false, hitres(), false) end
        end
    end)
    st.set = nil
end)

-- after the game ticked: add the offset on top of the game's value
uevr.sdk.callbacks.on_post_engine_tick(function(engine, delta)
    if not active or cfg.body_on == 0 then return end
    local ok, err = pcall(function()
        local pawn = api:get_local_pawn(0)
        if pawn == nil or not pawn:get_full_name():find("mainPlayer") then return end
        if pawn ~= st.pawn or st.mesh == nil or not UEVR_UObjectHook.exists(st.mesh) then
            st.pawn, st.mesh = pawn, pawn.Mesh
            if st.mesh == nil then return end
            log("body: offsetting " .. st.mesh:get_full_name())
        end
        if ragdolled(pawn) then return end
        if cfg.body_x == 0 and cfg.body_y == 0 and cfg.body_z == 0 then return end
        local r = st.mesh.RelativeLocation
        st.game = { X = r.X, Y = r.Y, Z = r.Z }
        st.set = { X = r.X + cfg.body_x, Y = r.Y + cfg.body_y, Z = r.Z + cfg.body_z }
        st.mesh:K2_SetRelativeLocation(vec(st.set.X, st.set.Y, st.set.Z), false, hitres(), false)
        if not st.logged then st.logged = true; log(string.format("body: game X=%.1f, offset %.1f/%.1f/%.1f cm", r.X, cfg.body_x, cfg.body_y, cfg.body_z)) end
    end)
    if not ok then st.set = nil; st.fails = st.fails + 1; if st.fails <= 5 then log("tick error " .. tostring(err)) end end
end)

log("loaded (idle until the controls plugin is seen)")
