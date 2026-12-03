-- VOTV VR: aim from the right hand (UEVR Lua). Controls thread, 2026-11-27. Rung 2 of CONTROLS.md section 5.
--
-- Why: every look/use/pick-up/carry ray in the game comes from mainPlayer_C:arm(), which reads the
-- *player camera manager actor's* location and forward vector (docs/GAME-INTERNALS.md section 3). With UEVR's
-- right-controller aim only the direction followed the hand while the ray still started at the head, so the
-- selection landed above and left of where the hand pointed (user 2026-11-27 02:07, stuck at the keypad).
--
-- How: a scene component added to the pawn is driven by the right controller (UEVR UObjectHook motion
-- controller state, permanent). After each world tick (after the camera manager's own update, before the
-- pawn's next tick) the camera manager *actor* is moved to that component's location and rotation. The
-- rendered view comes from the camera cache, not the actor, so the view doesn't move; the game's rays do.
-- UEVR's own aim method stays on Head (plugin setting ctl_aim_method=1), so walking and the HUD follow the head.
--
-- Optional: hand_arms=1 also attaches the game's first-person arms meshes to the controllers.
-- Settings arrive from the controls plugin as "votv_cfg" Lua events (keys hand_*, from scripts\votv_controls.txt;
-- UEVR 1.05 Lua has no file access). Idle until the plugin is seen. Log lines: "[votv-hand]".


-- Perf timing (optimization pass 2026-12-01): how long this script's engine-tick callbacks take. One summary line per
-- callback every 30 s, and a line at once for any single call over 20 ms (max 10 per 30 s), to name the script behind
-- the 2-second stutter. Clock: os.clock (wall clock on Windows) if this Lua has it, else KismetMathLibrary.Now.
local perf_wrap
do
    local name = "hand_aim"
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

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-hand] " .. tostring(s)) end) end

local cfg = { hand_aim = 1, hand_arms = 0, hand_log_s = 0, hand_pre_apply = 0, hand_tick_apply = 0, hand_max_cm = 150, hand_gpcm_hook = 1, hand_gpcm_cache = 1, hand_marker_box = 1, hand_hide_flat_marker = 1, hand_marker_cm = 1, debug_squares = 0, hand_use_lock = 1, hand_ragdoll_head = 1 }
local active = false

local function parse_cfg(text)
    for k, v in string.gmatch(text, "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
        local n = tonumber(v)
        if (k:sub(1, 5) == "hand_" or k == "debug_squares") and n ~= nil and cfg[k] ~= n then cfg[k] = n; log("setting " .. k .. "=" .. v) end
    end
end

-- Look-ray lock for the hand pickup (votv_controls.dll, grab_game.hpp): while it picks up a prop at the palm or
-- holds a far prop locked for a pull, the game's look ray must hit that prop. "sx sy sz tx ty tz" = ray from s
-- towards t, "hand tx ty tz" = from the hand towards t, "off" = back to the hand ray. Sent every tick while
-- wanted; a lock not refreshed for 0.25 s is dropped (plugin gone, level change).
local aim_lock, aim_age = nil, 0
-- Pull highlight (votv_controls.dll, grab_game.hpp): "votv_hl" "1" while the palm aims at a pullable prop (the look
-- ray is locked on it), "0" otherwise. While on, the game's own HUD bracket (ui_UI_C.canvas_lookatBounds, sized by
-- calcSize around lookAtActor) is shown instead of hidden. set_hl is defined with the marker code below.
local set_hl
local function parse_aim(d)
    if d == "off" then aim_lock = nil; return end
    local n = {}
    for x in string.gmatch(d, "%-?[%d%.]+") do n[#n + 1] = tonumber(x) end
    if d:sub(1, 4) == "hand" and #n == 3 then aim_lock = { t = n }
    elseif #n == 6 then aim_lock = { s = { n[1], n[2], n[3] }, t = { n[4], n[5], n[6] } }
    else aim_lock = nil end
    aim_age = 0
end

pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then parse_cfg(tostring(data)); active = true
        elseif name == "votv_ctl" then active = true
        elseif name == "votv_aim" then pcall(parse_aim, tostring(data))
        elseif name == "votv_hl" then pcall(set_hl, tostring(data) == "1") end
    end)
