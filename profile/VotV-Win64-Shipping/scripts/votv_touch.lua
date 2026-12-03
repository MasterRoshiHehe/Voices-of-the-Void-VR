-- VOTV VR: finger touch, step 1 = keypads (UEVR Lua). Hand-interaction thread, 2026-11-29.
--
-- User 2026-11-29: "first order of business is that I can actually press the buttons of the keypad with my index
-- finger" (to-do: index finger, while the trigger is held).
--
-- votv_controls.dll (hand_mesh.hpp) puts the PolyOne hand into a pointing pose while the trigger is held and sends
-- both index fingertips in world space every tick ("votv_tip" Lua event: "<side> <pointing> x y z;" per hand).
-- This script finds the keypads (passwordLock_C) near a pointing fingertip and presses the key box the tip enters.
--
-- How the game presses a key (dumps/blueprints/objects/passwordLock.txt, checked 2026-11-29):
--   lookAt(player, hit): hit component in keys_1 (= [key_0..key_9]) -> num = its index; else isAcc / isDeny / isCard
--     from the hit component, num = -1.
--   actionOptionIndex(...) (E on the keypad) -> ubergraph 0B10: stop if enterFalse, if not gamemode.usesp_light
--     (no power), or if entering; else inputNumber(num).
--   inputNumber(num) -> num >= 0: append the digit (5 digits -> check password); else isAcc -> check the password,
--     isDeny -> open(false). Plays the key sound itself.
-- So a touch does the same: set num / isAcc / isDeny / isCard as lookAt would, apply the same three guards, then
-- inputNumber(num). Nothing else of the game is changed; the E/laser path keeps working.
--
-- Settings (scripts\votv_controls.txt, live): touch_on (0/1), touch_need_point (1 = only a pointing finger presses),
-- touch_margin (cm added to each key box side), touch_depth (cm added in front of / behind the key face),
-- touch_release (cm the tip must leave the box by before the same key can press again), touch_cooldown_ms (per
-- keypad, between any two presses), touch_range (cm, keypads further than this from the tip are skipped),
-- touch_haptic (0 = off, the default; comfort rule), touch_log (1 = log every press).
-- Pose settings are read by the plugin: touch_point, touch_point_trig, touch_point_curl, touch_point_thumb.
-- Log lines: "[votv-touch]".


-- Perf timing (optimization pass 2026-12-01): how long this script's engine-tick callbacks take. One summary line per
-- callback every 30 s, and a line at once for any single call over 20 ms (max 10 per 30 s), to name the script behind
-- the 2-second stutter. Clock: os.clock (wall clock on Windows) if this Lua has it, else KismetMathLibrary.Now.
local perf_wrap
do
    local name = "touch"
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

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-touch] " .. tostring(s)) end) end

local cfg = { touch_on = 1, touch_need_point = 1, touch_margin = 0, touch_depth = 0.2, touch_release = 0.8, touch_face_only = 1,
              touch_cooldown_ms = 150, touch_range = 60, touch_haptic = 0, touch_log = 1, touch_marker = 1, touch_marker_cm = 0.5, debug_squares = 0 }

local tips = {}          -- [side] = { p = bool, x, y, z }
local function parse_cfg(text)
    for k, v in string.gmatch(text, "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
        if cfg[k] ~= nil then
            local n = tonumber(v)
            if n ~= nil and cfg[k] ~= n then cfg[k] = n; log("setting " .. k .. "=" .. v) end
        end
    end
end
local tips_t, clock = -1, 0
local function parse_tips(text)
    tips = {}
    tips_t = clock
    -- "<side> <pointing> wx wy wz [lx ly lz];": world tip, then (newer plugin) the tip in the hand component's space
    for entry in string.gmatch(text, "([^;]+);") do
        local f = {}
        for v in string.gmatch(entry, "%S+") do f[#f + 1] = tonumber(v) end
        if #f >= 5 then
            tips[f[1]] = { p = f[2] == 1, x = f[3], y = f[4], z = f[5], lx = f[6], ly = f[7], lz = f[8] }
        end
    end
end

pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then parse_cfg(tostring(data))
        elseif name == "votv_tip" then parse_tips(tostring(data)) end
    end)
end)

