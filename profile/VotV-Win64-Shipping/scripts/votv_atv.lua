-- VOTV VR: ATV mod (UEVR Lua). ATV thread, 2026-12-01.
--
-- User 2026-12-01 01:46: "I couldn't start it ... please place my hands on the handles of the atv and have them follow
-- the atv handles. later we will add total vr controls for it."
--
-- How the game drives the ATV (dumps, objects/ATV.txt; ATV_C is a Pawn the player controller possesses on Sit):
--   * there is no ignition: atv_forward / atv_back (W / S, the left stick through votv_controls.dll) drive it.
--   * a press does nothing while any of these hold (ExecuteUbergraph 5BFD / 60B8 / 87B2): battery <= 0, empty (fuel
--     ran out), brokenn (health 0), underwater, zapped, or brake. Only "zapped" gives feedback (sparks); the rest is
--     silent.
--   * brake is the handbrake lever: default True, saved with the ATV, toggled by atv_brake = Space (the A button in
--     VR, the "jump" key). Run 2026-12-01_02-04-22: the user pressed A 19 times while seated, an even number before
--     every stick push, so every push met the handbrake in the state it was parked in.
-- Handbrake release (atv_brake_auto): stick pushed forward/back while brake is on -> the game's own brake input event
-- (InpActEvt_atv_brake: toggles brake, lever sound, setBrake, sound_drive), once per push. Anything else that blocks
-- driving is logged once per push as a sentence with the numbers.
--
-- Hands on the handlebars (atv_hands): sitting hides the player actor (ATV sit 177B: player.SetActorHiddenInGame(true)),
-- and the VR hands (components of the player) with it. So this script spawns one ProceduralMeshComponent per hand on
-- the ATV itself, marked BoundsScale 9100 + side; votv_controls.dll (hand_mesh.hpp) gives it the same skinned hand mesh
-- every tick in the grip pose. Each tick the copy is placed on the handlebar grip of cq_handle (StaticMesh
-- newAtv_parts_handle, child of handleAxis, so it turns with the steering). Grip measured from the game mesh
-- (extracted from the pak 2026-12-01, LOD0 2526 verts, the hexagonal grip tube's principal axis), cq_handle local cm:
-- centre (-6.41, +-33.79, 12.31), axis (-0.5, +-0.866, 0) (the grips sweep back 30 deg), radius 2.37, 9.6 long.
-- Hand mesh space (hand_mesh.hpp / grab.hpp): +X fingers, +Z back of the hand; the flashlight power grip holds a bar
-- through GRIP (6, 0, -3.67) along (-sin 20, m cos 20, 0), pinky end at +; m = -1 on the left hand.
-- Settings (scripts\votv_controls.txt, menu VR settings > ATV): atv_hands, atv_grip_out / atv_grip_fwd / atv_grip_up (cm),
-- atv_hand_tilt (deg), atv_brake_auto, hands_scale. Log lines: "[votv-atv]".


-- Perf timing (optimization pass 2026-12-01): how long this script's engine-tick callbacks take. One summary line per
-- callback every 30 s, and a line at once for any single call over 20 ms (max 10 per 30 s), to name the script behind
-- the 2-second stutter. Clock: os.clock (wall clock on Windows) if this Lua has it, else KismetMathLibrary.Now.
local perf_wrap
do
    local name = "atv"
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

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-atv] " .. tostring(s)) end) end

local cfg = { atv_hands = 1, atv_grip_out = 0, atv_grip_fwd = 0, atv_grip_up = 0, atv_hand_tilt = 20, atv_brake_auto = 1,
              hands_scale = 1, flash_hold_tilt = 20 }
local active = false
local function parse_cfg(text)
    for k, v in string.gmatch(text, "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
        if cfg[k] ~= nil then
            local n = tonumber(v)
            if n ~= nil and cfg[k] ~= n then cfg[k] = n; log("setting " .. k .. "=" .. v) end
        end
    end
end
pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then parse_cfg(tostring(data)); active = true
        elseif name == "votv_ctl" then active = true end
    end)
end)