end)

local api = uevr.api
local function find(path)
    local ok, o = pcall(function() return api:find_uobject(path) end)
    return ok and o or nil
end
local struct_cls = {}   -- optimization pass 2026-12-01: class looked up once, not per call
local function struct(path)
    local c = struct_cls[path]
    if c == nil then c = find(path); struct_cls[path] = c end
    if c == nil then return nil end
    return StructObject.new(c)
end
local kml = nil
local scene_class = nil
local hit = nil

local function vec(x, y, z) local v = struct("ScriptStruct /Script/CoreUObject.Vector"); v.X = x; v.Y = y; v.Z = z; return v end
local function rot(p, y, r) local v = struct("ScriptStruct /Script/CoreUObject.Rotator"); v.Pitch = p; v.Yaw = y; v.Roll = r; return v end

local state = { pawn = nil, hand = nil, arms_done = false, last_log = 0, t = 0, sets = 0, fails = 0 }

local function attach(comp, hand)
    local s = UEVR_UObjectHook.get_or_add_motion_controller_state(comp)
    if s == nil then return false end
    s:set_hand(hand)
    local ok = pcall(function() s:set_permanent(true) end)
    if not ok then pcall(function() s:set_permanant(true) end) end
    return true
end

local hook_gpcm   -- defined below (needs dist and the camera manager helpers)

local function setup(pawn)
    state.pawn, state.hand, state.arms_done = pawn, nil, false
    -- static library functions are called on the class default object, not the class
    if kml == nil then
        local c = find("Class /Script/Engine.KismetMathLibrary")
        if c ~= nil then pcall(function() kml = c:get_class_default_object() end) end
        kml = kml or find("KismetMathLibrary /Script/Engine.Default__KismetMathLibrary")
    end
    scene_class = scene_class or find("Class /Script/Engine.SceneComponent")
    hit = hit or struct("ScriptStruct /Script/Engine.HitResult")
    if kml == nil or scene_class == nil then log("setup: classes not found"); return end
    local t = kml:MakeTransform(vec(0, 0, 0), rot(0, 0, 0), vec(1, 1, 1))
    local comp = pawn:AddComponentByClass(scene_class, true, t, false)
    if comp == nil then log("setup: AddComponentByClass returned nil"); return end
    if not attach(comp, 1) then log("setup: motion controller state failed"); return end
    state.hand = comp
    hook_gpcm()
    log("hand component attached to the right controller on " .. pawn:get_full_name())
end

local function attach_arms(pawn)
    state.arms_done = true
    local ok1 = pcall(function() return attach(pawn.arms, 1) end)
    local ok2 = pcall(function() return attach(pawn.arms_off, 0) end)
    log("arms attached: right " .. tostring(ok1) .. ", left " .. tostring(ok2))
end

local function dist(a, b) local dx, dy, dz = a.X - b.X, a.Y - b.Y, a.Z - b.Z; return math.sqrt(dx * dx + dy * dy + dz * dz) end