local api = uevr.api
-- Component lookup: the digit boxes' FNames are "Key_N" in the running game (mark 17-04-32: "...passwordLock_8.Key_5")
-- although the dump spells the variables key_N, and run 17-10-59 only ever found key_acc/key_deny, so try both.
local function key_comp(lock, k)
    local c = nil
    pcall(function() c = lock[k] end)
    if c == nil then pcall(function() c = lock["K" .. k:sub(2)] end) end
    return c
end
-- Same for member variables (run 17-18-55: "[set_property] Property 'num' not found"): try the dump's spelling, then
-- with a capital first letter. Logged once per name that neither spelling finds.
local missing = {}
local function variants(name) return { name, name:sub(1, 1):upper() .. name:sub(2) } end
local function getp(obj, name)
    for _, n in ipairs(variants(name)) do
        local ok, v = pcall(function() return obj[n] end)
        if ok and v ~= nil then return v end
    end
    if not missing[name] then missing[name] = true; log("property not found: " .. name) end
    return nil
end
local function setp(obj, name, value)
    for _, n in ipairs(variants(name)) do
        if pcall(function() obj[n] = value end) then return true end
    end
    if not missing[name] then missing[name] = true; log("property not settable: " .. name) end
    return false
end
local KEYS = { "key_0", "key_1", "key_2", "key_3", "key_4", "key_5", "key_6", "key_7", "key_8", "key_9", "key_acc", "key_deny" }

local st = { markers = {}, marker_parent = {}, hand = {}, prev = {}, locks = {}, scan_t = -1e9, n_logged = -1, diag_t = -1e9, tips_logged = false, t = 0, held = { [0] = nil, [1] = nil }, last = {}, fails = 0, presses = 0 }

local function lock_class()
    if st.cls == nil then
        pcall(function() st.cls = api:find_uobject("BlueprintGeneratedClass /Game/objects/passwordLock.passwordLock_C") end)
        if st.cls ~= nil then log("keypad class found") elseif not st.cls_logged then st.cls_logged = true; log("keypad class not loaded yet") end
    end
    return st.cls
end

local function scan()
    st.locks = {}
    local cls = lock_class()
    if cls == nil then return end   -- class not loaded yet (no keypad in this level)
    -- UObjectHook first (used by votv_menu_camera.lua), UClass:get_objects_matching as fallback
    local list, how = nil, "uobjecthook"
    pcall(function() list = UEVR_UObjectHook.get_objects_by_class(cls, false) end)
    if list == nil or #list == 0 then how = "get_objects_matching"; pcall(function() list = cls:get_objects_matching(false) end) end
    if list == nil then list = {} end
    for _, o in ipairs(list) do
        if UEVR_UObjectHook.exists(o) and not o:get_full_name():find("Default__") then table.insert(st.locks, o) end
    end
    if #st.locks ~= st.n_logged then st.n_logged = #st.locks; log("keypads found: " .. #st.locks .. " (" .. how .. ")") end
end

local function dist2(a, b) return (a.X - b.x) ^ 2 + (a.Y - b.y) ^ 2 + (a.Z - b.z) ^ 2 end