local api = uevr.api
local function find(path) local ok, o = pcall(function() return api:find_uobject(path) end); return ok and o or nil end
local struct_cls = {}   -- optimization pass 2026-12-01: class looked up once, not per call
local function struct(path) local c = struct_cls[path]; if c == nil then c = find(path); struct_cls[path] = c end; return c and StructObject.new(c) or nil end
local function uvec(x, y, z) local v = struct("ScriptStruct /Script/CoreUObject.Vector"); v.X = x; v.Y = y; v.Z = z; return v end
local function urot(p, y, r) local v = struct("ScriptStruct /Script/CoreUObject.Rotator"); v.Pitch = p; v.Yaw = y; v.Roll = r; return v end
local kml = nil
local function lib()
    if kml == nil then local c = find("Class /Script/Engine.KismetMathLibrary"); if c then pcall(function() kml = c:get_class_default_object() end) end end
    return kml
end

local function V(u) return { u.X, u.Y, u.Z } end
local function add(a, b) return { a[1] + b[1], a[2] + b[2], a[3] + b[3] } end
local function sub(a, b) return { a[1] - b[1], a[2] - b[2], a[3] - b[3] } end
local function mul(a, s) return { a[1] * s, a[2] * s, a[3] * s } end
local function dot(a, b) return a[1] * b[1] + a[2] * b[2] + a[3] * b[3] end
local function cross(a, b) return { a[2] * b[3] - a[3] * b[2], a[3] * b[1] - a[1] * b[3], a[1] * b[2] - a[2] * b[1] } end
local function norm(a) local l = math.sqrt(dot(a, a)); return l > 1e-6 and mul(a, 1 / l) or a end

local GRIP_C = { -6.41, 33.79, 12.31 }    -- cq_handle local, right grip (left: y negated)
local GRIP_AX = { -0.5, 0.866, 0 }         -- right grip axis, towards the bar end
local HAND_GRIP = { 6, 0, -3.67 }          -- hand mesh point on the held bar's axis (votv_hands.lua GRIP, grab.hpp kBar)

local st = { atv = nil, twin = {}, fails = 0, push = false, brake_done = false, placed_log = false }

local atv_cls = nil
local function is_atv(pawn)
    if atv_cls == nil then atv_cls = find("BlueprintGeneratedClass /Game/objects/ATV.ATV_C") end
    if atv_cls ~= nil then local ok, r = pcall(function() return pawn:is_a(atv_cls) end); if ok then return r end end
    local ok, n = pcall(function() return pawn:get_class():get_fname():to_string() end)
    return ok and n ~= nil and n:find("^ATV") ~= nil
end

-- the player's own VR hands (votv_hands.lua PolyOne, flag 20..23 once votv_controls.dll consumed the 9000 marker)
local function player_hand_material(player)
    local cls = find("Class /Script/ProceduralMeshComponent.ProceduralMeshComponent")
    local list = nil
    pcall(function() list = UEVR_UObjectHook.get_objects_by_class(cls, false) end)
    for _, c in ipairs(list or {}) do
        local ok, m = pcall(function()
            local bs = c.BoundsScale
            if bs == nil or bs < 19.5 or bs > 23.5 then return nil end
            return c:GetMaterial(0)
        end)
        if ok and m ~= nil then return m end
    end
    local m = nil
    if player == nil then return nil end
    pcall(function()
        local src = player.mesh_playerVisible
        for i = 0, src:GetNumMaterials() - 1 do
            local x = src:GetMaterial(i)
            if x ~= nil and x:get_fname():to_string():lower():find("body") then m = x; break end
        end
    end)
    return m
end

