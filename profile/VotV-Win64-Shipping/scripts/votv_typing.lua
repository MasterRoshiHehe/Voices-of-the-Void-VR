-- VOTV VR: typing hands (UEVR Lua). Typing thread, 2026-11-29.
--
-- User 2026-11-29 18:40: "if I lay down my controllers to use my irl keyboard with the games interfaces, when I put
-- down the controllers and they are idle, my vr hands will be placed over the in game keyboard and when I press
-- buttons my VR hands will press buttons on the keyboard in game".
--
-- votv_controls.dll (typing.hpp) decides when: both controllers still for typing_idle_s while the game holds the view
-- on a computer; it ends when any button, trigger or stick is touched (or a controller moves, with typing_wake_move=1). It curls the fingers
-- (typing pose, the key's finger dips per real key press) and sends "votv_type" Lua events:
--   on <right comp> <left comp> <lcol> <lrow> <rcol> <rrow> | off | tip <side> x y z | key <side> <finger> <dcol> <drow>
-- This script places the two PolyOne hands (votv_hands.lua, hands_style 4) over the desk keyboard: it moves each hand's
-- frame component (the parent of the hand mesh, child of the controller root) so the index fingertip rests over F / J,
-- and slides a hand by (key - finger's home key) when one of its fingers presses a key. The frame's own relative
-- transform is saved on "on" and put back on "off", so the hand returns to the controller.
--
-- Keyboard (dumps, objects/laptop.txt): laptop_C.pcpart_keyboard is a ChildActorComponent whose actor is a prop_C; its
-- StaticMesh component holds the keyboard mesh (varies, getPcPartsData), a physics prop on a cable. No key components,
-- so keys sit on the mesh's top face from a standard full-size layout (typing.hpp): typing_cols x typing_rows key units
-- across the face minus typing_margin on each side. Long horizontal axis = along the rows; the side facing the camera =
-- front (space bar). Each "on" logs the keyboard size so the layout can be tuned.
--
-- Settings (scripts\votv_controls.txt, live): typing_on, typing_range (cm from the player to the computer),
-- typing_cols, typing_rows, typing_margin (fraction per side), typing_kb_height (cm fingertip above the key tops),
-- typing_kb_x / typing_kb_y / typing_z (cm: towards the screen, outwards per hand, up), typing_pitch / typing_yaw /
-- typing_roll (deg: fingers tipped down, turned inwards, back of the hand tilted outwards), typing_follow (share of
-- the key distance a hand slides), typing_slide (1/s), typing_return_ms (ms after its last key a hand goes home),
-- typing_flip (1 = swap front and back if the keyboard is detected the wrong way round). Without a keyboard prop within
-- typing_range of the view: typing_desk_fwd / typing_desk_down / typing_desk_side (cm from the tracking origin to each index
-- fingertip), typing_key_cm (key pitch of the slide). Log lines: "[votv-typing]".


-- Perf timing (optimization pass 2026-12-01): how long this script's engine-tick callbacks take. One summary line per
-- callback every 30 s, and a line at once for any single call over 20 ms (max 10 per 30 s), to name the script behind
-- the 2-second stutter. Clock: os.clock (wall clock on Windows) if this Lua has it, else KismetMathLibrary.Now.
local perf_wrap
do
    local name = "typing"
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

local function log(s) pcall(function() uevr.params.functions.log_info("[votv-typing] " .. tostring(s)) end) end

local cfg = { typing_on = 1, typing_range = 90, typing_measured = 1, typing_desk_fwd = 72, typing_desk_down = 55, typing_desk_side = 13, typing_key_cm = 2.4, typing_cols = 22.5, typing_rows = 6.5, typing_margin = 0.03,
              typing_kb_height = -0.3, typing_kb_x = 0, typing_kb_y = 3.5, typing_z = 0, typing_pitch = -10, typing_yaw = -10,
              typing_roll = -5, typing_follow = 1, typing_slide = 14, typing_return_ms = 600, typing_flip = 0 }
-- Per keyboard, per key group offsets (user 2026-11-30: "let me configure precise placement ... for the keyboards"):
-- typing_<kb>_<group>_<x|y|z> in cm, x towards the screen, y to the right, z up. kb: pc (computer keyboard newpc),
-- coords / download (signal desk keyboards), other (any other keyboard model). group: main, arrow (arrows and the
-- keys above them), pad (number pad). Menu: Typing hands > Position: keyboards > <keyboard>.
local KB_IDS, GROUPS = { "pc", "coords", "download", "other" }, { "main", "arrow", "pad" }
for _, k in ipairs(KB_IDS) do for _, g in ipairs(GROUPS) do for _, a in ipairs({ "x", "y", "z" }) do cfg["typing_" .. k .. "_" .. g .. "_" .. a] = 0 end end end
local function parse_cfg(text)
    for k, v in string.gmatch(text, "([%w_]+)%s*=%s*(%-?[%d%.]+)") do
        if cfg[k] ~= nil then
            local n = tonumber(v)
            if n ~= nil and cfg[k] ~= n then cfg[k] = n; log("setting " .. k .. "=" .. v) end
        end
    end
end

local st = { on = false, want = false, names = {}, home = {}, tip = {}, off = { [0] = { 0, 0, 0 }, [1] = { 0, 0, 0 } },
             press = {}, rest = {}, last_key = { [0] = -1e9, [1] = -1e9 }, clock = 0, fails = 0 }

-- typing.hpp home(): where each finger rests (index on F / J, thumbs on the space bar), key units
local function finger_home(side, finger)
    if finger == 0 then return side == 1 and 7.6 or 6.1, 0.5 end
    return side == 1 and 8.25 + (finger - 1) or 5.25 - (finger - 1), 2.5
end
-- key group of a grid key (typing.hpp columns): number pad right of 18.4, arrows / navigation keys 15.25 .. 18.4
local function key_group(col, row)
    if col >= 18.4 then return "pad" elseif col >= 15.25 then return "arrow" end
    return "main"
end

-- Right hand rests on the number pad / arrow keys after using them (user 2026-12-01: "the location of the numpad isn't
-- always consistent when the hand moves back to the default keyboard position and then moves to the numpad again").
-- Was: typing_return_ms after every key the hand slid home to J, so typing digits at reading speed sent it back and forth
-- and each first digit dipped while still sliding. Now it stays on the group it last used (index on numpad 4, or on Left)
-- until the right hand types a main-block key. Rest = finger home col/row, key col/row (as st.press).
local REST = { pad = { 8.25, 2.5, 19.0, 2.5 }, arrow = { 8.25, 2.5, 15.75, 0.5 } }
-- Windows reports numpad Enter as VK_RETURN like the main Enter (GetAsyncKeyState has no extended flag), so typing.hpp
-- maps it to the main Enter (13.9, 2.5), pinky: the hand jumped back to the main block after every number entry. While
-- the right hand rests on the number pad, Enter is the numpad Enter (full-size grid col 22, rows 0.5-1.5).
local MAIN_ENTER, PAD_ENTER = { 13.9, 2.5 }, { 22.0, 1.0 }

local function typing_return_ms_text() return tostring(cfg.typing_return_ms) .. " ms" end
local function words(s) local w = {}; for x in string.gmatch(s, "%S+") do w[#w + 1] = x end; return w end
local function on_type(data)
    local w = words(data)
    if w[1] == "on" and #w >= 7 then
        st.want = true; st.names = { [1] = w[2], [0] = w[3] }
        st.home = { [0] = { tonumber(w[4]), tonumber(w[5]) }, [1] = { tonumber(w[6]), tonumber(w[7]) } }
        st.off = { [0] = { 0, 0, 0 }, [1] = { 0, 0, 0 } }; st.press = {}; st.rest = {}
    elseif w[1] == "track" and #w >= 12 then
        local n = {}; for i = 2, 12 do n[#n + 1] = tonumber(w[i]) end
        st.track = n; st.vmap = nil
    elseif w[1] == "off" then st.want = false
    elseif w[1] == "tip" and #w >= 5 then st.tip[tonumber(w[2])] = { tonumber(w[3]), tonumber(w[4]), tonumber(w[5]) }
    elseif w[1] == "key" and #w >= 5 then
        local side, finger = tonumber(w[2]), tonumber(w[3])
        local hc, hr = finger_home(side, finger)
        local kc, kr = hc + tonumber(w[4]), hr + tonumber(w[5])
        if side == 1 and finger == 4 and st.rest[1] == "pad" and math.abs(kc - MAIN_ENTER[1]) < 0.02 and math.abs(kr - MAIN_ENTER[2]) < 0.02 then
            kc, kr = PAD_ENTER[1], PAD_ENTER[2]
        end
        st.press[side] = { hc, hr, kc, kr }   -- finger home col/row, key col/row
        st.last_key[side] = st.clock
        if side == 1 then
            local g = key_group(kc, kr)
            local r = g ~= "main" and g or nil
            if r ~= st.rest[1] then
                log(r and ("right hand stays on the " .. (r == "pad" and "number pad" or "arrow keys") .. " until it types a main-block key (key col " .. kc .. " row " .. kr .. ")")
                      or ("right hand goes back to the main keys after " .. typing_return_ms_text() .. " (key col " .. kc .. " row " .. kr .. ")"))
                st.rest[1] = r
            end
        end
    end
end

pcall(function()
    uevr.sdk.callbacks.on_lua_event(function(name, data)
        if name == "votv_cfg" then parse_cfg(tostring(data))
        elseif name == "votv_type" then on_type(tostring(data)) end
    end)
end)

local api = uevr.api
local function find(path) local ok, o = pcall(function() return api:find_uobject(path) end); return ok and o or nil end
local struct_cls = {}   -- optimization pass 2026-12-01: class looked up once, not per call
local function struct(path) local c = struct_cls[path]; if c == nil then c = find(path); struct_cls[path] = c end; return c and StructObject.new(c) or nil end
local function uvec(x, y, z) local v = struct("ScriptStruct /Script/CoreUObject.Vector"); v.X = x; v.Y = y; v.Z = z; return v end
local kml = nil
local function lib()
    if kml == nil then local c = find("Class /Script/Engine.KismetMathLibrary"); if c then pcall(function() kml = c:get_class_default_object() end) end end
    return kml
end

-- plain Lua vectors {x, y, z}
local function V(u) return { u.X, u.Y, u.Z } end
local function add(a, b) return { a[1] + b[1], a[2] + b[2], a[3] + b[3] } end
local function sub(a, b) return { a[1] - b[1], a[2] - b[2], a[3] - b[3] } end
local function mul(a, s) return { a[1] * s, a[2] * s, a[3] * s } end
local function dot(a, b) return a[1] * b[1] + a[2] * b[2] + a[3] * b[3] end
local function cross(a, b) return { a[2] * b[3] - a[3] * b[2], a[3] * b[1] - a[1] * b[3], a[1] * b[2] - a[2] * b[1] } end
local function norm(a) local l = math.sqrt(dot(a, a)); return l > 1e-6 and mul(a, 1 / l) or a end

local function hand_comp(pawn, side)
    local cls = find("Class /Script/ProceduralMeshComponent.ProceduralMeshComponent")
    if cls == nil then return nil end
    local list = nil
    pcall(function() list = UEVR_UObjectHook.get_objects_by_class(cls, false) end)
    for _, c in ipairs(list or {}) do
        local ok, hit = pcall(function() return c:get_fname():to_string() == st.names[side] and c:GetOwner():get_full_name() == pawn:get_full_name() end)
        if ok and hit then return c end
    end
    return nil
end

-- Measured key layouts (2026-11-29, from the game's own meshes exported with tools\handmesh: hand-mesh\desk_export,
-- key-top clusters per mesh; numbers in the component's local cm). C = a point on the key-top plane, r = along the rows
-- (towards the player's right), d = towards the player (tilted with the board), n = key-top normal, left = x of the main
-- block's left edge along r, px = 1u key pitch, v0 = d of the space-bar row, pv = row pitch, nav / pad = extra columns
-- before the arrow block / number pad compared with typing.hpp's full-size grid.
--   newpc_pc_keyboard (laptop_C keyboard prop): 106 modelled keys, tops 2.18 cm, 10 deg tilt, front = +Y.
--   newnewdesk (signal desk analogDScreenTest_C.desk): two keyboards in the coords panel section, 2.4 cm tops, 3.07 cm
--   pitch, 14 deg tilt, no F row; "download" in front of screen_download, "coords" (plus a keypad) in front of screen_coords.
--   Their arrow keys sit inside the main block (2026-11-30 re-measure, key-top clusters in layout cm: coords Up 18.32
--   row 1.5, Left / Down / Right 15.27 / 18.26 / 21.31 row 0.5; download 15.68 / 18.67 / 21.72), about 2.5 keys left
--   of the full-size grid: arrows = column shift for the arrow keys (was nav = 0, so they landed on the keypad).
local LAYOUTS = {
    newpc = { C = { 0, 0, 3.527 }, r = { 1, 0, 0 }, d = { 0, 0.985, -0.174 }, n = { 0, 0.174, 0.985 },
              left = -33.8, px = 2.773, v0 = 7.82, pv = 2.79, nav = 1.45, pad = 2.1 },
    desk_download = { C = { -143.66, -73.80, 69.74 }, r = { 0.365, -0.931, -0.009 }, d = { 0.904, 0.357, -0.237 }, n = { 0.224, 0.078, 0.972 },
                      left = -25.4, px = 3.07, v0 = 7.3, pv = 3.1, nav = 0, arrows = -2.39, pad = -1.77 },
    desk_coords = { C = { -129.90, 47.42, 66.01 }, r = { -0.400, -0.917, 0.006 }, d = { 0.889, -0.389, -0.241 }, n = { 0.223, -0.091, 0.970 },
                    left = -25.4, px = 3.07, v0 = 7.3, pv = 3.1, nav = 0, arrows = -2.52, pad = -1.77 },
}
local KB_ID = { newpc = "pc", desk_coords = "coords", desk_download = "download" }

-- component-local point / direction -> world
local function comp_xf(comp)
    return { loc = V(comp:K2_GetComponentLocation()), ax = { V(comp:GetForwardVector()), V(comp:GetRightVector()), V(comp:GetUpVector()) },
             sc = V(comp:K2_GetComponentScale()) }
end
local function xf_point(x, p) local w = x.loc; for i = 1, 3 do w = add(w, mul(x.ax[i], p[i] * x.sc[i])) end; return w end
local function xf_dir(x, v) local w = { 0, 0, 0 }; for i = 1, 3 do w = add(w, mul(x.ax[i], v[i] * x.sc[i])) end; return norm(w) end

local function layout_frame(rec)
    local L, x = LAYOUTS[rec.layout], comp_xf(rec.comp)
    local f = { def = true, id = KB_ID[rec.layout] or "other", right = xf_dir(x, L.r), back = mul(xf_dir(x, L.d), -1), up = xf_dir(x, L.n) }
    f.key = function(col, row)
        local c = col
        if c >= 18.4 then c = c + L.pad elseif c >= 15.25 then c = c + ((row < 2 and L.arrows) or L.nav) end
        local xr, v = L.left + c * L.px, L.v0 - (row - 0.5) * L.pv
        return xf_point(x, add(add(L.C, mul(L.r, xr)), mul(L.d, v)))
    end
    return f
end

-- Keyboards near the view: laptop_C keyboard props (measured layout for newpc_pc_keyboard, else the mesh bounds) and
-- the signal desk's two built-in keyboards. Nearest home row (F/J) within typing_range of the view wins.
local function find_keyboard(pawn, view)
    local cands = {}
    local function each(path, fn)
        local cls = find(path)
        if cls == nil then return end
        local list = nil
        pcall(function() list = UEVR_UObjectHook.get_objects_by_class(cls, false) end)
        for _, o in ipairs(list or {}) do
            if UEVR_UObjectHook.exists(o) and not o:get_full_name():find("Default__") then pcall(fn, o) end
        end
    end
    each("BlueprintGeneratedClass /Game/objects/laptop.laptop_C", function(o)
        local comp = o.pcpart_keyboard.ChildActor.StaticMesh
        local mesh = comp.StaticMesh:get_fname():to_string()
        local rec = { comp = comp, name = "computer keyboard " .. mesh, layout = mesh == "newpc_pc_keyboard" and "newpc" or nil }
        if rec.layout and cfg.typing_measured ~= 0 then rec.at = layout_frame(rec).key(6.75, 2.5) else rec.at = V(comp:K2_GetComponentLocation()) end
        cands[#cands + 1] = rec
    end)
    each("BlueprintGeneratedClass /Game/test/analogDScreenTest.analogDScreenTest_C", function(o)
        if cfg.typing_measured == 0 then return end
        for _, k in ipairs({ "desk_download", "desk_coords" }) do
            local rec = { comp = o.desk, name = "signal desk keyboard (" .. k:sub(6) .. ")", layout = k }
            rec.at = layout_frame(rec).key(6.75, 2.5)
            cands[#cands + 1] = rec
        end
    end)
    local best, bd = nil, cfg.typing_range
    for _, c in ipairs(cands) do
        local e = sub(c.at, view)
        local d = math.sqrt(dot(e, e))
        if d < bd then best, bd = c, d end
    end
    if best == nil then return nil, "no keyboard within " .. cfg.typing_range .. " cm of the view (" .. #cands .. " checked)" end
    return best, string.format("%s, %.0f cm from the view", best.name, bd)
end

-- Keyboard frame in world space: centre of the top face, right (along rows, from the player's view), back (away from
-- the player), up, and the key-area size in cm.
local function keyboard_frame(comp, cam)
    local box = comp.StaticMesh:GetBoundingBox()
    local mn, mx = V(box.Min), V(box.Max)
    local sc = V(comp:K2_GetComponentScale())
    local ax = { V(comp:GetForwardVector()), V(comp:GetRightVector()), V(comp:GetUpVector()) }
    local loc = V(comp:K2_GetComponentLocation())
    local len = { (mx[1] - mn[1]) * sc[1], (mx[2] - mn[2]) * sc[2] }
    local top = loc
    top = add(top, mul(ax[1], (mn[1] + mx[1]) / 2 * sc[1]))
    top = add(top, mul(ax[2], (mn[2] + mx[2]) / 2 * sc[2]))
    top = add(top, mul(ax[3], mx[3] * sc[3]))
    local up = ax[3]
    local long, short, L, D = ax[1], ax[2], len[1], len[2]
    if len[2] > len[1] then long, short, L, D = ax[2], ax[1], len[2], len[1] end
    local back = dot(sub(cam, top), short) > 0 and mul(short, -1) or short
    if cfg.typing_flip ~= 0 then back = mul(back, -1) end
    local right = cross(up, back)
    if dot(right, long) < 0 then long = mul(long, -1) end
    return { id = "other", top = top, right = long, back = back, up = up, W = L * (1 - 2 * cfg.typing_margin), D = D * (1 - 2 * cfg.typing_margin), L = L, Dfull = D, H = (mx[3] - mn[3]) * sc[3] }
end

local function key_point(kb, col, row)
    local u, v = col / cfg.typing_cols - 0.5, row / cfg.typing_rows - 0.5
    return add(add(kb.top, mul(kb.right, u * kb.W)), mul(kb.back, v * kb.D))
end

local function rotate(a, axis, deg)   -- Rodrigues
    local r, c, s = math.rad(deg), math.cos(math.rad(deg)), math.sin(math.rad(deg))
    return add(add(mul(a, c), mul(cross(axis, a), s)), mul(axis, dot(axis, a) * (1 - c)))
end

-- No keyboard prop near the view (the signal desk, analogDScreenTest_C, has its keys in the desk mesh): the hands go
-- to a fixed spot in front of UEVR's tracking origin (= the game camera at the computer, which makeLookAt holds still),
-- facing the origin's forward. Run 19:23 showed why not the headset: the pose was taken from the headset at the moment
-- typing started, and with Hold typing pose that was while looking at the menu, so the tuned offsets landed elsewhere
-- next time. Defaults from the user's marks 2026-11-29 18:58 (grips ~66 cm ahead of, ~53 cm below and ~14 cm either side
-- of the origin; fingertips a little further). The tracking-to-world yaw comes from the two controllers (tracking
-- positions from the "track" event vs their components' world positions, read once per start).
local function view_frame()
    local t = st.track
    if t == nil then return nil end
    local function loc(x, y, z) return { -z * 100, x * 100, y * 100 } end   -- OpenXR (x right, y up, z back) -> fwd, right, up (cm)
    local hp, hf, tl, tr = loc(t[1], t[2], t[3]), loc(t[4], 0, t[5]), loc(t[6], t[7], t[8]), loc(t[9], t[10], t[11])
    -- controller world positions read once per "on" (typing_hold keeps the pose while the controllers move)
    if st.vmap == nil then
        st.vmap = { V(st.hands[0].frame:GetAttachParent():K2_GetComponentLocation()), V(st.hands[1].frame:GetAttachParent():K2_GetComponentLocation()) }
    end
    local wl, wr = st.vmap[1], st.vmap[2]
    local td, wd = sub(tr, tl), sub(wr, wl)
    local yaw
    if td[1] * td[1] + td[2] * td[2] > 25 then yaw = math.atan(wd[2], wd[1]) - math.atan(td[2], td[1])
    else yaw = math.rad(st.cam_yaw or 0) - math.atan(hf[2], hf[1]) end
    local c, s = math.cos(yaw), math.sin(yaw)
    local function rot(v) return { v[1] * c - v[2] * s, v[1] * s + v[2] * c, v[3] } end
    local function world(v) return add(wl, rot(sub(v, tl))) end
    local up = { 0, 0, 1 }
    local back = rot(hf); back[3] = 0; back = norm(back)
    local right = cross(up, back)
    local head = world({ 0, 0, 0 })
    back = norm(rot({ 1, 0, 0 }))
    right = cross(up, back)
    local home = {}
    for side = 0, 1 do
        local m = side == 1 and 1 or -1
        home[side] = add(add(add(head, mul(back, cfg.typing_desk_fwd)), mul(right, m * cfg.typing_desk_side)), mul(up, -cfg.typing_desk_down))
    end
    return { view = true, back = back, right = right, up = up, home = home }
end

-- a key's point on this keyboard (grid col/row, typing.hpp); only differences between keys are used for the view fallback
local function key_at(kb, col, row)
    if kb.def then return kb.key(col, row) end
    if kb.view then return add(add(kb.home[1], mul(kb.right, (col - 8.25) * cfg.typing_key_cm)), mul(kb.back, (row - 2.5) * cfg.typing_key_cm)) end
    return key_point(kb, col, row)
end

-- Where a hand slides to, in cm along the keyboard (right, back, up) from its home: the pressing finger's key minus
-- that finger's home key, both measured on this keyboard (so the arrow / number pad shifts of the measured layouts
-- count; was grid units, scaled before the shifts), times typing_follow, plus this keyboard's key group offset.
local function slide_goal(side, kb)
    local p, grp, d = st.press[side], "main", { 0, 0, 0 }
    if p ~= nil then
        d = mul(sub(key_at(kb, p[3], p[4]), key_at(kb, p[1], p[2])), cfg.typing_follow)
        grp = key_group(p[3], p[4])
    end
    local g = { dot(d, kb.right), dot(d, kb.back), dot(d, kb.up) }
    if kb.id ~= nil then
        local pre = "typing_" .. kb.id .. "_" .. grp .. "_"
        g[1] = g[1] + (cfg[pre .. "y"] or 0); g[2] = g[2] + (cfg[pre .. "x"] or 0); g[3] = g[3] + (cfg[pre .. "z"] or 0)
    end
    return g
end

local function place(side, kb, hit)
    local h = st.hands[side]
    if h == nil then return end
    local m = side == 1 and 1 or -1
    -- hand orientation: fingers (mesh X) towards the screen, tipped down; back of the hand (mesh Z) up
    local fx = rotate(kb.back, kb.up, m * cfg.typing_yaw)                 -- turned inwards (right hand to the left)
    local side_ax = norm(cross(kb.up, fx))
    fx = rotate(fx, side_ax, cfg.typing_pitch)                            -- fingertips down
    local fz = norm(cross(fx, side_ax))
    fz = rotate(fz, fx, -m * cfg.typing_roll)                             -- thumb side up, back tilted outwards
    if dot(fz, kb.up) < 0 then fz = mul(fz, -1) end
    local rot = kml:MakeRotFromXZ(uvec(fx[1], fx[2], fx[3]), uvec(fz[1], fz[2], fz[3]))
    local o = st.off[side]
    local hm = st.home[side]
    local target
    if kb.view then target = kb.home[side]
    else   -- typing_kb_x/y/z/height belong to the keyboard page only (run 19:23: typing_kb_x=28 set at the desk)
        target = key_at(kb, hm[1], hm[2])
        target = add(target, mul(kb.up, cfg.typing_kb_height + cfg.typing_z))
        target = add(target, mul(kb.back, cfg.typing_kb_x))
        target = add(target, mul(kb.right, m * cfg.typing_kb_y))
    end
    target = add(add(add(target, mul(kb.right, o[1])), mul(kb.back, o[2])), mul(kb.up, o[3]))
    -- hand location so the index fingertip lands on the target
    local sc = V(h.mesh:K2_GetComponentScale())
    local tip = st.tip[side] or { 17, 0, 0 }
    local ax = { V(kml:GetForwardVector(rot)), V(kml:GetRightVector(rot)), V(kml:GetUpVector(rot)) }
    local loc = target
    for i = 1, 3 do loc = sub(loc, mul(ax[i], tip[i] * sc[i])) end
    -- frame world = inverse(mesh relative) * desired mesh world
    local want = kml:MakeTransform(uvec(loc[1], loc[2], loc[3]), rot, uvec(sc[1], sc[2], sc[3]))
    local fw = kml:ComposeTransforms(kml:InvertTransform(h.mesh:GetRelativeTransform()), want)
    h.frame:K2_SetWorldTransform(fw, false, hit, false)
end

local function start(pawn)
    st.hands = {}
    for side = 0, 1 do
        local c = hand_comp(pawn, side)
        if c == nil then log("hand " .. side .. " (" .. tostring(st.names[side]) .. ") not found; typing hands skipped"); return false end
        local f = c:GetAttachParent()
        if f == nil then log("hand " .. side .. " has no frame; skipped"); return false end
        st.hands[side] = { mesh = c, frame = f, saved = f:GetRelativeTransform() }
    end
    local view = V(pawn.Camera:K2_GetComponentLocation())
    pcall(function() st.cam_yaw = pawn.Camera:K2_GetComponentRotation().Yaw end)
    local kb, why = find_keyboard(pawn, view)
    if kb == nil then
        st.kb = nil
        local ok, f = pcall(view_frame)
        if ok and f ~= nil then
            log("typing on: " .. why .. "; hands placed relative to the headset (typing_desk_fwd/down/side)")
            return true
        end
        log("no keyboard (" .. why .. ") and no headset pose: " .. tostring(f)); st.hands = {}; return false
    end
    st.kb = kb
    if kb.layout then
        local ok, f = pcall(layout_frame, kb)
        if not ok then log("keyboard frame failed: " .. tostring(f)); st.hands = {}; return false end
        log("typing on: " .. why .. " (key positions measured from the game mesh; menu page " .. (KB_ID[kb.layout] or "other") .. ")")
        return true
    end
    local ok, f = pcall(keyboard_frame, kb.comp, view)
    if ok then
        log(string.format("typing on: %s, keyboard %s %.1f x %.1f x %.1f cm, key area %.1f x %.1f cm (key %.2f x %.2f cm)",
            why, kb.comp.StaticMesh:get_fname():to_string(), f.L, f.Dfull, f.H, f.W, f.D, f.W / cfg.typing_cols, f.D / cfg.typing_rows))
    else log("keyboard frame failed: " .. tostring(f)); st.hands = {}; return false end
    return true
end

local function stop()
    local hit = struct("ScriptStruct /Script/Engine.HitResult")
    for side = 0, 1 do
        local h = st.hands and st.hands[side]
        if h ~= nil and UEVR_UObjectHook.exists(h.frame) then pcall(function() h.frame:K2_SetRelativeTransform(h.saved, false, hit, false) end) end
    end
    st.hands = {}; st.kb = nil
    log("typing off: hands back on the controllers")
end

uevr.sdk.callbacks.on_post_engine_tick(perf_wrap("post tick", function(engine, delta)
    st.clock = st.clock + delta * 1000
    if not st.want and not st.on then return end
    local ok, err = pcall(function()
        if not lib() then return end
        local pawn = api:get_local_pawn(0)
        if st.want and not st.on and cfg.typing_on ~= 0 then
            if pawn ~= nil and start(pawn) then st.on = true else st.want = false end
            return
        end
        if st.on and (not st.want or cfg.typing_on == 0) then st.on = false; stop(); return end
        if not st.on then return end
        if (st.kb ~= nil and not UEVR_UObjectHook.exists(st.kb.comp)) or not UEVR_UObjectHook.exists(st.hands[0].frame) or not UEVR_UObjectHook.exists(st.hands[1].frame) then
            st.on = false; st.want = false; stop(); return
        end
        local kb = nil
        if st.kb == nil then kb = view_frame()
        elseif st.kb.layout then kb = layout_frame(st.kb)
        else kb = keyboard_frame(st.kb.comp, V(pawn.Camera:K2_GetComponentLocation())) end
        if kb == nil then return end
        st.hit = st.hit or struct("ScriptStruct /Script/Engine.HitResult")   -- reused out-param
        local hit = st.hit
        local k = math.min(1, delta * cfg.typing_slide)
        for side = 0, 1 do
            if st.clock - st.last_key[side] > cfg.typing_return_ms then st.press[side] = st.rest[side] and REST[st.rest[side]] or nil end
            local o, g = st.off[side], slide_goal(side, kb)
            for i = 1, 3 do o[i] = o[i] + (g[i] - o[i]) * k end
            place(side, kb, hit)
        end
    end)
    if not ok then
        st.fails = st.fails + 1
        if st.fails <= 5 then log("tick error " .. tostring(err)) end
        if st.on then st.on = false; st.want = false; pcall(stop) end
    end
end))

log("loaded (waits for votv_controls.dll typing events)")