-- Tip position in the key box's own frame, in units of the scaled box extent (|v| <= 1 inside on that axis).
local function in_box(comp, tip, grow_side, grow_depth)
    local loc = comp:K2_GetComponentLocation()
    local fx, fy, fz = comp:GetForwardVector(), comp:GetRightVector(), comp:GetUpVector()
    local sc = comp:K2_GetComponentScale()
    local e = comp.BoxExtent
    local dx, dy, dz = tip.x - loc.X, tip.y - loc.Y, tip.z - loc.Z
    local lx = dx * fx.X + dy * fx.Y + dz * fx.Z
    local ly = dx * fy.X + dy * fy.Y + dz * fy.Z
    local lz = dx * fz.X + dy * fz.Y + dz * fz.Z
    -- key boxes are 4 x 2 x 4 cm (extent 2,1,2): thin along Y, the face direction (dumps, component defaults)
    local ex, ey, ez = e.X * math.abs(sc.X) + grow_side, e.Y * math.abs(sc.Y) + grow_depth, e.Z * math.abs(sc.Z) + grow_side
    local face = math.abs(lx) <= ex and math.abs(lz) <= ez
    local inside = face and math.abs(ly) <= ey
    -- centred-ness (to pick one key if two overlap); in front = within the face outline, on the face side (+Y) and
    -- not yet pushed in. Was "face and not inside", which also counted a tip BEHIND the key (pushed through it), so
    -- pulling the finger back out re-entered the box "from the front" and pressed again (user 2026-12-01: "pressing
    -- buttons twice ... registering touch when I press and release"; runs 03-19-51 / 03-53-19: every double press =
    -- press at local y > 0, tip at y -2..-3, second press on the way back). Keys face +Y: passwordLock dump, key_N
    -- RelativeLocation y 5.5 (keys on the lock's +Y side), no rotation; logged approaches come from y +1.5 .. +5.
    return inside, (lx / ex) ^ 2 + (lz / ez) ^ 2, face and ly > ey, lx, ly, lz
end

-- Debug marker (user 17:05: the touch point does not line up with the finger): a small wire box at each computed
-- fingertip, the same kind of box as the game's look-at marker, so the touch point can be seen in the headset.
-- touch_marker=0 hides it; touch_marker_cm = half-size.
local function find(path) local ok, o = pcall(function() return api:find_uobject(path) end); return ok and o or nil end
local struct_cls = {}   -- optimization pass 2026-12-01: class looked up once, not per call
local function struct(path) local c = struct_cls[path]; if c == nil then c = find(path); struct_cls[path] = c end; return c and StructObject.new(c) or nil end
local function vec(x, y, z) local v = struct("ScriptStruct /Script/CoreUObject.Vector"); v.X = x; v.Y = y; v.Z = z; return v end
local function rot0() local v = struct("ScriptStruct /Script/CoreUObject.Rotator"); v.Pitch = 0; v.Yaw = 0; v.Roll = 0; return v end
local kml, ksl = nil, nil
local function fname(n)
    if ksl == nil then local c = find("Class /Script/Engine.KismetStringLibrary"); if c then ksl = c:get_class_default_object() end end
    return ksl:Conv_StringToName(n)
end
local function marker(side, tip)
    local m = st.markers[side]
    if cfg.touch_marker == 0 or cfg.debug_squares == 0 or tip == nil then   -- debug visual (user 2026-11-30): Developer > Debug squares
        if m ~= nil and UEVR_UObjectHook.exists(m) then pcall(function() m:SetHiddenInGame(true, false) end) end
        return
    end
    local pawn = api:get_local_pawn(0)
    if pawn == nil then return end
    if m == nil or not UEVR_UObjectHook.exists(m) or st.marker_pawn ~= pawn then
        if kml == nil then local c = find("Class /Script/Engine.KismetMathLibrary"); if c then kml = c:get_class_default_object() end end
        local cls = find("Class /Script/Engine.BoxComponent")
        if cls == nil or kml == nil then return end
        m = pawn:AddComponentByClass(cls, true, kml:MakeTransform(vec(0, 0, 0), rot0(), vec(1, 1, 1)), false)
        if m == nil then return end
        pcall(function() m:SetCollisionEnabled(0) end)
        pcall(function() m:K2_DetachFromComponent(1, 1, 1, false) end)
        st.markers[side] = m; st.marker_pawn = pawn
        log("tip marker created for the " .. (side == 1 and "right" or "left") .. " hand")
    end
    pcall(function()
        local c = cfg.touch_marker_cm
        m:SetBoxExtent(vec(c, c, c), false)
        m:SetHiddenInGame(false, false)
        local hr = struct("ScriptStruct /Script/Engine.HitResult")
        if tip.attached ~= nil then
            -- ride on the hand (attachment), so it moves with it exactly whatever happens later in the frame
            if st.marker_parent[side] ~= tip.attached then
                m:K2_AttachToComponent(tip.attached, fname("None"), 0, 0, 0, false)   -- KeepRelative
                st.marker_parent[side] = tip.attached
            end
            m:K2_SetRelativeLocation(vec(tip.lx, tip.ly, tip.lz), false, hr, true)
        else
            if st.marker_parent[side] ~= nil then m:K2_DetachFromComponent(1, 1, 1, false); st.marker_parent[side] = nil end
            m:K2_SetWorldLocation(vec(tip.x, tip.y, tip.z), false, hr, true)
        end
    end)
end

-- The hand mesh components (ProceduralMeshComponent made by votv_hands.lua, BoundsScale 20/21 once the plugin has
-- built them). Side = the one nearest that hand's world tip from the plugin. Rescanned every 2 s or when gone.
local function hand_comps(pawn)
    if st.hand_t ~= nil and st.t - st.hand_t < 2 and st.hands_ok then return end
    st.hand_t = st.t
    st.hand = {}
    local cls = find("Class /Script/ProceduralMeshComponent.ProceduralMeshComponent")
    if cls == nil then return end
    local list = {}
    pcall(function() list = UEVR_UObjectHook.get_objects_by_class(cls, false) or {} end)
    local cands = {}
    for _, c in ipairs(list) do
        local ok = pcall(function()
            local bs = c.BoundsScale
            if bs ~= nil and bs > 19.5 and bs < 21.5 and c:GetOwner():get_address() == pawn:get_address() then table.insert(cands, c) end
        end)
    end
    for side = 0, 1 do
        local tip = tips[side]
        if tip ~= nil then
            local best, bd = nil, nil
            for _, c in ipairs(cands) do
                local l = c:K2_GetComponentLocation()
                local d = dist2(l, tip)
                if bd == nil or d < bd then best, bd = c, d end
            end
            st.hand[side] = best
        end
    end
    st.hands_ok = st.hand[0] ~= nil or st.hand[1] ~= nil
end

-- Tip at the hand component's current transform (same formula as the plugin), so the press check and the marker use
-- where the hand is at this tick, not where it was before the player moved/turned this frame.
local function current_tip(side, tip)
    local c = st.hand and st.hand[side]
    if tip.lx == nil or c == nil or not UEVR_UObjectHook.exists(c) then return tip end
    local l = c:K2_GetComponentLocation()
    local fx, fy, fz, sc = c:GetForwardVector(), c:GetRightVector(), c:GetUpVector(), c:K2_GetComponentScale()
    local a, b, d = tip.lx * sc.X, tip.ly * sc.Y, tip.lz * sc.Z
    return { p = tip.p, lx = tip.lx, ly = tip.ly, lz = tip.lz, attached = c,
             x = l.X + fx.X * a + fy.X * b + fz.X * d, y = l.Y + fx.Y * a + fy.Y * b + fz.Y * d, z = l.Z + fx.Z * a + fy.Z * b + fz.Z * d }
end

local function haptic(side)
    if cfg.touch_haptic == 0 then return end
    pcall(function()
        local vr = uevr.params.vr
        local src = side == 1 and vr.get_right_joystick_source() or vr.get_left_joystick_source()
        vr.trigger_haptic_vibration(0, 0.03, 1, 0.5, src)
    end)
end

local function press(lock, key, side)
    local now = st.t * 1000
    local addr = lock:get_address()
    if st.last[addr] ~= nil and now - st.last[addr] < cfg.touch_cooldown_ms then return "cooldown" end
    -- same guards as actionOptionIndex -> ubergraph 0B10
    if getp(lock, "enterFalse") == true then return "enterFalse" end
    local gm = getp(lock, "gamemode")
    if gm ~= nil and getp(gm, "usesp_light") == false then return "no power" end
    if getp(lock, "entering") == true then return "entering" end
    -- what lookAt(hit on this key) sets
    local digit = nil
    for i = 0, 9 do if key == "key_" .. i then digit = i end end
    -- inputNumber(num) sets num itself (ubergraph 13B2); the flags decide what num = -1 means
    setp(lock, "isAcc", key == "key_acc")
    setp(lock, "isDeny", key == "key_deny")
    setp(lock, "isCard", false)
    lock:inputNumber(digit or -1)
    st.last[addr] = now
    st.presses = st.presses + 1
    haptic(side)
    return nil
end

local function touch(side, tip)
    -- still inside the key it pressed? wait until the tip leaves it by touch_release
    local h = st.held[side]
    if h ~= nil then
        local ok, inside = pcall(in_box, h.comp, tip, cfg.touch_margin + cfg.touch_release, cfg.touch_depth + cfg.touch_release)
        if ok and inside and UEVR_UObjectHook.exists(h.comp) then return end
        st.held[side] = nil
    end
    if cfg.touch_need_point ~= 0 and not tip.p then return end
    local r2 = cfg.touch_range ^ 2
    local best = nil
    local diag = cfg.touch_log ~= 0 and st.t - st.diag_t > 1
    local close = cfg.touch_log ~= 0 and st.t - (st.close_t or -1) > 0.25
    local near = nil
    for _, lock in ipairs(st.locks) do
        if UEVR_UObjectHook.exists(lock) and dist2(lock:K2_GetActorLocation(), tip) < r2 then
            for _, k in ipairs(KEYS) do
                local comp = key_comp(lock, k)
                if comp ~= nil then
                    local inside, c = in_box(comp, tip, cfg.touch_margin, cfg.touch_depth)
                    -- physical push (user 16:58): only a tip that was in front of this key last frame and now
                    -- went through its face counts, not one sliding in sideways from the next key
                    if inside and cfg.touch_face_only ~= 0 and st.prev[side] ~= nil then
                        local _, _, front = in_box(comp, st.prev[side], cfg.touch_margin, cfg.touch_depth)
                        inside = front
                    end
                    if diag or close then
                        local l = comp:K2_GetComponentLocation()
                        local d = math.sqrt(dist2(l, tip))
                        if near == nil or d < near.d then near = { d = d, key = k, comp = comp } end
                    end
                    if inside and (best == nil or c < best.c) then best = { lock = lock, key = k, comp = comp, c = c } end
                end
            end
        end
    end
    -- within 6 cm of a key: tip in that key box's own frame (cm; box is +-2 x, +-1 y (face axis), +-2 z), 4x a second
    if close and near ~= nil and near.d < 6 then
        st.close_t = st.t
        local _, _, front, lx, ly, lz = in_box(near.comp, tip, 0, 0)
        log(string.format("%s tip near %s: local x %.1f y %.1f z %.1f%s", side == 1 and "right" or "left", near.key, lx, ly, lz, front and " (in front of the face)" or ""))
    end
    if diag then
        st.diag_t = st.t
        local nl, nd = nil, nil
        for _, lock in ipairs(st.locks) do
            if UEVR_UObjectHook.exists(lock) then local d = math.sqrt(dist2(lock:K2_GetActorLocation(), tip)); if nd == nil or d < nd then nd = d end end
        end
        log(string.format("%s tip pointing at (%.1f %.1f %.1f): nearest keypad %s cm, nearest key %s", side == 1 and "right" or "left",
            tip.x, tip.y, tip.z, nd and string.format("%.0f", nd) or "none", near and string.format("%s %.1f cm", near.key, near.d) or "none in range"))
    end
    if best == nil then return end
    st.held[side] = best
    local why = press(best.lock, best.key, side)
    if cfg.touch_log ~= 0 then
        log(string.format("%s %s on %s (%s hand, tip %.1f %.1f %.1f)%s", why and "blocked" or "press", best.key,
            best.lock:get_fname():to_string(), side == 1 and "right" or "left", tip.x, tip.y, tip.z, why and (": " .. why) or ""))
    end
end

uevr.sdk.callbacks.on_post_engine_tick(perf_wrap("post tick", function(engine, delta)
    st.t = st.t + delta
    clock = st.t
    if cfg.touch_on == 0 then return end
    if st.t - tips_t > 0.25 then tips = {} end   -- plugin stopped sending (hands gone, touch_on=0 there)
    local ok, err = pcall(function()
        if st.t - st.scan_t > 2 then st.scan_t = st.t; scan() end
        if not st.tips_logged and next(tips) ~= nil then st.tips_logged = true; log("fingertips arriving from votv_controls.dll") end
        if #st.locks == 0 then return end
        local pawn = api:get_local_pawn(0)
        if pawn ~= nil then pcall(hand_comps, pawn) end
        for side = 0, 1 do
            local tip = tips[side]
            if tip ~= nil then local ok2, t2 = pcall(current_tip, side, tip); if ok2 then tip = t2 end end
            if tip ~= nil then touch(side, tip) else st.held[side] = nil end
            pcall(marker, side, tip)
            st.prev[side] = tip
        end
    end)
    if not ok then st.fails = st.fails + 1; if st.fails <= 5 then log("tick error " .. tostring(err)) end end
end))

log("loaded (keypads; tips come from votv_controls.dll)")