local function make_twins(atv)
    local cls = find("Class /Script/ProceduralMeshComponent.ProceduralMeshComponent")
    if cls == nil then log("ProceduralMeshComponent class not found; no handlebar hands"); return end
    local mat = nil
    pcall(function() mat = player_hand_material(atv.player) end)
    local xf = kml:MakeTransform(uvec(0, 0, 0), urot(0, 0, 0), uvec(1, 1, 1))
    for side = 0, 1 do
        local c = nil
        pcall(function() c = atv:AddComponentByClass(cls, true, xf, false) end)
        if c == nil then log("AddComponentByClass failed on the ATV; no handlebar hands"); return end
        pcall(function() c:SetCollisionEnabled(0) end)
        pcall(function() c:SetCastShadow(false) end)
        if mat ~= nil then pcall(function() c:SetMaterial(0, mat) end) end
        pcall(function() c:SetBoundsScale(9100 + side) end)   -- marker for votv_controls.dll (it resets it to 24)
        pcall(function() c.BoundsScale = 9100 + side end)
        -- Attached to the handlebar (cq_handle) and placed by relative transform, so the engine moves it with the ATV
        -- in the same frame. Run 2026-12-02 (user): placed in world space each tick, the hands slid the opposite way
        -- while driving (a world position from the start of the frame, the ATV moved on after it).
        local okA, eA = pcall(function() local ksl = find("Class /Script/Engine.KismetStringLibrary"):get_class_default_object(); c:K2_AttachToComponent(atv.cq_handle, ksl:Conv_StringToName("None"), 0, 0, 0, false) end)
        if not okA then log("attach to the handlebar failed: " .. tostring(eA)) end
        st.twin[side] = c
    end
    log("hands on the handlebars: 2 hand copies spawned on the ATV (material " .. (mat and mat:get_fname():to_string() or "default") .. "), waiting for votv_controls.dll to build them")
end

local function drop_twins(why)
    for side = 0, 1 do
        local c = st.twin[side]
        -- BoundsScale 0 first: votv_controls.dll drops the copy (and the grip pose on the real hand) at once,
        -- instead of when the engine finally frees it (run 2026-12-02_01-10-26: 9 s later, hands stuck in the grip)
        if c ~= nil and UEVR_UObjectHook.exists(c) then pcall(function() c:SetBoundsScale(0) end); pcall(function() c.BoundsScale = 0 end); pcall(function() c:K2_DestroyComponent(c) end) end
    end
    if st.twin[0] ~= nil or st.twin[1] ~= nil then log("hands off the handlebars: " .. why) end
    st.twin = {}; st.placed_log = false
end

local function place(atv, hit)
    local h = atv.cq_handle
    if h == nil then return end
    local sc = V(h:K2_GetComponentScale())
    local k_sc = 1 / math.max(1e-3, sc[1])                               -- world cm -> handle-local units
    local f, r, u = { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }               -- handle-local axes
    local s, k = math.sin(math.rad(cfg.flash_hold_tilt)), math.cos(math.rad(cfg.flash_hold_tilt))
    local ta = math.rad(cfg.atv_hand_tilt)
    local hs = cfg.hands_scale * k_sc
    for side = 0, 1 do
        local c = st.twin[side]
        if c ~= nil and UEVR_UObjectHook.exists(c) then
            local m = side == 1 and 1 or -1
            local B = { GRIP_AX[1], m * GRIP_AX[2], GRIP_AX[3] }           -- grip axis, pinky end = bar end
            local centre = add({ GRIP_C[1], m * GRIP_C[2], GRIP_C[3] }, mul(B, cfg.atv_grip_out * k_sc))
            centre = add(add(centre, mul(f, cfg.atv_grip_fwd * k_sc)), mul(u, cfg.atv_grip_up * k_sc))
            -- back of the hand: the handle's up, tipped towards its forward by atv_hand_tilt, square to the grip
            local fp = norm(sub(f, mul(B, dot(f, B))))
            local up = norm(sub(u, mul(B, dot(u, B))))
            local Z = norm(add(mul(up, math.cos(ta)), mul(fp, math.sin(ta))))
            local cw = mul(cross(Z, B), -m)                                 -- mesh (k, m s, 0) direction
            local X = norm(add(mul(B, -s), mul(cw, k)))                     -- fingers
            local rot = kml:MakeRotFromXZ(uvec(X[1], X[2], X[3]), uvec(Z[1], Z[2], Z[3]))
            local Y = cross(Z, X)
            local p = centre
            p = sub(p, mul(X, HAND_GRIP[1] * hs)); p = sub(p, mul(Y, HAND_GRIP[2] * hs)); p = sub(p, mul(Z, HAND_GRIP[3] * hs))
            c:K2_SetRelativeLocationAndRotation(uvec(p[1], p[2], p[3]), rot, false, hit, false)
            c:SetRelativeScale3D(uvec(hs, hs, hs))
            if not st.placed_log and side == 1 then
                st.placed_log = true
                local w = V(c:K2_GetComponentLocation())
                log(string.format("right hand attached to the handlebar, grip centre local (%.1f %.1f %.1f), hand now at world (%.0f %.0f %.0f), tilt %d deg, offsets out %.1f fwd %.1f up %.1f cm, scale %.2f (handle scale %.2f)",
                    centre[1], centre[2], centre[3], w[1], w[2], w[3], cfg.atv_hand_tilt, cfg.atv_grip_out, cfg.atv_grip_fwd, cfg.atv_grip_up, cfg.hands_scale, sc[1]))
            end
        end
    end
