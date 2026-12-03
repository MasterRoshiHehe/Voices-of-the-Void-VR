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
-- (OLD, replaced, see FIX below) What this did: Mesh (with the visible body and its clothes) got body_x/y/z cm added on top of the game's value
-- after each tick, and the game's own value is put back before the next tick, so the game's interpolation keeps
-- running from its own numbers (lean-back while walking still works, just shifted). Skipped while ragdolled.
--
-- Settings (scripts\votv_controls.txt via votv_controls.dll, "votv_cfg" Lua event, live): body_on (0/1),
-- body_x (cm forward, + = forward), body_y (cm right, + = right), body_z (cm up). Menu page "Player body".
-- Log lines: "[votv-body]".

-- FIX 2026-12-01 (user: "Forward / back doesn't do anything"): the first version wrote Mesh in post_engine_tick and put
-- the game's value back in pre_engine_tick. UGameEngine::Tick draws the frame (RedrawViewports) before
-- post_engine_tick runs, so every drawn frame showed the game's own value: the offset was never visible.
-- Now the offset goes on mesh_playerVisible (the body you see; child of CharacterMesh0, its location is never written
-- by mainPlayer: dumps/blueprints/main/mainPlayer.txt only hides/shows it). It is set once and stays, so the game's
-- Mesh interpolation is untouched and every drawn frame has the offset. The offset is given in the pawn's frame
-- (forward/right/up) and turned into CharacterMesh0's local frame (its relative rotation and scale).


-- Perf timing (optimization pass 2026-12-01): how long this script's engine-tick callbacks take. One summary line per
-- callback every 30 s, and a line at once for any single call over 20 ms (max 10 per 30 s), to name the script behind
-- the 2-second stutter. Clock: os.clock (wall clock on Windows) if this Lua has it, else KismetMathLibrary.Now.
local perf_wrap
do
    local name = "body"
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

-- st.vis: mesh_playerVisible we offset; st.key: the settings + Mesh rotation the written value was made from
local st = { pawn = nil, vis = nil, key = nil, set = nil, fails = 0 }

local function ragdolled(pawn)
    local ok, r = pcall(function() return pawn.isRagdoll end)
    return ok and r == true
end

-- pawn-frame offset (x fwd, y right, z up) -> CharacterMesh0 local frame (UE FRotationMatrix axes, then / scale)
local function to_mesh_local(rot, scl, x, y, z)
    local d = math.pi / 180
    local sp, cp = math.sin(rot.Pitch * d), math.cos(rot.Pitch * d)
    local sy, cy = math.sin(rot.Yaw * d), math.cos(rot.Yaw * d)
    local sr, cr = math.sin(rot.Roll * d), math.cos(rot.Roll * d)
    local X = { cp * cy, cp * sy, sp }
    local Y = { sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp }
    local Z = { -(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp }
    local function dot(a) return a[1] * x + a[2] * y + a[3] * z end
    local function div(v, s) if math.abs(s) < 1e-4 then return v end return v / s end
    return div(dot(X), scl.X), div(dot(Y), scl.Y), div(dot(Z), scl.Z)
end

-- after the game ticked: keep mesh_playerVisible at the offset (only writes when it differs)
uevr.sdk.callbacks.on_post_engine_tick(perf_wrap("post tick", function(engine, delta)
    if not active then return end
    local ok, err = pcall(function()
        local pawn = api:get_local_pawn(0)
        if pawn == nil or not pawn:get_full_name():find("mainPlayer") then return end
        if pawn ~= st.pawn or st.vis == nil or not UEVR_UObjectHook.exists(st.vis) then
            st.pawn, st.vis, st.key, st.set = pawn, pawn.mesh_playerVisible, nil, nil
            if st.vis == nil then return end
            log("body: offsetting " .. st.vis:get_full_name())
        end
        local mesh = pawn.Mesh
        if mesh == nil then return end
        local rot, scl = mesh.RelativeRotation, mesh.RelativeScale3D
        local on = cfg.body_on ~= 0 and not ragdolled(pawn)
        local key = string.format("%d|%.2f|%.2f|%.2f|%.1f|%.1f|%.1f|%.3f|%.3f|%.3f", on and 1 or 0, cfg.body_x, cfg.body_y, cfg.body_z,
            rot.Pitch, rot.Yaw, rot.Roll, scl.X, scl.Y, scl.Z)
        if key ~= st.key then
            st.key = key
            local lx, ly, lz = 0, 0, 0
            if on then lx, ly, lz = to_mesh_local(rot, scl, cfg.body_x, cfg.body_y, cfg.body_z) end
            st.set = { X = lx, Y = ly, Z = lz }
            log(string.format("body: %s, offset %.0f/%.0f/%.0f cm (fwd/right/up) -> mesh_playerVisible relative %.1f/%.1f/%.1f (Mesh yaw %.1f, scale %.2f, Mesh X now %.1f)",
                on and "on" or "off (setting off or ragdoll)", cfg.body_x, cfg.body_y, cfg.body_z, lx, ly, lz, rot.Yaw, scl.X, mesh.RelativeLocation.X))
        end
        local r = st.vis.RelativeLocation
        if math.abs(r.X - st.set.X) > 0.01 or math.abs(r.Y - st.set.Y) > 0.01 or math.abs(r.Z - st.set.Z) > 0.01 then
            st.vis:K2_SetRelativeLocation(vec(st.set.X, st.set.Y, st.set.Z), false, hitres(), false)
        end
    end)
    if not ok then st.key = nil; st.fails = st.fails + 1; if st.fails <= 5 then log("tick error " .. tostring(err)) end end
end))

log("loaded (idle until the controls plugin is seen)")