-- Hand ray via the game's own first call: mainPlayer_C:arm() starts with GameplayStatics.GetPlayerCameraManager,
-- then reads that actor's location/rotation/forward (pak call order, docs/GAME-INTERNALS.md section 3).
-- GetPlayerCameraManager is a *native* UFunction, so UEVR's hook_ptr intercepts Blueprint calls to it without
-- touching function flags (forcing FUNC_Native on the Blueprint arm() froze the game on load, run 02:58).
-- Pre-hook: move the camera manager actor to the right hand, so the arm() call that follows uses the hand.
-- The view/HUD come from the camera cache, rewritten by the camera update after the pawn ticks, so they stay on
-- the head (UEVR aim method Head). Other Blueprint users of the camera manager (gravity gun trace, hotbar
-- drop placement) follow the hand too, which is wanted. Counts are logged with the periodic line.
local hook_stats = { calls = 0, moved = 0, max_off = 0, locked = 0 }
local function alive(o) return o ~= nil and UEVR_UObjectHook.exists(o) end
-- Performance (2026-11-30, run 19-35-25): the game calls GetPlayerCameraManager ~3000 times a second (median
-- 5914 per 2 s window, ~40 per frame). Each call used to redo the pawn/controller lookups, two existence checks
-- and a hand read (about ten calls into the engine, each allocating). Now those are done once per frame
-- (gpcm_frame, counted in the pre-engine tick) and every further call that frame only reads the camera manager's
-- location and moves it if something put it back. gpcm_cache=0 (votv_controls.txt hand_gpcm_cache) = old path.
local gpcm_frame, gpcm_seen = 0, -1
local gpcm = { pcm = nil, loc = nil, rot = nil, ok = false, down = false, head = nil, head_rot = nil }
-- Knocked down (fix/ragdoll-floor, user 2026-11-30: hunger collapse, then fell through the floor). The game's wake-up
-- (mainPlayer_C ubergraph 6024, after wakeup()) teleports the pawn to GetPlayerCameraManager().GetActorLocation()
-- + 50 cm with no sweep. Vanilla, that actor sits on the ragdoll's head. With this hook it sat on the right hand,
-- which UEVR places from the view (now the head lying on the floor) minus the real head-to-hand drop, so ~50-70 cm
-- under the floor: the capsule was put into the floor and fell through. While down, the camera manager is kept on
-- the game camera (pawn.Camera = ragdoll head) instead, as vanilla. Setting hand_ragdoll_head (1 = on).
-- "Down" = isRagdoll, or the camera rig (lag) not on crouchRoot: a faint wake-up (passOut) clears isRagdoll at 654E
-- *before* the teleport at 6126, while lag stays on the ragdoll's head until 61CE, just after it. Same for the
-- game's first-person body animations (lag on playermodel head_end): the head ray there is the vanilla one too.
local function pawn_down(pawn)
    local ok, r = pcall(function() return pawn.isRagdoll end)
    if ok and r == true then return true end
    local ok2, off_rig = pcall(function()
        local p = pawn.lag.AttachParent
        return p ~= nil and p ~= pawn.crouchRoot
    end)
    return ok2 and off_rig == true
end
local function move_pcm_to_head(pcm, pawn)
    local loc, r = gpcm.head, gpcm.head_rot
    if loc == nil or cfg.hand_gpcm_cache == 0 then
        loc = pawn.Camera:K2_GetComponentLocation(); r = pawn.Camera:K2_GetComponentRotation()
        gpcm.head, gpcm.head_rot = loc, r
    end
    if dist(pcm:K2_GetActorLocation(), loc) > 0.5 then pcm:K2_SetActorLocationAndRotation(loc, r, false, hit, false) end