end

-- Stick push while seated: release the handbrake once (game's own input event), log anything else that blocks.
local function drive_check(atv)
    local fwd, back = false, false
    pcall(function() fwd = atv.input_forward == true; back = atv.input_back == true end)
    local push = fwd or back
    if push and not st.push then
        st.brake_done = false
        local why = {}
        local fuel, batt, health = -1, -1, -1
        pcall(function() fuel = atv.fuel end); pcall(function() batt = atv.battery end); pcall(function() health = atv.health end)
        if atv.empty == true then why[#why + 1] = string.format("fuel tank empty (fuel %.1f)", fuel) end
        if batt ~= nil and batt <= 0 then why[#why + 1] = batt < 0 and "no battery fitted" or "battery flat (0)" end
        if atv.brokenn == true then why[#why + 1] = string.format("broken (health %.0f)", health) end
        if atv.underwater == true then why[#why + 1] = "under water" end
        if atv.zapped == true then why[#why + 1] = "zapped" end
        local brake = atv.brake == true
        log(string.format("stick %s on the ATV: fuel %.1f, battery %.1f, health %.0f, handbrake %s%s", fwd and "forward" or "back",
            fuel, batt or -1, health, brake and "on" or "off", #why > 0 and (" -> won't drive: " .. table.concat(why, ", ")) or ""))
    end
    if push and not st.brake_done and atv.brake == true then
        st.brake_done = true
        if cfg.atv_brake_auto ~= 0 then
            local key = struct("ScriptStruct /Script/InputCore.Key")
            local ok, e = pcall(function() atv:InpActEvt_atv_brake_K2Node_InputActionEvent_22(key) end)
            log(ok and ("handbrake was on while you pushed the stick: released it (the game's own brake lever, as A / Space); now " .. ((atv.brake == true) and "still on" or "off"))
                or ("handbrake release failed: " .. tostring(e)))
        else
            log("handbrake is on and atv_brake_auto=0: press A (Space) to release it")
        end
    end
    st.push = push
end

uevr.sdk.callbacks.on_post_engine_tick(perf_wrap("post tick", function(engine, delta)
    if not active then return end
    local ok, err = pcall(function()
        if not lib() then return end
        local pawn = api:get_local_pawn(0)
        local atv = (pawn ~= nil and is_atv(pawn)) and pawn or nil
        if atv ~= st.atv then
            if st.atv ~= nil then drop_twins("left the ATV") end
            st.atv = atv; st.push = false
            if atv ~= nil then
                log(string.format("seated on the ATV: fuel %.1f, battery %.1f, handbrake %s, atv_hands=%d atv_brake_auto=%d",
                    atv.fuel or -1, atv.battery or -1, atv.brake == true and "on" or "off", cfg.atv_hands, cfg.atv_brake_auto))
            end
        end
        if atv == nil then return end
        drive_check(atv)
        if cfg.atv_hands == 0 then if st.twin[0] ~= nil then drop_twins("atv_hands=0") end return end
        if st.twin[0] == nil then make_twins(atv) end
        st.hit = st.hit or struct("ScriptStruct /Script/Engine.HitResult")   -- one reused out-param, not a new struct per frame
        place(atv, st.hit)
    end)
    if not ok then
        st.fails = st.fails + 1
        if st.fails <= 5 then log("tick error " .. tostring(err)) end
    end
end))

log("loaded (waits for votv_controls.dll settings)")