end
local function move_pcm_to_hand()
    if state.hand == nil or state.untracked or state.pawn == nil then return end
    local pcm
    if cfg.hand_gpcm_cache ~= 0 and gpcm_seen == gpcm_frame then
        if not gpcm.ok then return end
        pcm = gpcm.pcm
    else
        gpcm_seen = gpcm_frame; gpcm.ok = false; gpcm.loc = nil; gpcm.rot = nil; gpcm.head = nil; gpcm.head_rot = nil
        -- The hook can fire during a level change or respawn before the tick notices the new pawn: never touch a
        -- component or pawn that no longer exists, or a pawn that isn't the current one.
        if not alive(state.hand) or not alive(state.pawn) or api:get_local_pawn(0) ~= state.pawn then return end
        local pc = api:get_player_controller(0)
        pcm = pc and pc.PlayerCameraManager
        if pcm == nil then return end
        gpcm.pcm = pcm; gpcm.ok = true
        gpcm.down = cfg.hand_ragdoll_head ~= 0 and pawn_down(state.pawn)
    end
    if gpcm.down then pcall(move_pcm_to_head, pcm, state.pawn); return end
    if aim_lock ~= nil and kml ~= nil then
        local a = aim_lock
        local from = a.s and vec(a.s[1], a.s[2], a.s[3]) or state.hand:K2_GetComponentLocation()
        local r = kml:FindLookAtRotation(from, vec(a.t[1], a.t[2], a.t[3]))
        pcm:K2_SetActorLocationAndRotation(from, r, false, hit, false)
        hook_stats.calls = hook_stats.calls + 1
        hook_stats.locked = hook_stats.locked + 1
        return
    end
    local loc = gpcm.loc
    if loc == nil or cfg.hand_gpcm_cache == 0 then loc = state.hand:K2_GetComponentLocation(); gpcm.loc = loc end
    local off = dist(pcm:K2_GetActorLocation(), loc)
    hook_stats.calls = hook_stats.calls + 1
    if off > 0.5 then hook_stats.moved = hook_stats.moved + 1 end
    if off > hook_stats.max_off then hook_stats.max_off = off end
    if off > 0.5 then
        local r = gpcm.rot
        if r == nil or cfg.hand_gpcm_cache == 0 then r = state.hand:K2_GetComponentRotation(); gpcm.rot = r end
        pcm:K2_SetActorLocationAndRotation(loc, r, false, hit, false)
    end
end
local gpcm_hooked = false
hook_gpcm = function()
    if gpcm_hooked then return end
    gpcm_hooked = true
    local ok, err = pcall(function()
        -- Run 16:49: find_uobject("Function ...") returned an object without hook_ptr; look the UFunction up
        -- through its class instead (the pattern other UEVR profiles use).
        local cls = find("Class /Script/Engine.GameplayStatics")
        local f = cls and cls:find_function("GetPlayerCameraManager")
        if f == nil then error("GameplayStatics.GetPlayerCameraManager not found") end
        f:hook_ptr(function(fn, obj, locals, result)
            if active and cfg.hand_aim ~= 0 and cfg.hand_gpcm_hook ~= 0 then pcall(move_pcm_to_hand) end
            return true
        end, nil)
    end)
    log(ok and "hooked GameplayStatics.GetPlayerCameraManager (pre: camera manager to the hand)" or ("GetPlayerCameraManager hook failed: " .. tostring(err)))
end


-- Selection marker (user 16:55: the highlight still follows the head). The game's own marker is a flat-screen
-- projection through the head camera (ui_UI_C canvas_lookatBounds / switcher_crosshair), so it can't show a
-- hand-picked target. Instead: hide those two widgets and show the pawn's own lookatBox, a box component the game
-- moves to the look-ray hit point every tick (docs/GAME-INTERNALS.md section 2), as a wire box in the world.
-- Re-applied every second because the game re-shows its widgets. Switches: hand_marker_box, hand_hide_flat_marker.
-- user 2026-11-30: the box is a debug visual: shown only with debug_squares=1 (menu Developer > Debug squares).
local marker_t, ui_cls = 0, nil
local hl = false
local function get_ui()
    ui_cls = ui_cls or find("WidgetBlueprintGeneratedClass /Game/umg/interfaces/ui_UI.ui_UI_C")
    if ui_cls == nil then return nil end
    return UEVR_UObjectHook.get_first_object_by_class(ui_cls, false)
end
set_hl = function(on)
    if on == hl then return end
    hl = on
    if cfg.hand_hide_flat_marker == 0 then return end
    local ui = get_ui()
    if ui == nil then return end
    pcall(function() ui.canvas_lookatBounds:SetVisibility(on and 3 or 2) end)   -- HitTestInvisible (shown) / Hidden
end
local function update_marker(pawn, delta)
    marker_t = marker_t + delta
    if marker_t < 1 then return end
    marker_t = 0
    pcall(function() pawn.lookatBox:SetHiddenInGame(cfg.hand_marker_box == 0 or cfg.debug_squares == 0, false) end)
    -- user 2026-11-29 16:58: the 10 cm box (game default extent 5) is too big; keep it a small point-like marker
    -- (half-size hand_marker_cm; 0 = leave the game's size). Visual only: the box has no collision.
    if cfg.hand_marker_cm > 0 then
        pcall(function()
            local e = pawn.lookatBox.BoxExtent
            if e == nil or math.abs(e.X - cfg.hand_marker_cm) > 0.01 then pawn.lookatBox:SetBoxExtent(vec(cfg.hand_marker_cm, cfg.hand_marker_cm, cfg.hand_marker_cm), false) end
        end)
    end
    if cfg.hand_hide_flat_marker ~= 0 then
        local ui = get_ui()
        if ui == nil then return end
        pcall(function() ui.canvas_lookatBounds:SetVisibility(hl and 3 or 2) end)   -- ESlateVisibility::Hidden unless a pull target
        pcall(function() ui.switcher_crosshair:SetVisibility(2) end)
    end
end

-- Use lock (multi-action objects, 2026-11-30). Objects with several actions (ATV: Sit / Upgrades; crates, laptops,
-- lamps: Use next to Grab) open the game's own action list when E is held for holdDelay (0.2-0.25 s), and releasing
-- E runs the highlighted entry (mainPlayer_C timeUseTimer -> buildActionList, release -> useSelectedAction). The list
-- is built from lookAtActor at that moment. In VR the hand ray drifts off the object while the grip is squeezed
-- (run 2026-11-30_19-35-25, 19:48:58: lookAtActor ATV -> none 0.21 s after E down, so no "Sit"). While the game's
-- E is held and nothing is carried, keep the look ray on the spot it hit at the press: from the hand's position at
-- the press to pawn.lookatBox (the game moves it to the look hit point every tick). The plugin's own pickup lock
-- (votv_aim) wins. Released E, a carried object or an open computer screen ends it. Setting hand_use_lock.
local use_lock, use_was = nil, false
local function update_use_lock(pawn)
    local held = false
    pcall(function() held = pawn.input_use == true end)
    if held == use_was then return end
    use_was = held
    if not held then
        if use_lock ~= nil then log(string.format("use lock off: E released after %.2f s", use_lock.age)) end
        use_lock = nil
        return
    end
    if cfg.hand_use_lock == 0 or aim_lock ~= nil or state.hand == nil then return end
    local la, carried, screen = nil, nil, nil
    pcall(function() la = pawn.lookAtActor end)
    pcall(function() carried = pawn.grabbing_actor end)
    pcall(function() screen = pawn.activeInterface end)
    if la == nil or not alive(la) then return end
    if carried ~= nil and alive(carried) then return end    -- this press drops what is carried
    if screen ~= nil and alive(screen) then return end
    local ok, s, t = pcall(function()
        local h = state.hand:K2_GetComponentLocation()
        local b = pawn.lookatBox:K2_GetComponentLocation()
        return { h.X, h.Y, h.Z }, { b.X, b.Y, b.Z }
    end)
    if not ok or s == nil or t == nil then return end
    use_lock = { s = s, t = t, age = 0 }
    log(string.format("use lock on: E pressed on %s, look ray held on the spot it hit (%.0f cm from the hand) so the game's action list stays on it",
        la:get_fname():to_string(), dist({ X = s[1], Y = s[2], Z = s[3] }, { X = t[1], Y = t[2], Z = t[3] })))
end

-- Knocked-down transitions, logged with the numbers that decide where the wake-up lands (see move_pcm_to_head).
local was_down, down_z = false, nil
local function log_down(pawn)
    local d = pawn_down(pawn)
    if d == was_down then return end
    was_down = d
    local pz = pawn:K2_GetActorLocation().Z
    local head = pawn.Camera:K2_GetComponentLocation()
    local hand = state.hand and state.hand:K2_GetComponentLocation()
    local dz = hand and (head.Z - hand.Z) or 0
    if d then
        down_z = pz
        log(string.format("knocked down (ragdoll or body animation, camera on the body): pawn z %.0f, head z %.0f, hand %.0f cm below the head; %s", pz, head.Z, dz,
            cfg.hand_ragdoll_head ~= 0 and "look ray and wake-up spot stay on the head (hand_ragdoll_head=1)" or "hand_ragdoll_head=0: wake-up spot follows the hand, may land under the floor"))
    else
        log(string.format("back up: pawn z %.0f (%.0f cm %s where you went down), head z %.0f; ray from the hand again", pz,
            math.abs(pz - (down_z or pz)), pz < (down_z or pz) and "below" or "above", head.Z))
    end
end

uevr.sdk.callbacks.on_post_engine_tick(perf_wrap("post tick", function(engine, delta)
    if use_lock ~= nil then
        use_lock.age = use_lock.age + delta
        if use_lock.age > 10 then log("use lock off: still held after 10 s (pawn changed?), giving the ray back to the hand"); use_lock = nil end
    end
    if use_lock ~= nil then
        if aim_lock == nil then aim_lock = { s = use_lock.s, t = use_lock.t, use = true } end
        if aim_lock.use then aim_age = 0 end
    end
    if aim_lock ~= nil then
        aim_age = aim_age + delta
        if aim_age > 0.25 then aim_lock = nil end
    end
    if not active or cfg.hand_aim == 0 then return end
    local ok, err = pcall(function()
        local pawn = api:get_local_pawn(0)
        if pawn == nil then return end
        local pn = pawn:get_full_name()
        if not pn:find("mainPlayer") then return end
        if pawn ~= state.pawn or state.hand == nil or not UEVR_UObjectHook.exists(state.hand) then setup(pawn) end
        if state.hand == nil then return end
        pcall(update_use_lock, pawn)
        pcall(log_down, pawn)
        if use_lock == nil and aim_lock ~= nil and aim_lock.use then aim_lock = nil end
        pcall(update_marker, pawn, delta)
        if cfg.hand_arms ~= 0 and not state.arms_done then attach_arms(pawn) end
        local pc = api:get_player_controller(0)
        local pcm = pc and pc.PlayerCameraManager
        if pcm == nil then return end
        local loc = state.hand:K2_GetComponentLocation()
        local r = state.hand:K2_GetComponentRotation()
        -- Controller not tracked yet (self-check 02:29: hand reported 403 cm from the head with zero rotation):
        -- leave the game's own head ray alone.
        local head = pawn.Camera:K2_GetComponentLocation()
        if dist(loc, head) > (cfg.hand_max_cm or 150) then
            if not state.untracked then state.untracked = true; log("hand too far from head (untracked?): using the head ray") end
            return
        end
        if state.untracked then state.untracked = false; log("hand tracked again: ray from the hand") end
        -- Per-frame move off by default (run 02:45: turning the camera manager with the hand swung the HUD);
        -- the arm() pre-hook moves it only for the game's own ray, and the camera update puts it back before rendering.
        if cfg.hand_tick_apply ~= 0 then pcm:K2_SetActorLocationAndRotation(loc, r, false, hit, false) end
        state.sets = state.sets + 1
        state.t = state.t + delta
        if cfg.hand_log_s > 0 and state.t - state.last_log >= cfg.hand_log_s then
            state.last_log = state.t
            local head = pawn.Camera:K2_GetComponentLocation()
            local now = pcm:K2_GetActorLocation()
            log(string.format("hand-head %.0f cm, pcm-hand %.1f cm, hand rot p%.0f y%.0f, sets %d; GetPlayerCameraManager calls %d, camera manager moved to the hand %d times (max %.0f cm away), locked on a pickup target %d",
                dist(loc, head), dist(now, loc), r.Pitch, r.Yaw, state.sets, hook_stats.calls, hook_stats.moved, hook_stats.max_off, hook_stats.locked))
            hook_stats.calls, hook_stats.moved, hook_stats.max_off, hook_stats.locked = 0, 0, 0, 0
        end
    end)
    if not ok then
        state.fails = state.fails + 1
        if state.fails <= 5 then log("tick error " .. tostring(err)) end
    end
end))

-- Also apply at the start of the next frame (in case anything resets the camera manager actor between frames),
-- and log where the game's own look ray actually went (user 02:33: "I don't highlight things with my hand
-- anymore, that is done with my view"). Angles are between directions from the hand (or the head) and the
-- game's look hit point (pawn.hitResult): small "from hand" = the game aims with the hand.
local function angle(a, b)
    local la = math.sqrt(a.X * a.X + a.Y * a.Y + a.Z * a.Z); local lb = math.sqrt(b.X * b.X + b.Y * b.Y + b.Z * b.Z)
    if la < 1e-6 or lb < 1e-6 then return -1 end
    local d = (a.X * b.X + a.Y * b.Y + a.Z * b.Z) / (la * lb)
    return math.deg(math.acos(math.max(-1, math.min(1, d))))
end
local function sub(a, b) return { X = a.X - b.X, Y = a.Y - b.Y, Z = a.Z - b.Z } end

local pre_t = 0
uevr.sdk.callbacks.on_pre_engine_tick(perf_wrap("pre tick", function(engine, delta)
    gpcm_frame = gpcm_frame + 1   -- new frame: the GetPlayerCameraManager hook redoes its lookups once
    if not active or cfg.hand_aim == 0 or state.hand == nil or state.untracked then return end
    pcall(function()
        local pcm = api:get_player_controller(0).PlayerCameraManager
        local loc = state.hand:K2_GetComponentLocation()
        local r = state.hand:K2_GetComponentRotation()
        local moved = dist(pcm:K2_GetActorLocation(), loc)
        if cfg.hand_pre_apply ~= 0 then pcm:K2_SetActorLocationAndRotation(loc, r, false, hit, false) end
        pre_t = pre_t + delta
        if cfg.hand_log_s <= 0 or pre_t < cfg.hand_log_s then return end
        pre_t = 0
        local pawn = state.pawn
        local hf = state.hand:GetForwardVector()
        local pf = pcm:GetActorForwardVector()
        local head = pawn.Camera:K2_GetComponentLocation()
        local vf = pawn.Camera:GetForwardVector()
        local hr = nil
        pcall(function() hr = pawn.hitResult end)
        local hp, ts = nil, nil
        pcall(function() hp = hr.bBlockingHit and hr.ImpactPoint or hr.TraceEnd; ts = hr.TraceStart end)
        if ts == nil then hp = nil end
        local msg = string.format("pre-tick: pcm moved %.1f cm since last set, pcm-vs-hand dir %.1f deg, view-vs-hand dir %.1f deg",
            moved, angle(pf, hf), angle(vf, hf))
        -- The look target the game picked, by its location (FHitResult fields don't read from Lua here).
        local la = nil
        pcall(function() la = pawn.lookAtActor end)
        if la ~= nil then
            local ok2, alo = pcall(function() return la:K2_GetActorLocation() end)
            if ok2 and alo ~= nil then
                msg = msg .. string.format(" | look target %s: off hand ray %.1f deg, off head view %.1f deg",
                    la:get_fname():to_string(), angle(sub(alo, loc), hf), angle(sub(alo, head), vf))
            end
        end
        if hp ~= nil then
            msg = msg .. string.format(" | game hit %s: from hand %.1f deg, from head %.1f deg; game trace starts %.0f cm from hand, %.0f cm from head",
                tostring(hr.bBlockingHit), angle(sub(hp, loc), hf), angle(sub(hp, head), vf), dist(ts, loc), dist(ts, head))
        end
        log(msg)
    end)
end))

log("loaded (idle until the controls plugin is seen)")
