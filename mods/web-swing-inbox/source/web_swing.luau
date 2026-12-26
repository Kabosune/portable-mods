-- Spider-Man's Web Shooters (Fortnite WID_WestSausage_Parallel) for GTA VI. Generated file, edit the template in gta6\web.
-- F8 (controller: LB + D-pad right) = put the web shooters on / off.
-- Hold left mouse / RT while looking at anything solid = web, let go = release. Steer with W/A/S/D or the left stick.
-- Keep holding = one swing, then he hangs there (the stick sways him). A quick tap = a pull upwards, to gain height.
-- F9 = Fortnite's swing camera on / off. Space / A while skidding = jump off.
-- All numbers below are Fortnite's own (cm -> m): ParallelGameplayGameData, GrappleParentGameData, AthenaGameData, B_Weapon_GrappleParent.

local DICTS = {
    { dict = "ambient@scenarios@stand@dance@rock@max@male_a@average@react_look@active_look", clips = { a1 = "active_look_front", a2 = "active_look_left", a3 = "active_look_backright", a4 = "active_look_right", a5 = "active_look_backleft" }, ms = { a1 = 4200, a2 = 4200, a3 = 4200, a4 = 4200, a5 = 4200 } },
    { dict = "ambient@scenarios@stand@dance@rock@sexy@high@male_a@average@react_look@active_look", clips = { a1l = "active_look_backleft", a2l = "active_look_front", a3l = "active_look_left", a4l = "active_look_backright", a5l = "active_look_right" }, ms = { a1l = 4200, a2l = 4200, a3l = 4200, a4l = 4200, a5l = 4200 } },
    { dict = "ambient@scenarios@stand@dance@latin@sexy@high@male_a@average@react_look@active_look", clips = { a1r = "active_look_backright", a2r = "active_look_right", a3r = "active_look_backleft", a4r = "active_look_front", a5r = "active_look_left" }, ms = { a1r = 4200, a2r = 4200, a3r = 4200, a4r = 4200, a5r = 4200 } },
    { dict = "ambient@scenarios@stand@dance@hiphop@sexy@med@female_a@average@react_look@active_look", clips = { b1 = "active_look_backleft", b2 = "active_look_front", b3 = "active_look_left", b4 = "active_look_backright", b5 = "active_look_right" }, ms = { b1 = 3700, b2 = 3700, b3 = 3700, b4 = 3700, b5 = 3700 } },
    { dict = "ambient@scenarios@stand@dance@techno@low@female_a@average@react_look@active_look", clips = { b1l = "active_look_backleft", b2l = "active_look_front", b3l = "active_look_left", b4l = "active_look_backright", b5l = "active_look_right" }, ms = { b1l = 3700, b2l = 3700, b3l = 3700, b4l = 3700, b5l = 3700 } },
    { dict = "ambient@scenarios@stand@dance@latin@sexy@cellphone@low@female_a@average@react_look@active_look", clips = { b1r = "active_look_backleft", b2r = "active_look_front", b3r = "active_look_left", b4r = "active_look_backright", b5r = "active_look_right" }, ms = { b1r = 3700, b2r = 3700, b3r = 3700, b4r = 3700, b5r = 3700 } },
    { dict = "ambient@scenarios@stand@dance@techno@sexy@med@female_a@average@react_look@active_look", clips = { r45 = "active_look_backleft", r45b = "active_look_front", r45c = "active_look_left", r90 = "active_look_backright", r90b = "active_look_right" }, ms = { r45 = 2233, r45b = 2500, r45c = 2500, r90 = 1667, r90b = 1733 } },
    { dict = "ambient@scenarios@stand@dance@techno@handsinair@low@female_a@average@trans", clips = { fallinto = "female_a_low_trans_female_a_max", fallloop = "a_trans_musicreaction_short_a", freefall = "a_trans_djreaction_a", wall = "a_trans_cheer_a", castskid = "female_a_low_trans_female_a_med" }, ms = { fallinto = 2200, fallloop = 1633, freefall = 1900, wall = 1633, castskid = 933 } },
    { dict = "ambient@scenarios@stand@dance@rock@drink@med@female_a@average@react_look@active_look", clips = { up1 = "active_look_front", down1 = "active_look_left", up2 = "active_look_backright", down2 = "active_look_right", equip = "active_look_backleft" }, ms = { up1 = 700, down1 = 700, up2 = 700, down2 = 700, equip = 1267 } },
    { dict = "ambient@scenarios@stand@dance@hiphop@smoke@male_a@average@trans", clips = { r0 = "a_trans_musicreaction_long_a", rm45 = "a_trans_musicreaction_short_a", rm90 = "a_trans_djreaction_a", rground = "a_trans_cheer_a" }, ms = { r0 = 1433, rm45 = 2300, rm90 = 2433, rground = 867 } },
    { dict = "ambient@scenarios@stand@dance@rock@sexy@low@male_a@average@react_look@active_look", clips = { gl1 = "active_look_backleft", gl2 = "active_look_front", gl3 = "active_look_left", gl4 = "active_look_backright" }, ms = { gl1 = 1000, gl2 = 1000, gl3 = 1000, gl4 = 1000 } },
    { dict = "ambient@scenarios@stand@dance@techno@handsinair@max@female_a@average@react_look@active_look", clips = { gr1 = "active_look_backleft", gr2 = "active_look_front", gr3 = "active_look_left", gr4 = "active_look_backright" }, ms = { gr1 = 1000, gr2 = 1000, gr3 = 1000, gr4 = 1000 } },
    { dict = "ambient@scenarios@stand@dance@hiphop@sexy@low@female_a@average@trans", clips = { m_fast = "low_trans_high", m_left = "low_trans_med", m_right = "low_trans_max" }, ms = { m_fast = 1667, m_left = 1667, m_right = 1667 } },
    { dict = "ambient@scenarios@stand@dance@latin@sexy@drink@low@female_a@average@react_look@active_look", clips = { m_back = "active_look_front", m_leftt = "active_look_left", m_rightt = "active_look_backright" }, ms = { m_back = 1667, m_leftt = 1667, m_rightt = 1667 } },
    { dict = "ambient@scenarios@stand@dance@latin@low@male_a@average@idles@idle_med", clips = { f_fast = "idle_f", f_left = "idle_e", f_right = "idle_d" }, ms = { f_fast = 1667, f_left = 1667, f_right = 1667 } },
    { dict = "ambient@scenarios@stand@dance@latin@sexy@drink@low@female_a@average@idles@idle_med", clips = { f_back = "idle_f", f_leftt = "idle_e", f_rightt = "idle_d" }, ms = { f_back = 1667, f_leftt = 1667, f_rightt = 1667 } },
    { dict = "ambient@scenarios@stand@dance@hiphop@low@female_a@average@stand_enter", clips = { low = "enter_back_lf", hang = "enter_back_rf" }, ms = { low = 4200, hang = 8333 } },
    { dict = "ambient@scenarios@stand@dance@techno@handsinair@max@male_a@average@trans", clips = { g90 = "a_trans_cheer_a", g45b = "max_trans_low", g45c = "max_trans_high", g45l = "max_trans_med", g45r = "a_trans_musicreaction_long_a" }, ms = { g90 = 2267, g45b = 3000, g45c = 2633, g45l = 1400, g45r = 1100 } },
    { dict = "ambient@scenarios@stand@dance@rock@drink@med@male_a@average@react_look@active_look", clips = { g0 = "active_look_front", g0a = "active_look_left", g0b = "active_look_backright", gm45 = "active_look_right" }, ms = { g0 = 1533, g0a = 1833, g0b = 2267, gm45 = 2300 } }
}

local F = {
    reel = 24.5, reelLen = 40, gravity = 18, downExtra = 0.5, hMax = 21, inputMul = 2.5, inputMulAir = 1.0, inputFull = 12, inputMin = 0.1,
    noInputFriction = 1.0, attachSpeed = 5, jumpLen = 60, jumpMax = 15, jumpFirst = 6, jumpGround = 2,
    range = 48, range1 = 35, r1 = 3, r2 = 6, rangeHigh = 1.8, camOffset = 0.5, walkable = 0.7,
    maxWeb = 80, near = 4, nearAim = 6, slow = 4, slowTick = 0.2, slowTicks = 2, slowDots = { 0.75, 0.9, 0.9 },
    carReel = 16, carMax = 16, carFriction = 0.2, -- ReelingSpeedGroundedAttachedVehicle, MaxHorizontalSpeedGroundedAttachedVehicle, AttachedGroundedSwingingFriction
    again = 0.2, skidEnd = 6.4, skidFriction = 2.0, hitUp = 0.6, hitKeep = 5,
    rotMax = 6, rotRamp = 0.75, rotAir = 2, skidJump = 5, lowPose = 0.7, lowEnter = 1.5, lowLeave = 5, rollSide = 22,
}
-- Estimates (Fortnite's movement component is native code): m/s2 of steering (behind a car, skidding) / in the air / of the stick on the web: forward, back, to the sides,
-- the speed up to which forward adds any, and how much faster than Fortnite's 21 m/s that may go,
-- feet above the road at the bottom of the arc, shortest web, swing point this far out from the wall, degrees after which the web lets go,
-- how much of the sideways distance to the web is taken out of the swing (the web is drawn to where it really sticks),
-- web length behind a car, how hard a car can pull (m/s2), how much faster than the car he may go while catching up,
-- how hard the web can pull on a swing (m/s2), how fast it takes up slack (m/s),
-- how fast it goes on pulling him up towards the swing point after that (m/s),
-- how fast the swinging dies down when he stays on the web, without / with the stick (1/s), a tap is shorter than this (s) and throws him up this fast (m/s),
-- how far out (degrees) holding forward carries him in a circle around the thing he hangs from,
-- share of the swing's speed that goes on forward when he lets go,
-- time from one shot to the next (s), so that taps in a row give no endless height
local TUNE = { accel = 8, air = 22, swing = 22, swingBack = 22, swingSide = 30, swingTop = 30, faster = 6, clear = 2.2, short = 5, out = 2, over = 100, side = 0.65, sideMax = 14, tow = 7.5, towPull = 70, towOver = 6, pull = 110, slack = 5, climb = 1.5, calm = 1.5, calmStick = 0.25, ring = 60, tap = 0.3, lift = 13, keep = 0.85, wait = 1.5 }
-- WestSausage_Curve: reel force by web length / 40 m
local CURVE = { { 0, 0.75 }, { 0.1, 0.75 }, { 0.4, 0.7375 }, { 1.0, 0.8125 }, { 2.5, 0.842 } }

local function log(s) vise.log("webswing: " .. s) end
local failed = {}
local function call(name, sig, ...)
    local r = table.pack(pcall(vise.native.call, name, sig, ...))
    if not r[1] then
        if not failed[name] then failed[name] = true; log(name .. " failed: " .. tostring(r[2])) end
        return nil
    end
    return table.unpack(r, 2, r.n)
end
local function playerPed() return call("PLAYER::PLAYER_PED_ID", "->h") end
local function now() return vise.time.clock() end

-- ---- vectors ----
local function dot(a, b) return a[1] * b[1] + a[2] * b[2] + a[3] * b[3] end
local function len(a) return math.sqrt(dot(a, a)) end
local function add(a, b, k) k = k or 1; return { a[1] + b[1] * k, a[2] + b[2] * k, a[3] + b[3] * k } end
local function mul(a, k) return { a[1] * k, a[2] * k, a[3] * k } end
local function unit(a, d) local l = len(a); if l < 1e-5 then return d or { 0, 0, 1 } end return mul(a, 1 / l) end
local function cross(a, b) return { a[2] * b[3] - a[3] * b[2], a[3] * b[1] - a[1] * b[3], a[1] * b[2] - a[2] * b[1] } end
local function flat(a) return { a[1], a[2], 0 } end
local function clamp01(x) return math.clamp(x, 0, 1) end

-- ---- ray ----
-- flags as GTA V: 1 world, 2 vehicles, 16 objects, 256 trees
local SOLID, TARGET = 1 + 2 + 16, 1 + 2 + 16 + 256
local rayLogged = false
local bHit, bPos, bNor, bEnt = buffer.create(8), buffer.create(16), buffer.create(16), buffer.create(16)
-- skip (as GTA V): 1 glass, 2 see-through surfaces (gratings of radio towers, fences), 4 things without collision. Skipping 2 let him fall through metal floors.
local function ray(a, b, flags, skip)
    local id = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32", a[1], a[2], a[3], b[1], b[2], b[3], flags, playerPed(), skip or 4)
    if not id then return nil end
    buffer.fill(bHit, 0, 0); buffer.fill(bEnt, 0, 0)
    local st = call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,i32->i32", id, bHit, bPos, bNor, bEnt, 0)
    local hit = buffer.readu8(bHit, 0) ~= 0
    if not rayLogged and hit then
        rayLogged = true
        log(string.format("first ray: id %s, state %s, hit at %.1f %.1f %.1f, normal %.2f %.2f %.2f", tostring(id), tostring(st),
            buffer.readf32(bPos, 0), buffer.readf32(bPos, 4), buffer.readf32(bPos, 8), buffer.readf32(bNor, 0), buffer.readf32(bNor, 4), buffer.readf32(bNor, 8)))
    end
    if not hit then return nil end
    local p = { buffer.readf32(bPos, 0), buffer.readf32(bPos, 4), buffer.readf32(bPos, 8) }
    local n = { buffer.readf32(bNor, 0), buffer.readf32(bNor, 4), buffer.readf32(bNor, 8) }
    return p, n, len(add(p, a, -1)), buffer.readstring(bEnt, 0, 16)
end
local NOBODY = string.rep("\0", 16)
local told = {}
local function vehicle(e) -- the vehicle a ray hit, nil for everything else
    if not e or e == NOBODY then return nil end
    local there = call("ENTITY::DOES_ENTITY_EXIST", "h->b", e); local car = there and call("ENTITY::IS_ENTITY_A_VEHICLE", "h->b", e)
    local key = tostring(there) .. tostring(car)
    if not told[key] then told[key] = true; log("ray hit entity " .. string.gsub(e, ".", function(c) return string.format("%02x", string.byte(c)) end) .. ": exists " .. tostring(there) .. ", vehicle " .. tostring(car)) end
    return car and e or nil
end
-- ---- camera ----
local Cam = { wanted = true, w = 0, v = { 0, 0, 0 }, fov = nil, boost = nil } -- CameraModifier_GrappleParent
local function basis(rx, rz)
    local f = { -math.sin(rz) * math.cos(rx), math.cos(rz) * math.cos(rx), math.sin(rx) }
    local r = { math.cos(rz), math.sin(rz), 0 }
    return f, r, cross(r, f)
end
local CAM_GAME = { "CAMERA::GET_GAMEPLAY_CAM_ROT", "CAMERA::GET_GAMEPLAY_CAM_COORD", "CAMERA::GET_GAMEPLAY_CAM_FOV" }
local CAM_FINAL = { "CAMERA::GET_FINAL_RENDERED_CAM_ROT", "CAMERA::GET_FINAL_RENDERED_CAM_COORD", "CAMERA::GET_FINAL_RENDERED_CAM_FOV" }
local function camera()
    local on = Cam.id ~= nil; local N = on and CAM_GAME or CAM_FINAL
    local ok, rx, ry, rz = pcall(vise.native.call, N[1], "i32->v3", 2)
    if not ok or type(rx) ~= "number" or type(rz) ~= "number" then return nil end
    local x, y, z = call(N[2], "->v3")
    if not x then return nil end
    local f, r, u = basis(rx, rz); local fov = call(N[3], "->f32") or 50
    return { p = on and Cam.p or { x, y, z }, base = { x, y, z }, f = f, r = r, u = u, rot = { rx, ry, rz }, yaw = rz, fov = on and Cam.fov or fov, baseFov = fov }
end

-- ---- state ----
local W = { on = false, mode = "off", v = { 0, 0, 0 }, p = { 0, 0, 0 }, lastDetach = -9, hand = 0 }
local HUD = { web = nil, aim = nil }

-- ---- sounds: always at the listener, the loops get their volume by distance ----
local LOUD = 0.35 -- of all web shooter sounds, 1 = as Fortnite's files are
local FIRE = 0.12 -- of the shot on top of that: Fortnite's is far louder than everything else
local heard = {}
local function sound(files, vol) -- one of them, none of the last few again, never quite as loud
    local old = heard[files] or {}; heard[files] = old; local free = {}
    for i = 1, #files do if not table.find(old, i) then free[#free + 1] = i end end
    local i = free[math.random(#free)]; old[#old + 1] = i
    if #old > #files // 2 then table.remove(old, 1) end
    vise.audio.play_at("webswing/" .. files[i] .. ".wav", 0, 0, 0, { volume = (vol or 1) * LOUD * (0.85 + 0.3 * math.random()), near = 1000, far = 2000 })
end
local S = {
    fire = { "Fire_01", "Fire_02", "Fire_03", "Fire_04", "Fire_05", "Fire_06" }, start = { "Swing_Start_01", "Swing_Start_02", "Swing_Start_03" },
    cannot = { "CannotFire_01", "CannotFire_02", "CannotFire_03", "CannotFire_04" }, equip = { "Equip_01", "Equip_02" }, land = { "Land_01", "Land_02" },
    hit = { "Collision_Object_Soft_01", "Collision_Object_Soft_02", "Collision_Object_Soft_03", "Collision_Object_Soft_04" },
}
for i = 1, 6 do for _, v in { "_low", "_high" } do S.fire[#S.fire + 1] = "Fire_0" .. i .. v end end -- the same shots a little deeper and a little higher
local loops = {}
local function loopSound(key, file, vol)
    vol = math.min(vol, 1); local l = loops[key]
    if vol <= 0.02 then
        if l then vise.audio.stop(l); loops[key] = nil end
        return
    end
    if not l or not vise.audio.playing(l) then
        l = vise.audio.play_at("webswing/" .. file .. ".wav", 0, 100 * (1 - vol), 0, { volume = LOUD, near = 0.1, far = 100 }); loops[key] = l
    end
    if l then vise.audio.move(l, 0, 100 * (1 - vol), 0) end
end
-- WestSausage_InAir_Swing_Loop_Cue: every layer by speed (0..20 m/s), web angle (20..75 degrees from straight up), web length (10..50 m)
local function swingSound(speed, angle, length, attached, skidding)
    local s, a, l = math.clamp(speed / 20, 0, 1), math.clamp((angle - 20) / 55, 0, 1), math.clamp((length - 10) / 40, 0, 1)
    local mix = function(x, y, k) return x + (y - x) * k end
    local m = 0.5 * mix(0.1, 1, s); local on = attached and 1 or 0
    loopSound("vertical", "VerticalAngle_Whoosh_Loop", m * on * mix(1, 0.7, l) * mix(1, 0.5, a) * (1 - a))
    loopSound("horizontal", "HorizontalAngle_Whoosh_Loop", m * on * mix(1, 0.7, l) * mix(1, 0.5, a) * a)
    loopSound("rope", "Rope_Stress_Loop_01", m * on * 2 * mix(0.75, 1.5, l) * mix(1, 0.5, a))
    loopSound("speed", "SwingSpeed_Whoosh_Loop", m * (attached and 1.5 * mix(0.5, 1, a) or 0.8) * mix(0.2, 1, s))
    loopSound("lowest", "LowestPoint_Whoosh_Loop", m * on * mix(1, 0.5, a) * mix(0.01, 1, math.clamp((s - 0.7) / 0.3, 0, 1)))
    local k = skidding and s * 0.55 or 0
    loopSound("skid1", "Sliding_Dirt_Layer01_01", k); loopSound("skid2", "Sliding_Dirt_Layer02_01", k); loopSound("skid3", "Sliding_Dirt_Debris_01", k)
end
local function quiet() for k in pairs(table.clone(loops)) do loopSound(k, "", 0) end end

-- ---- animation ----
local H = 8 -- see emote_wheel: the game reads the block at pointer + 8
local CLIP = {} -- clip id -> dict hash, clip hash, ms
for _, d in ipairs(DICTS) do
    for id, c in pairs(d.clips) do CLIP[id] = { dict = vise.joaat(d.dict), clip = vise.joaat(c), ms = d.ms[id], id = id } end
end
local A = { id = nil, t0 = 0, loop = false }
local function dictsReady()
    local all = true
    for _, d in ipairs(DICTS) do
        local h = vise.joaat(d.dict)
        if not call("STREAMING::HAS_ANIM_DICT_LOADED", "u32->b", h) then all = false; call("STREAMING::REQUEST_ANIM_DICT", "u32->", h) end
    end
    return all
end
local function play(id, blend, loop, phase)
    local c = CLIP[id]
    if not c or A.id == id then return end
    local b = buffer.create(0x98)
    buffer.writeu32(b, H, c.dict); buffer.writeu32(b, H + 4, c.clip)
    buffer.writef32(b, H + 8, phase or 0); buffer.writef32(b, H + 0xC, 1); buffer.writef32(b, H + 0x10, 1); buffer.writef32(b, H + 0x18, blend); buffer.writef32(b, H + 0x1C, 0.25)
    buffer.writei32(b, H + 0x20, -1); buffer.writeu32(b, H + 0x30, loop and 1 or 2); buffer.writef32(b, H + 0x48, -1)
    call("TASK::PLAY_ENTITY_SCRIPTED_ANIM", "h,sbuf->", W.ped, b)
    A.id = id; A.c = c; A.t0 = now(); A.loop = loop; A.phase = phase
end
local function animAge() return now() - A.t0 end
local function animDone(early) return not A.c or (not A.loop and animAge() * 1000 >= A.c.ms - (early or 0)) end
local function stopAnim(blend)
    if A.c then call("TASK::STOP_ANIM_TASK", "h,u32,u32,f32->", W.ped, A.c.dict, A.c.clip, blend or 0.25) end
    A.id = nil; A.c = nil
end

-- ---- the carrier: a hidden object the player hangs on while the web moves them ----
local CARRIER = "prop_am_orn_clown_01b"
local car = { phase = "wait", t = now() }
local function carrierTick()
    if car.phase == "ready" then
        if not call("ENTITY::DOES_ENTITY_EXIST", "h->b", car.h) then car.h = nil; car.phase = "wait"; car.t = now() - 3; log("carrier is gone, making a new one") end
        return
    end
    local hash = vise.mm3_64(CARRIER)
    if car.phase == "wait" and now() - car.t > 4 then car.phase = "load"; car.t = now()
    elseif car.phase == "load" then
        if call("STREAMING::HAS_MODEL_LOADED", "u64->b", hash) then
            local x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", W.ped, true)
            car.p = { x, y, z - 7 }; car.phase = "find"; car.t = now()
            call("VISE::_CREATE_OBJECT", "u64,v3,b->i32", hash, x, y, z - 7, false)
        else
            call("STREAMING::REQUEST_MODEL", "u64,i32->", hash, 0)
            if now() - car.t > 45 then car.phase = "wait"; car.t = now(); log("carrier model is slow to load, still trying") end
        end
    elseif car.phase == "find" then
        local o = call("OBJECT::GET_CLOSEST_OBJECT_OF_TYPE", "v3,f32,u64,b,b,b->h", car.p[1], car.p[2], car.p[3], 0.9, hash, false, false, true)
        if o and call("ENTITY::DOES_ENTITY_EXIST", "h->b", o) then
            call("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", o, true, true)
            call("ENTITY::SET_ENTITY_VISIBLE", "h,b->", o, false)
            call("ENTITY::SET_ENTITY_COLLISION", "h,b,b,b->", o, false, false, false)
            call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", o, true)
            car.h = o; car.phase = "ready"; log("carrier ready")
        elseif now() - car.t > 5 then car.phase = "wait"; car.t = now(); log("carrier was not created, trying again") end
    end
end

-- ---- the webs themselves: real objects in the world. Five strands of 2.5 .. 40 m; two of one length, one from each end, cover every distance in between ----
local STRAND = {
    { len = 2.5, name = "prop_am_excon_ivory_pipe_01a", axis = "z", from = 0 },
    { len = 5.0, name = "prop_am_ped_bracelet_mr1_001_01a", axis = "z", from = 0 },
    { len = 10.0, name = "prop_am_collect_mask_smgrb_01a", axis = "z", from = 0 },
    { len = 20.0, name = "prop_am_collect_mask_tactical_03a", axis = "z", from = 0 },
    { len = 40.0, name = "prop_am_collect_mask_tactical_01a", axis = "z", from = 0 }
}
local FAN = { len = 0.78, name = "prop_am_cs_coke_line_01a", axis = "z", from = 0 } -- the threads that hold on to the wall
local obj = { phase = "wait", t = now(), strand = {}, fan = {}, all = {} }
local function objAgain(why) -- a busy disk or a loaded save is no reason to give up: everything once more, a few times
    obj.tries = (obj.tries or 0) + 1
    for _, o in ipairs(obj.all) do
        if o.h and call("ENTITY::DOES_ENTITY_EXIST", "h->b", o.h) then local b = buffer.create(16); buffer.writestring(b, 0, o.h, 16); call("ENTITY::DELETE_ENTITY", "buf->", b) end
    end
    obj.strand = {}; obj.fan = {}; obj.all = {}; obj.t = now() - 8; obj.phase = obj.tries < 6 and "wait" or "failed"
    log("web pieces: " .. why .. (obj.phase == "wait" and ", trying again" or ", drawing the webs on the screen instead"))
end
local function objTick()
    if obj.phase == "ready" and not W.held and now() - (obj.look or 0) > 2 then
        obj.look = now()
        for _, o in ipairs(obj.all) do if not call("ENTITY::DOES_ENTITY_EXIST", "h->b", o.h) then W.fans = nil; W.loose = nil; obj.tries = 0; objAgain("gone"); break end end
    end
    if obj.phase == "ready" or obj.phase == "failed" then return end
    if obj.phase == "wait" then
        if car.phase ~= "ready" or now() - obj.t < 14 then return end -- after the emote wheel has made its props (VISE follows 32 new objects at a time)
        for i, m in ipairs(STRAND) do for k = 1, 4 do obj.all[#obj.all + 1] = { m = m, hash = vise.mm3_64(m.name), strand = i, k = k } end end
        for k = 1, FAN and 3 or 0 do obj.all[#obj.all + 1] = { m = FAN, hash = vise.mm3_64(FAN.name), k = k } end
        obj.phase = #obj.all > 0 and "load" or "failed"; obj.t = now()
    elseif obj.phase == "load" then
        local all = true
        for _, o in ipairs(obj.all) do
            if not o.loaded then
                o.loaded = call("STREAMING::HAS_MODEL_LOADED", "u64->b", o.hash)
                if not o.loaded then all = false; if now() - (o.asked or -9) > 0.5 then o.asked = now(); call("STREAMING::REQUEST_MODEL", "u64,i32->", o.hash, 0) end end
            end
        end
        if all and not W.held then -- all in one go: the game stands still for a moment for this, once
            local x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", W.ped, true)
            for i, o in ipairs(obj.all) do o.p = { x + (i % 5) * 2.5 - 5, y + (i // 5) * 2.5 - 5, z - 9 }; call("VISE::_CREATE_OBJECT", "u64,v3,b->i32", o.hash, o.p[1], o.p[2], o.p[3], false) end
            obj.phase = "find"; obj.t = now()
        elseif now() - obj.t > 60 then objAgain("models did not load") end
    elseif obj.phase == "find" then
        local n = 0
        for _, o in ipairs(obj.all) do
            if not o.h then
                local h = call("OBJECT::GET_CLOSEST_OBJECT_OF_TYPE", "v3,f32,u64,b,b,b->h", o.p[1], o.p[2], o.p[3], 1.1, o.hash, false, false, true)
                if h and h ~= NOBODY and call("ENTITY::DOES_ENTITY_EXIST", "h->b", h) then
                    call("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", "h,b,b->", h, true, true); call("ENTITY::SET_ENTITY_VISIBLE", "h,b->", h, false)
                    call("ENTITY::SET_ENTITY_COLLISION", "h,b,b,b->", h, false, false, false); call("ENTITY::FREEZE_ENTITY_POSITION", "h,b->", h, true); o.h = h
                end
            end
            if o.h then n += 1 end
        end
        if n == #obj.all then
            for _, o in ipairs(obj.all) do if o.strand then obj.strand[o.strand] = obj.strand[o.strand] or {}; obj.strand[o.strand][o.k] = o else obj.fan[o.k] = o end end
            obj.phase = "ready"; log(string.format("%d web pieces ready", n))
        elseif now() - obj.t > 6 then objAgain(string.format("only %d of %d found", n, #obj.all)) end
    end
end

-- rotation of a basis (right, forward, up) as the game's order 2 angles: R = Rz * Rx * Ry
local function euler(r, f, u) return math.asin(math.clamp(f[3], -1, 1)), math.atan2(-r[3], u[3]), math.atan2(-f[1], f[2]) end
local function place()
    local f = add(W.fwd, W.up, -dot(W.fwd, W.up)); f = unit(f, { 0, 1, 0 })
    if W.carried then
        call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", car.h, W.p[1], W.p[2], W.p[3], false, false, true, -1.0)
        local x, y, z = euler(cross(f, W.up), f, W.up)
        call("ENTITY::SET_ENTITY_ROTATION", "h,v3,i32,b->", car.h, x, y, z, 2, false)
    else
        call("ENTITY::SET_ENTITY_VELOCITY", "h,v3->", W.ped, W.v[1], W.v[2], W.v[3])
        call("ENTITY::SET_ENTITY_HEADING", "h,f32->", W.ped, math.atan2(-f[1], f[2]))
    end
end
-- SET_ENTITY_COORDS_NO_OFFSET: the 2nd flag makes room for the entity = DELETES every vehicle and ped inside its box. Always false here.
local function putObj(o, p, d) -- piece o starts at p and runs along d
    local side = unit(cross(d, math.abs(d[3]) > 0.95 and { 1, 0, 0 } or { 0, 0, 1 })); local up = cross(side, d) -- side x up = -d .. a right-handed set whatever axis the piece was made along
    local x, y, z
    if o.m.axis == "x" then x, y, z = euler(d, cross(side, d), side) elseif o.m.axis == "y" then x, y, z = euler(side, d, cross(side, d)) else x, y, z = euler(side, cross(d, side), d) end
    local q = add(p, d, -(o.m.from or 0))
    call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", o.h, q[1], q[2], q[3], false, false, true, -1.0)
    call("ENTITY::SET_ENTITY_ROTATION", "h,v3,i32,b->", o.h, x, y, z, 2, false)
    o.used = true
    if not o.on then o.on = true; call("ENTITY::SET_ENTITY_VISIBLE", "h,b->", o.h, true) end
end
local function strandObj(slot, a, b) -- a strand from a to b out of two pieces
    local to = add(b, a, -1); local L = len(to); if L < 0.4 then return end
    local i = 1; for k, m in ipairs(STRAND) do if m.len <= L + 0.02 then i = k end end
    local d = mul(to, 1 / L); local set = obj.strand[i]
    putObj(set[slot * 2 + 1], a, d)
    if L > STRAND[i].len then putObj(set[slot * 2 + 2], b, mul(d, -1)) end
end
local function hideUnused()
    for _, o in ipairs(obj.all) do
        if o.on and not o.used then o.on = false; call("ENTITY::SET_ENTITY_VISIBLE", "h,b->", o.h, false); call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", o.h, W.pos[1], W.pos[2], W.pos[3] - 9, false, false, true, -1.0) end
        o.used = false
    end
end

-- ---- the game's own particles ----
local fxTold = {}
local function fx(name, p, up, scale, shade)
    local pack = vise.joaat("ent_core")
    if not fxTold.pack then fxTold.pack = true; call("STREAMING::REQUEST_NAMED_PTFX_ASSET", "u32->", pack) end
    call("GRAPHICS::USE_PARTICLE_FX_ASSET", "u32->", pack)
    if shade then call("GRAPHICS::SET_PARTICLE_FX_NON_LOOPED_COLOUR", "f32,f32,f32->", shade, shade, shade) end
    local side = unit(cross(up, math.abs(up[3]) > 0.95 and { 1, 0, 0 } or { 0, 0, 1 })); local x, y, z = euler(side, cross(up, side), up)
    local r = call("GRAPHICS::_TRIGGER_PARTICLE_FX_NON_LOOPED_AT_COORD", "u32,v3,v3,f32,b,b,b,b,i32->i32", vise.joaat(name), p[1], p[2], p[3], x, y, z, scale, false, false, false, true, 0)
    if not fxTold[name] then fxTold[name] = true; log("particles " .. name .. ": " .. tostring(r) .. ", pack loaded " .. tostring(call("STREAMING::HAS_NAMED_PTFX_ASSET_LOADED", "u32->b", pack))) end
end
local function invincible(on)
    call("PLAYER::SET_PLAYER_INVINCIBLE", "i32,b->", 0, on) -- 0 = the player. Never PLAYER_ID: in this game it returns the address of an object, not a number
    call("PED::SET_PED_CAN_RAGDOLL", "h,b,i32->", W.ped, not on, 2)
end
-- skydiving / hanging on a parachute: the game moves and animates the player itself (and hides whoever is taken off a parachute),
-- so that has to end before the web can have him
local function endDive()
    local st = call("PED::GET_PED_PARACHUTE_STATE", "h->i32", W.ped) or -1; local dive = call("PED::IS_PED_IN_PARACHUTE_FREE_FALL", "h->b", W.ped)
    if not dive and st < 1 then return false end
    call("TASK::CLEAR_PED_TASKS_IMMEDIATELY", "h,b,b->", W.ped, true, false)
    if call("ENTITY::IS_ENTITY_ATTACHED", "h->b", W.ped) and not W.held then call("ENTITY::DETACH_ENTITY", "h,b,b->", W.ped, true, true) end
    A.id = nil; W.show = now() + 2
    log(string.format("ended the %s (state %d)", dive and "skydive" or "parachute", st)); return true
end
local function showTick() -- never invisible on the web
    if W.held and W.show and now() < W.show and call("ENTITY::IS_ENTITY_VISIBLE", "h->b", W.ped) == false then call("ENTITY::SET_ENTITY_VISIBLE", "h,b->", W.ped, true); log("made visible again") end
end
local function take() -- the web has the player from here on
    if W.held then return end
    local x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", W.ped, true)
    local vx, vy, vz = call("ENTITY::GET_ENTITY_VELOCITY", "h,i32->v3", W.ped, -1)
    local h = call("ENTITY::GET_ENTITY_HEADING", "h->f32", W.ped) or 0
    endDive(); W.show = now() + 2; W.diveT = now()
    W.p = { x, y, z }; W.v = { vx or 0, vy or 0, vz or 0 }; W.fwd = { -math.sin(h), math.cos(h), 0 }; W.up = { 0, 0, 1 }
    W.held = true; W.rotT = 0; W.safe = nil; invincible(true)
    W.carried = car.phase == "ready"
    if W.carried then
        place()
        call("ENTITY::ATTACH_ENTITY_TO_ENTITY", "h,h,i32,v3,v3,b,b,b,b,i32->", W.ped, car.h, -1, 0, 0, 0, 0, 0, 0, false, false, false, false, 2)
    end
    log(string.format("flying (%s), speed %.1f", W.carried and "carried" or "by velocity", len(W.v)))
end
local function giveBack(why) -- back to the game
    if not W.held then return end
    W.held = false; W.web = nil; W.drag = false; W.mode = W.on and "ready" or "off"; quiet()
    if W.carried then
        call("ENTITY::DETACH_ENTITY", "h,b,b->", W.ped, true, true)
        call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", "h,v3,b,b,b,f32->", W.ped, W.p[1], W.p[2], W.p[3], false, false, true, -1.0)
        call("ENTITY::SET_ENTITY_ROTATION", "h,v3,i32,b->", W.ped, 0, 0, math.atan2(-W.fwd[1], W.fwd[2]), 2, false)
        call("ENTITY::SET_ENTITY_COLLISION", "h,b,b,b->", W.ped, true, true, false)
    end
    stopAnim(0.25)
    call("ENTITY::SET_ENTITY_VELOCITY", "h,v3->", W.ped, W.v[1], W.v[2], math.min(W.v[3], 0))
    W.safe = now() + 1.5 -- a moment without fall damage
    log("back on foot (" .. why .. string.format("), speed %.1f", len(W.v)))
end
local function safeTick()
    if W.safe and now() > W.safe then W.safe = nil; invincible(false) end
end

-- ---- aiming: a straight line first, then a 3 m and a 6 m wide sweep around it (as Fortnite's two sphere traces) ----
local function target(cam, high)
    local far = F.range * (1 + (F.rangeHigh - 1) * clamp01(high / 30))
    local me = W.held and W.p or W.pos
    local from = add(cam.p, cam.f, math.max(F.camOffset, dot(add(me, cam.p, -1), cam.f))) -- not behind the player
    local function ok(p, n, car) local l = len(add(p, me, -1)); return (car or n[3] < F.walkable) and l > (car and F.near or F.nearAim) and l < far end
    local p, n, d, e = ray(from, add(from, cam.f, far), TARGET); local c = p and vehicle(e)
    if p and ok(p, n, c) then return p, n, c end
    local stop = p and d or far
    for _, r in ipairs({ { F.r1, F.range1 }, { F.r2, F.range } }) do
        local best, bn, bd, bc = nil, nil, 1e9, nil
        for k = 0, 7 do
            local a = k * math.pi / 4
            local reach = math.min(r[2] * far / F.range, stop + r[1])
            local aim = unit(add(add(mul(cam.f, reach), cam.r, math.cos(a) * r[1]), cam.u, math.sin(a) * r[1])) -- full width at the end of the sweep
            local q, m, _, e = ray(from, add(from, aim, reach), TARGET); local c = q and vehicle(e)
            if q and ok(q, m, c) and dot(unit(add(q, me, -1)), cam.f) > 0 then
                local o = add(q, from, -1); local side = len(add(o, cam.f, -dot(o, cam.f)))
                if side < bd then best, bn, bd, bc = q, m, side, c end
            end
        end
        if best then return best, bn, bc end
    end
    return nil
end

-- ---- web on / off ----
local FEET = { { 0.22, 0.22 }, { -0.22, -0.22 }, { -0.22, 0.11 }, { 0.22, -0.11 }, { 0.11, -0.22 }, { -0.11, 0.22 }, { 0.11, 0 }, { -0.11, 0 } }
local function groundBelow(p) -- distance from the feet to what is under them, its normal
    local q, n = ray(p, add(p, { 0, 0, -70 }), SOLID)
    local g = q and p[3] - 1 - q[3] or 99; n = n or { 0, 0, 1 }
    if g > 0.15 and W.held and W.mode ~= "swing" and W.v[3] < 2 then -- nothing close under the middle: the feet are wider than that (beams, gaps in a grating, edges)
        for _, o in ipairs(FEET) do
            local a = { p[1] + o[1], p[2] + o[2], p[3] }
            local q2, n2 = ray(a, add(a, { 0, 0, -2.2 }), SOLID)
            if q2 and n2[3] > 0.5 and p[3] - 1 - q2[3] < g then g = p[3] - 1 - q2[3]; n = n2 end
        end
    end
    return g, n
end
local function towing() -- the web leads to a vehicle about level with him: dragged over the road instead of swinging
    local b = W.web; if not b or not b.car then return false end
    local to = add(b.p, W.p, -1); return to[3] < 5 or to[3] < 0.35 * len(to)
end
local function attach(p, n, vehicle)
    local t = now(); local swinging = W.mode == "air" or W.mode == "skid"
    take()
    W.web = { p = p, n = n, t = t, hand = W.hand }; W.hand = 1 - W.hand
    if vehicle then -- remember the spot on its body
        local x, y, z = call("ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS", "h,v3->v3", vehicle, p[1], p[2], p[3])
        if x and x * x + y * y + z * z < 900 then W.web.car = vehicle; W.web.off = { x, y, z }; W.web.va = { 0, 0, 0 }
        else log("no offset on that vehicle: " .. tostring(x) .. " " .. tostring(y) .. " " .. tostring(z)) end
    end
    local tow = towing(); W.web.tow = tow; if tow then W.web.hand = 0 end
    W.mode = "swing"; W.slow = 0; W.slowT = t; W.rotT = 0; W.castUntil = t + 0.45; W.k = nil
    sound(S.fire, FIRE); sound(S.start, 0.8)
    -- Fortnite's first jump: the longer and flatter the web, the higher
    local to = add(p, W.p, -1); local g = groundBelow(W.p); W.ground = g
    if not tow and (not swinging or g < 1) then
        local jump = clamp01((len(to) - to[3] - F.jumpGround * math.min(g, 10)) / F.jumpLen) * F.jumpMax
        if jump > W.v[3] then W.v[3] = swinging and jump or math.max(jump, F.jumpFirst) end
    end
    local o = flat(n); W.web.c = add(p, len(o) > 0.3 and unit(o) or { 0, 0, 0 }, TUNE.out)
    local run = len(flat(W.v)) > 6 and unit(flat(W.v)) or unit(flat(W.cam.f)); local beside = { run[2], -run[1], 0 }
    W.web.c = add(W.web.c, beside, -math.clamp(dot(add(W.web.c, W.p, -1), beside) * TUNE.side, -TUNE.sideMax, TUNE.sideMax))
    if W.web.car then W.web.c = p end
    W.web.r = len(add(W.web.c, W.p, -1)); W.floor = W.p[3] - 1 - math.min(g, 60)
    local d = unit(to); local s = dot(W.v, d)
    if s < F.attachSpeed and not tow then W.v = add(W.v, d, F.attachSpeed - math.max(s, 0)) end
    A.id = nil; W.low = g < 1
    if tow and g < 1 or swinging and g < 0.3 and len(flat(W.v)) > F.skidEnd then play("castskid", 0.2, false) else play((to[3] > 0 and "up" or "down") .. (W.web.hand + 1), 0.2, false) end
    Cam.boost = { t = t, long = 1.6, far = -1.8 }
    log(string.format("web: %.0f m away, %.0f m up, ground %.1f m below, speed %.1f%s", len(to), to[3], g, len(W.v), W.web.car and (tow and ", on a car" or ", on a vehicle above") or ""))
end

-- a wall right in front when letting go: Fortnite throws you up and over its edge (B_Weapon_GrappleParent.CheckIfShouldLaunch)
local function edgeLaunch(cam)
    local dir = unit(flat(W.v), unit(flat(cam.f)))
    local from = add(W.p, { 0, 0, 0.2 }); local p, n, d = ray(add(from, dir, -1), add(from, dir, 14), SOLID)
    if not p or -dot(unit(flat(n), dir), dir) < 0.6 then return nil end -- only a wall he flies at, not one he passes
    local best = p; local out = unit(flat(n), mul(dir, -1)); local seen = -9
    for k = 1, 2 do -- still wall one and two storeys higher?
        local a = add(add(p, out, 2.5), { 0, 0, k * 3.84 - p[3] % 3.84 }); local q = ray(a, add(a, out, -6), SOLID)
        if q then local e = unit(add(q, W.p, -1)); if e[3] > seen then seen = e[3]; best = q end end
    end
    local to = add(best, W.p, -1); to = { to[1], to[2], to[3] * 2.5 + 3 }
    if d < 1.5 then to = add(to, out, to[3] * 0.15 + 3) end
    return to
end
-- Tricks by the place on the arc: the web shooters' own + the Grapple Gloves' (g...). Dealt like a shuffled deck:
-- none comes back before the others of its place had their turn, and never the same one twice in a row.
local TRICKS = {
    top = { "r90", "r90b", "g90" }, high = { "r45b", "r45c", "g45b", "g45c", "g45l", "g45r" }, low = { "r45", "r45c", "g45l", "g45r" },
    mid = { "r0", "g0", "g0a", "g0b" }, back = { "rm45", "gm45" }, start = { "rm90", "rm45", "gm45" },
}
local deck, lastTrick = {}, nil
local function trick(place)
    local d = deck[place]
    if not d or #d == 0 then d = table.clone(TRICKS[place]); deck[place] = d end
    local i = math.random(#d)
    if d[i] == lastTrick then
        if #d > 1 then i = i % #d + 1 else d = table.clone(TRICKS[place]); deck[place] = d; i = math.random(#d); if d[i] == lastTrick then i = i % #d + 1 end end
    end
    lastTrick = table.remove(d, i); return lastTrick
end
local function release(cam, why, plain)
    if W.mode ~= "swing" then return end
    local arc = W.deg or 0 -- where on the arc: -90 start, 0 bottom, 90 end
    local to = add(W.web.p, W.p, -1); local L = math.max(len(to), 0.01); local d = mul(to, 1 / L); local over = false
    if not plain then -- CalculateDetachmentForce, in cm as in Fortnite
        local g = math.min(groundBelow(W.p), 99) * 100
        local k = 0.5 + 0.1 * clamp01((g - 100) / 500)
        local s = dot(mul(d, math.max(L * 100, 250)), mul(W.v, 100)); s = (s < 0 and -1 or 1) * math.sqrt(math.abs(s))
        local pull = 1.8 * clamp01((s + 200) / 1100)
        local o = add(add(mul(W.v, 100), { 0, 0, 200 }), d, math.clamp(L * 100, 300, 450) * k * pull)
        o[3] = math.max(o[3], k * 1150)
        local e = not W.web.car and edgeLaunch(cam)
        if e then local q = mul(unit(e), 2000); if q[3] > o[3] then o = q; over = true end end
        local was = W.v; W.v = mul(o, 0.01)
        -- Fortnite's pull towards the web eats the way forward and turns a swing into a straight climb: the swing's speed goes on forward instead
        local s = len(was); if not over and s > 6 then
            local dir = unit(flat(was), W.fwd); local ahead = math.max(dot(W.v, dir), len(flat(was)), TUNE.keep * math.min(s, F.hMax + TUNE.faster)) * clamp01((s - 6) / 6) + dot(W.v, dir) * (1 - clamp01((s - 6) / 6))
            W.v = add(mul(dir, ahead), { 0, 0, math.min(W.v[3], math.max(8, 0.7 * s)) }); W.cap = math.max(W.cap or 0, math.min(ahead, F.hMax + TUNE.faster))
        end
    end
    W.loose = { a = W.web.p, b = W.handPos or W.p, t = now(), hand = W.web.hand, v = W.v }
    W.web = nil; W.mode = "air"; W.lastDetach = now(); W.rotT = 0; A.id = nil
    local id; local g = groundBelow(W.p)
    if g < 1 then id = "rground" -- SwingingLayerAnimBP: the flip belongs to the place on the arc, not to the speed
    elseif plain and W.wallUntil then id = "wall" -- the wall flip is running already
    elseif over or arc > 67 then id = trick("top")
    elseif arc > 22 then id = trick(g < 5 and "low" or "high")
    elseif arc > -22 then id = trick("mid")
    elseif arc > -67 then id = trick("back")
    else id = trick("start") end
    Cam.boost = { t = now(), long = 2.4, far = -2.2 }
    if not (plain and W.wallUntil) then play(id, 0.2, false) end
    sound(S.land, 0.5)
    log(string.format("release (%s): speed %.1f, at %.0f degrees of the arc%s, trick %s", why, len(W.v), arc, over and ", over the edge" or "", id))
end

-- ---- movement ----
local function curve(x)
    for k = 2, #CURVE do
        if x <= CURVE[k][1] then local a, b = CURVE[k - 1], CURVE[k]; return a[2] + (b[2] - a[2]) * (x - a[1]) / (b[1] - a[1]) end
    end
    return CURVE[#CURVE][2]
end
local function capH(v) local h = len(flat(v)); local m = W.cap or F.hMax; if h > m then local k = m / h; v[1] *= k; v[2] *= k end end
-- the body is five points; it moves by dp and slides along what it hits
local PROBE = { { 0, 0, 0.5 }, { 0, 0, 0 }, { 0, 0, -0.6 } }
local function sweep(p, dp)
    local hitN = nil; local R = 0.4
    for _ = 1, 3 do
        local l = len(dp); if l < 1e-4 then break end
        local d = mul(dp, 1 / l); local best, bn = nil, nil
        local side = unit(cross(d, math.abs(d[3]) > 0.9 and { 1, 0, 0 } or { 0, 0, 1 }))
        for k = 1, 5 do
            local a = add(p, k <= 3 and PROBE[k] or mul(side, k == 4 and 0.3 or -0.3))
            local q, n, e = ray(a, add(a, d, l + R), SOLID)
            if q and dot(n, d) < 0 and (not best or e < best) then best, bn = e, n end
        end
        if not best then p = add(p, dp); break end
        local go = math.clamp(best - R, 0, l); p = add(p, d, go); hitN = bn
        local rest = mul(d, l - go); dp = add(rest, bn, -dot(rest, bn) + 0.002)
        W.v = add(W.v, bn, -math.min(0, dot(W.v, bn)))
    end
    -- keep the body's width away from walls beside it (corners slip between the rays above)
    local f = unit(flat(W.v), W.fwd)
    for k = 0, 3 do
        local d = k == 0 and { f[2], -f[1], 0 } or k == 1 and { -f[2], f[1], 0 } or k == 2 and f or mul(f, -1)
        local q, n, e = ray(p, add(p, d, 0.42), SOLID)
        if q and dot(n, d) < -0.2 then p = add(p, d, e - 0.42); W.v = add(W.v, n, -math.min(0, dot(W.v, n))) end
    end
    return p, hitN
end
local function input(cam)
    local d = function(k) return vise.input.is_down(k) and 1 or 0 end
    local x, y = d("D") - d("A"), d("W") - d("S")
    if x == 0 and y == 0 then
        x = call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, 0x4D8FB4C1) or 0
        y = -(call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, 0xFDA83190) or 0)
        if x * x + y * y < 0.04 then x, y = 0, 0 end
    end
    local l = math.sqrt(x * x + y * y); if l > 1 then x /= l; y /= l end
    W.stick = { x, y }
    return add(mul(cam.r, x), unit(flat(cam.f)), y)
end
-- hanging and moving past the thing the web sticks to instead of towards it: forward drives him round it in a circle, whatever way the camera looks; back brakes, to the side ends it
local function ring(b)
    local out = flat(add(W.p, b.c, -1)); local R = len(out); out = unit(out, { 1, 0, 0 }); local side = { -out[2], out[1], 0 }
    local v = flat(add(W.v, b.va or { 0, 0, 0 }, -1)); local s = dot(v, side); local x, y = W.stick[1], W.stick[2]
    if not b.ring then
        if y < 0.5 or R < 1.5 or math.abs(s) < 2.5 or math.abs(s) < 0.6 * len(v) or now() - (b.ringEnd or -9) < 1 then return nil end
        b.ring = s > 0 and 1 or -1; log(string.format("circling, %.0f m out at %.1f m/s", R, len(v)))
    elseif s * b.ring < 1.5 or R < 1 or math.abs(x) > 0.7 and math.abs(y) < 0.4 then b.ring = nil; b.ringEnd = now(); log("circle over"); return nil end
    local tilt = math.deg(math.atan2(R, b.c[3] - W.p[3]))
    local drive = y > 0.2 and TUNE.swing * 0.8 * y * math.clamp(math.min((TUNE.ring - tilt) / 15, (2.4 - math.abs(s) / R) / 0.4), -1, 1) or y < -0.2 and TUNE.swingBack * 0.6 * y or 0
    return add(mul(side, drive * b.ring), out, -1.5 * dot(v, out)) -- an egg-shaped path becomes round
end
local function accel(a, v, ip, k)
    local m = F.inputMin + (1 - F.inputMin) * clamp01(len(flat(v)) / F.inputFull)
    return add(a, ip, TUNE.accel * k * m)
end
-- dragged behind a car: the web pulls him along, he slides on his feet and can steer out to the sides
local function stepTow(dt, ip)
    local b = W.web; local va = b.va
    local to = add(b.c, W.p, -1); local L = math.max(len(to), 0.01); local d = mul(to, 1 / L)
    W.v[3] -= F.gravity * dt
    local side = unit({ d[2], -d[1], 0 }, { 1, 0, 0 }); local rel = add(W.v, va, -1); local out = dot(flat(rel), side)
    local push = math.clamp(dot(ip, side), -1, 1) * TUNE.accel * 1.5
    W.v = add(W.v, side, push * dt + out * (math.exp(-(math.abs(push) > 1 and 0.4 or 1.4) * dt) - 1))
    local k = math.exp(-F.carFriction * dt); W.v[1] *= k; W.v[2] *= k
    local hd = unit(flat(d), W.fwd); local rate = 0
    local go = len(flat(va)) > 3 and unit(flat(va)) or nil
    if go and math.abs(push) < 1 then W.v = add(W.v, side, dot(go, side) * -7 * dt) end -- trails back behind it
    local close = dot(flat(rel), hd); local free = L - 4.5 -- the web is slack and he runs up on the car: heels in
    if close > 0 and L < b.r + 0.5 then W.v = add(W.v, hd, -math.min(close, (free < close * 0.8 and 30 or 12) * dt)) end
    if b.r > TUNE.tow then rate = math.max(F.carReel * curve(b.r / F.reelLen) - math.max(dot(va, hd), 0), TUNE.towOver * 0.8) * clamp01((b.r - TUNE.tow) / 3) end
    b.r = math.max(b.r - rate * dt, math.min(b.r, TUNE.tow)); if b.r < TUNE.tow then b.r = math.min(TUNE.tow, b.r + 5 * dt) end -- caught from close by: lets him fall back
    if L > b.r then
        local need = dot(va, d) + rate + math.min((L - b.r) * 2.5, 8) - dot(W.v, d) -- keep up with the car, win back what it stretched
        if need > 0 then W.v = add(W.v, d, math.min(need, TUNE.towPull * dt)) end
    end
    W.cap = math.max(F.carMax, len(flat(va)) + TUNE.towOver + math.clamp(L - b.r, 0, 10)); capH(W.v)
    local before = W.v; local n; W.p, n = sweep(W.p, mul(W.v, dt))
    if n and n[3] < F.hitUp then
        local into = -dot(L < 6 and add(before, va, -1) or before, n)
        if into > 5 and now() - (W.hitT or -9) > 0.4 then
            W.hitT = now(); sound(S.hit, 0.8); W.wallUntil = now() + 0.35; A.id = nil; play("wall", 0.1, false); log(string.format("dragged into something at %.1f m/s", into))
            if into > 14 then return "wall" end
        end
    end
    local g = groundBelow(W.p)
    if g < 0.1 or (W.drag and g < 0.45 and W.v[3] < 1) then
        if not W.drag then sound(S.hit, 0.5) end
        W.p[3] -= g - 0.02; W.v[3] = math.max(W.v[3], 0) * 0.5; W.drag = true; g = 0.02
    else W.drag = false end
    W.ground = g; W.floor = W.p[3] - 1 - g
    return nil
end
local function step(dt, ip)
    if W.mode == "swing" and W.web.tow then return stepTow(dt, ip) end
    W.drag = false
    if W.mode == "swing" and W.web.car then W.cap = math.max(F.hMax, len(flat(W.web.va)) + 8) else -- the stick forward makes a swing faster than Fortnite's, in the air that speed wears off slowly
        local top = F.hMax; if W.mode == "swing" and not W.web.calm then top += TUNE.faster * math.max(dot(ip, unit(flat(W.v), W.fwd)), 0) end
        local cap = math.max(W.cap or 0, F.hMax); W.cap = cap < top and math.min(top, cap + 12 * dt) or math.max(top, cap - (W.mode == "air" and cap <= F.hMax + TUNE.faster and 3 or 12) * dt)
    end
    local a = { 0, 0, -F.gravity }
    local rope = nil
    if W.mode == "swing" then -- a web of a certain length: gravity + steering along the arc, the web itself only holds and shortens
        rope = W.web; local d = unit(add(rope.c, W.p, -1)); a[3] -= F.downExtra
        if not rope.calm then -- the first swing is over: he stays on the web and comes to rest under it
            local f = flat(W.v); if not rope.dir and len(f) > 5 then rope.dir = unit(f) end
            local age = now() - rope.t
            if age > 3.5 or age > 0.7 and (rope.dir and dot(f, rope.dir) < 2 and dot(add(W.p, rope.c, -1), rope.dir) > 0 or (W.deg or 0) > 80 and W.v[3] > 0) then rope.calm = now(); log("staying on the web") end
        end
        local run = unit(flat(W.v), W.fwd); local push = rope.calm and ring(rope)
        if push then
        elseif len(ip) > 0.1 then -- forward: faster, back: brakes and turns round, to the side: bends the swing that way
            local f = dot(ip, run); local k = clamp01(len(flat(W.v)) / 8) -- hanging still there is no forward yet, every way is the same
            local ahead = f > 0 and TUNE.swing * clamp01((TUNE.swingTop - len(W.v)) / 10) or TUNE.swingBack
            push = add(mul(run, f * (ahead * k + TUNE.swing * (1 - k))), add(ip, run, -f), TUNE.swingSide * k + TUNE.swing * (1 - k))
            if rope.calm then push = mul(push, 0.4 + 0.3 * k) end -- resting: sways him, pushing in time with it swings him up again
        else push = mul(run, rope.calm and 0 or 3.2 * clamp01(1 - len(W.v) / 26)) end -- Fortnite swings on by itself (DefaultForwardInputAccel)
        a = add(a, add(push, d, -dot(push, d)))
    elseif W.mode == "skid" then
        local k = math.exp(-F.skidFriction * dt); W.v = { W.v[1] * k, W.v[2] * k, 0 }; a = accel({ 0, 0, 0 }, W.v, ip, 0.5)
    else a = accel(a, W.v, ip, TUNE.air / TUNE.accel) end
    W.v = add(W.v, a, dt); capH(W.v)
    if rope and rope.calm then
        -- for a swing the middle of the arc lies out from the wall and to the side; at rest he hangs right under the place where the web sticks
        local o = flat(rope.n); local home = add(rope.p, len(o) > 0.3 and unit(o) or { 0, 0, 0 }, rope.car and 0 or 0.6)
        local way = add(home, rope.c, -1); local far = len(way); if far > 0.01 then rope.c = add(rope.c, way, math.min(1, 3.5 * (rope.ring and 1 or clamp01((10 - len(W.v)) / 6)) * clamp01((now() - rope.calm) / 1) * dt / far)) end
        if far > 0.3 then rope.r = math.max(rope.r, math.min(len(add(rope.c, W.p, -1)), rope.r + 2 * dt)) end
        if len(ip) < 0.1 and not rope.ring then -- a short web close to the road hangs loose: he still comes to rest right under it
            local o = flat(add(rope.c, W.p, -1)); W.v = add(W.v, o, math.min(2.5, 6 / math.max(len(o), 0.1)) * dt)
        end
        local va = rope.va or { 0, 0, 0 }; local k = math.exp(-(rope.ring and (len(ip) > 0.1 and 0.1 or 0.4) or (len(ip) > 0.1 and TUNE.calmStick or TUNE.calm) * ((W.deg or 0) > 75 and 2.5 or 1)) * clamp01((now() - rope.calm) / 0.6) * dt)
        W.v = add(va, add(W.v, va, -1), k)
    end
    local before = W.v; local n; W.p, n = sweep(W.p, mul(W.v, dt))
    if rope then
        -- shorten it (ReelingSpeed) until the bottom of the arc clears the road
        local want = math.max(TUNE.short, rope.c[3] - W.floor - 1 - TUNE.clear)
        local rate = F.reel * curve(rope.r / F.reelLen) * clamp01((rope.r - want) / 4) * clamp01((now() - rope.t) / 0.15)
        rate = math.max(rate, (rope.calm and 0 or TUNE.climb) * clamp01((rope.r - TUNE.short) / 3) * clamp01((now() - rope.t) / 0.5))
        rope.r = math.max(math.min(TUNE.short, rope.r), rope.r - rate * dt)
        local to = add(rope.c, W.p, -1); local L = math.max(len(to), 0.01); local d = mul(to, 1 / L)
        if L < rope.r then rope.r = math.max(L, rope.r - TUNE.slack * dt, TUNE.short) end -- takes up slack, so it never snaps tight
        rope.r = math.max(rope.r, L - 2.5) -- something in the way: the web gives
        if L > rope.r - 0.05 then
            local need = rate + math.clamp((L - rope.r) * 8, -0.4, 8) - dot(W.v, d) + (rope.va and dot(rope.va, d) or 0)
            if need > 0 then W.v = add(W.v, d, math.min(need, TUNE.pull * dt)); capH(W.v) end
        end
    end
    if n and n[3] < F.hitUp then -- a wall
        local into = -dot(before, n)
        if into > 3 and now() - (W.hitT or -9) > 0.4 then
            W.hitT = now(); sound(S.hit, 0.8); W.wallUntil = now() + 0.35; A.id = nil; play("wall", 0.1, false)
            log(string.format("wall hit at %.1f m/s", into))
            fx("ent_col_dust_gen", add(W.p, n, -0.45), n, 0.8, 0.9)
            if rope then rope.calm = rope.calm or now(); if rope.ring then rope.ring = nil; rope.ringEnd = now() end end
        end
    end
    -- the ground
    local g, gn = groundBelow(W.p)
    if W.mode == "swing" then
        if g < 30 then W.floor = W.p[3] - 1 - g end
        if g < TUNE.clear and W.v[3] < (TUNE.clear - g) * 3 then W.v[3] = math.min(W.v[3] + 45 * dt, (TUNE.clear - g) * 3) end -- pulled clear of the road, no dragging
        if g < 0.02 then W.p[3] -= g - 0.02; g = 0.02; if W.v[3] < 0 then W.v[3] = 0 end end
    elseif W.mode == "air" then
        if g < 0.1 and W.v[3] <= 0 then
            W.p[3] -= g - 0.02; W.v[3] = 0
            if gn[3] < F.walkable then W.v = add(W.v, { gn[1], gn[2], 0 }, 3); W.ground = 0; return end
            sound(S.hit, 0.6)
            if len(W.v) > F.skidEnd then
                W.mode = "skid"; A.id = nil; W.skidT = now(); log(string.format("skid at %.1f m/s", len(W.v)))
            else return "landed" end
        end
    elseif W.mode == "skid" then
        if g > 0.8 then W.mode = "air" else W.p[3] -= g - 0.02 end
        if W.jump then W.jump = false; W.mode = "air"; W.v[3] = F.skidJump; W.p[3] += 0.12; A.id = nil; log("jump off the skid") end
        if len(W.v) < F.skidEnd then return "skid over" end
    end
    W.ground = g
    return nil
end

-- the body lines up with the web in the air, upright otherwise
local function turn(dt, cam)
    local up = { 0, 0, 1 }; local speed = F.rotAir; W.rotT += dt
    if W.mode == "swing" and W.ground > 1 and not W.web.tow then
        up = unit(add(W.web.p, W.p, -1))
        if W.web.calm then up = unit(add(up, { 0, 0, 1 }, 3 * clamp01((now() - W.web.calm) / 1.2) * clamp01((5 - len(W.v)) / 3))) end -- and hangs straight
        if up[3] < -0.2 then up = unit({ up[1], up[2], -0.2 }) end
        speed = F.rotMax * clamp01(W.rotT / F.rotRamp)
    elseif W.mode ~= "air" then speed = 5 end
    local ang = math.acos(math.clamp(dot(W.up, up), -1, 1))
    if ang > 1e-3 then
        local s = math.min(ang, speed * dt, ang * math.min(1, 9 * dt)) -- eases in, no stop
        W.up = unit(add(mul(W.up, math.sin(ang - s) / math.sin(ang)), up, math.sin(s) / math.sin(ang)), up)
    end
    local want = flat(W.v); if len(want) < (W.mode == "swing" and 5 or 2) then want = W.fwd end
    if W.mode == "skid" then want = flat(cam.f) elseif W.mode == "swing" and W.web.tow then want = flat(add(W.web.p, W.p, -1)) end
    W.fwd = unit(add(W.fwd, unit(want), math.min(1, 8 * dt)), W.fwd)
end

local handPos
local PERF = { [0] = 4.2, [1] = 3.7 } -- length of the one / two hand performance in s
local function arcAngle() -- before the bottom of the arc < 0, past it > 0; side lean of the web (right > 0)
    local to = add(W.web.c, W.p, -1); local f = len(flat(W.v)) > 5 and unit(flat(W.v)) or unit(flat(W.fwd)); local r = { f[2], -f[1], 0 }
    return math.deg(math.atan2(-dot(to, f), to[3])), math.deg(math.atan2(dot(to, r), math.max(math.abs(to[3]), 0.1))), math.deg(math.acos(math.clamp(to[3] / math.max(len(to), 0.01), -1, 1)))
end
local function swingPose()
    local deg, roll = W.deg, W.roll; local hand = W.web.hand
    local ph = function(l) return ((now() - W.web.t) % l) / l end
    if W.web.calm and W.ground > 0.5 and len(add(W.v, W.web.va or { 0, 0, 0 }, -1)) < (A.id == "hang" and 4 or 2.5) then play("hang", 0.5, true); return end
    -- close to the ground: the ground arcs under 70 cm, the flat pose above, until 5 m (Swing state machine)
    if W.low then W.low = W.ground < F.lowLeave else W.low = W.ground < F.lowEnter end
    if W.low then
        if W.ground < F.lowPose then play((roll >= 5 and "gr" or "gl") .. (deg < -67 and 1 or deg < -22 and 2 or deg < 34 and 3 or 4), 0.35, true)
        else play("low", 0.4, true, ph(PERF[0])) end
        return
    end
    if len(W.v) < 3 and math.abs(deg) < 25 then play("hang", 0.5, true); return end
    local step = hand == 1 and 45 or 60 -- WestSausage_Swing_Arc_2Hand_BS / 1Hand_BS
    local k = math.clamp(math.floor(deg / step + 0.5) + 3, 1, 5)
    if W.k and math.abs(deg - (W.k - 3) * step) < step * 0.62 then k = W.k end -- no flicker on the borders
    local side = roll > F.rollSide and "r" or roll < -F.rollSide and "l" or ""
    if side ~= W.side and W.side and math.abs(math.abs(roll) - F.rollSide) < 6 then side = W.side end
    W.k = k; W.side = side
    play((hand == 1 and "b" or "a") .. k .. side, 0.35, true, ph(PERF[hand]))
end
local function skidPose(cam, ip) -- WestSausage_Skid_Arc_BS, _Moving_BS and their _Female_ twins
    local f, v = unit(flat(W.fwd)), unit(flat(W.v), W.fwd); local a = math.deg(math.atan2(v[1] * f[2] - v[2] * f[1], dot(v, f))) -- right > 0
    local moving = len(ip) > 0.1; local k
    if math.abs(a) < 45 then k = "fast" elseif math.abs(a) > 135 then k = "back" else k = (a > 0 and "right" or "left") .. (moving and "" or "t") end
    if W.skid and now() - W.skidT2 < 0.3 then k = W.skid end
    if k ~= W.skid then W.skid = k; W.skidT2 = now() end
    play((W.female and "f_" or "m_") .. k, 0.3, false)
end
local function animTick(cam, ip)
    if W.mode ~= "skid" then W.skid = nil end
    if W.wallUntil and now() < W.wallUntil then return end
    W.wallUntil = nil
    if W.mode == "swing" then
        if now() > W.castUntil then if W.web.tow and W.ground < 1 then play((W.female and "f_" or "m_") .. "fast", 0.3, true) else swingPose() end end
    elseif W.mode == "skid" then skidPose(cam, ip)
    elseif W.mode == "air" then
        if W.v[3] < -30 then play("freefall", 0.5, true)
        elseif A.id == "fallinto" then if animDone(500) then play("fallloop", 0.8, true) end
        elseif A.id ~= "fallloop" and A.id ~= "freefall" and (animDone(400) or not A.id) then play("fallinto", 0.6, false) end
    end
    -- the game may drop the clip: ask again, not more than twice a second
    if A.c and animAge() > 0.5 and now() - (A.check or 0) > 0.5 then
        A.check = now()
        if (A.loop or not animDone(300)) and not call("ENTITY::IS_ENTITY_PLAYING_ANIM", "h,u32,u32,i32->b", W.ped, A.c.dict, A.c.clip, 3) then
            A.lost = (A.lost or 0) + 1; if A.lost < 6 then log("clip " .. A.id .. " is not playing, again") end
            local id, loop, ph = A.id, A.loop, A.phase; A.id = nil; play(id, 0.2, loop, ph)
        end
    end
end

-- ---- Fortnite's swing camera: falls back with speed, leans against side and up speed, wider view, a kick when a web catches / lets go ----
local ZOOM = { { 0, 0 }, { 0.1625, 1 }, { 0.376, 0.924 }, { 1, 0 } } -- GrappleParent_Curve_ReelInZoom
local function along(c, x) for k = 2, #c do if x <= c[k][1] then local a, b = c[k - 1], c[k]; return a[2] + (b[2] - a[2]) * (x - a[1]) / (b[1] - a[1]) end end return c[#c][2] end
local function remap(x, a, b, c, d) return c + (d - c) * clamp01((x - a) / (b - a)) end
local function camOff()
    if Cam.id then
        call("CAMERA::RENDER_SCRIPT_CAMS", "b,b,i32,b,b,i32->", false, false, 0, true, false, 0)
        call("CAMERA::DESTROY_CAM", "i32,b->", Cam.id, false); Cam.id = nil
    end
    Cam.w = 0; Cam.fov = nil; Cam.v = { 0, 0, 0 }; Cam.boost = nil
end
local function camTick(dt, cam)
    local want = W.held and Cam.wanted
    Cam.w = math.clamp(Cam.w + (want and dt / 0.3 or -dt / 1.0), 0, 1)
    if Cam.w <= 0 then if Cam.id then camOff() end return cam end
    if not Cam.id then
        local id = call("CAMERA::CREATE_CAMERA", "u32,b->i32", 0x19286A9, false) -- DEFAULT_SCRIPTED_CAMERA
        if not id or id == 0 or id == -1 then Cam.wanted = false; Cam.w = 0; log("no script camera (" .. tostring(id) .. ")"); return cam end
        Cam.id = id; Cam.fov = cam.fov; Cam.new = true
    end
    local dv = add(W.held and W.v or { 0, 0, 0 }, Cam.v, -1); local l = len(dv); Cam.v = add(Cam.v, dv, l > 0 and math.min(1, 20 * dt / l) or 0)
    local v = Cam.v; local speed = len(v); local side, rise = remap(dot(v, cam.r), -8, 8, -1, 1), remap(v[3], -24, 16, -2.5, 0.5)
    local back = -0.5 * remap(speed, 4, 13, 0.4, 1) * remap(math.abs(side), 0, 1, 0.8, 4) * (rise > 0 and remap(rise, 0, 0.5, 0.8, 6.5) or remap(-rise, 0, 2.5, 0.8, 2))
    back = math.clamp(back, -3.5, 0)
    if Cam.boost then
        local k = (now() - Cam.boost.t) / Cam.boost.long
        if k > 1 then Cam.boost = nil else back += along(ZOOM, k) * Cam.boost.far end
    end
    local k = Cam.w * Cam.w * (3 - 2 * Cam.w)
    -- the game's camera stands where the player was a frame ago; frames of uneven length would shake the picture, so: its place relative to him, evened out, added to where he is now
    local base = cam.base
    if W.held then
        local o = add(cam.base, W.pos, -1); local q = { dot(o, cam.f), dot(o, cam.r), dot(o, cam.u) }
        if not Cam.rel or len(add(q, Cam.rel, -1)) > 3 then Cam.rel = q end
        Cam.rel = add(Cam.rel, add(q, Cam.rel, -1), 1 - math.exp(-10 * dt))
        base = add(add(add(W.p, cam.f, Cam.rel[1]), cam.r, Cam.rel[2]), cam.u, Cam.rel[3])
    else Cam.rel = nil end
    local p = add(add(add(base, cam.f, back * k), cam.r, -0.7 * side * k), cam.u, (-0.3 - 0.6 * rise) * k)
    local me = add(W.held and W.p or W.pos, { 0, 0, 0.6 }); local d = add(p, me, -1); local far = len(d) -- not through walls
    if far > 0.5 then local q, _, e = ray(me, add(p, d, 0.25 / far), SOLID, 7); if q and e < far + 0.25 then p = add(me, d, math.max(0.3, e - 0.25) / far) end end
    local wide = function(h) return math.deg(2 * math.atan(math.tan(math.rad(h) / 2) * 9 / 16)) end -- Fortnite counts the width: 80 .. 106 degrees
    local fov = cam.baseFov * (wide(remap(speed, 0, 21, 80, 106)) / wide(80)); if not want then fov = cam.baseFov end
    Cam.fov += (fov - Cam.fov) * (1 - math.exp(-2.5 * dt)); Cam.p = p
    call("CAMERA::SET_CAM_COORD", "i32,v3,b->", Cam.id, p[1], p[2], p[3], false)
    call("CAMERA::SET_CAM_ROT", "i32,v3,i32,b->", Cam.id, cam.rot[1], cam.rot[2], cam.rot[3], 2, false)
    call("CAMERA::SET_CAM_FOV", "i32,f32->", Cam.id, Cam.fov)
    if Cam.new then
        Cam.new = nil; call("CAMERA::SET_CAM_ACTIVE", "i32,b->", Cam.id, true)
        call("CAMERA::RENDER_SCRIPT_CAMS", "b,b,i32,b,b,i32->", true, false, 0, true, false, 0); log("swing camera on")
    end
    return { p = p, base = cam.base, f = cam.f, r = cam.r, u = cam.u, rot = cam.rot, yaw = cam.yaw, fov = Cam.fov, baseFov = cam.baseFov }
end

-- ---- controls ----
local J = vise.joaat
local JUMP = { J("INPUT_JUMP"), J("INPUT_FRONTEND_ACCEPT") }
local RT = { J("INPUT_FRONTEND_RT"), J("INPUT_SCRIPT_RT"), J("INPUT_GAME_MENU_RT") }
local LB = { 0xCBD5B26E, 0xE624C062, 0xE885EF16 } -- as the emote wheel
local RIGHT = { J("INPUT_FRONTEND_RIGHT"), J("INPUT_SCRIPT_PAD_RIGHT"), J("INPUT_GAME_MENU_RIGHT") }
local BLOCK = { J("INPUT_ATTACK"), J("INPUT_ATTACK2"), J("INPUT_AIM"), J("INPUT_MELEE_ATTACK_LIGHT"), J("INPUT_MELEE_ATTACK_HEAVY"), J("INPUT_MELEE_ATTACK_ALTERNATE"), J("INPUT_MELEE_ATTACK1"), J("INPUT_MELEE_ATTACK2") }
local CHUTE = { J("INPUT_PARACHUTE_DEPLOY"), J("INPUT_PARACHUTE_DETACH") } -- only while the web has him, else the parachute could not be opened
local function heldAny(list)
    for _, h in ipairs(list) do if call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", 0, h) then return true end end
    return false
end
local fireSeen = false
local function firing()
    local m, r = vise.input.is_key_down(0x01), heldAny(RT)
    if (m or r) and not fireSeen then fireSeen = true; log("fire button seen: mouse " .. tostring(m) .. ", trigger " .. tostring(r)) end
    return m or r
end
local function toggle()
    if W.on then
        W.on = false; HUD.aim = nil
        if W.held then if W.mode == "swing" then W.web = nil; W.mode = "air" end else W.mode = "off" end
        log("web shooters off")
    else
        W.on = true; if not W.held then W.mode = "ready" end
        sound(S.equip); log("web shooters on (carrier " .. car.phase .. ")")
        if dictsReady() and not W.held then A.id = nil; play("equip", 0.2, false); W.equipping = true end
    end
end

-- ---- web line for the HUD ----
local HAND = { [0] = J("SKEL_R_Hand"), [1] = J("SKEL_L_Hand") }
local function project(cam, p, vw, vh)
    local d = add(p, cam.p, -1); local z = dot(d, cam.f); if z < 0.05 then return nil end
    local k = vh / 2 / math.tan(math.rad(cam.fov) / 2) / z
    return vw / 2 + dot(d, cam.r) * k, vh / 2 - dot(d, cam.u) * k, k
end
local function lineFor(a, b) -- world line, cut where it goes behind the camera
    local c = W.cam; local za, zb = dot(add(a, c.p, -1), c.f), dot(add(b, c.p, -1), c.f)
    if za < 0.1 and zb < 0.1 then return nil end
    if za < 0.1 then a = add(a, add(b, a, -1), (0.1 - za) / (zb - za)) elseif zb < 0.1 then b = add(b, add(a, b, -1), (0.1 - zb) / (za - zb)) end
    return { a, b }
end
-- The game tells where a hand was in the last picture. Flying at 20 m/s that is almost a metre behind the hand of the picture being
-- made now. So: where the hand is on the body (measured before the body is moved on), put on the body where it is now.
local function grabHands(dt)
    W.dtNow = dt
    for side = 0, 1 do
        local x, y, z = call("PED::GET_PED_BONE_COORDS", "h,u32,v3->v3", W.ped, HAND[side], 0.06, 0, 0) -- into the palm
        local l = nil
        if x and (x ~= 0 or y ~= 0) then
            local a, b, c = call("ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS", "h,v3->v3", W.ped, x, y, z)
            if a and a * a + b * b + c * c < 4 then l = { a, b, c } end
        end
        local h = W.hands and W.hands[side]
        W.hands = W.hands or {}
        if not l then W.hands[side] = nil
        else -- the arm moves on as well
            local d = h and add(l, h.l, -1) or { 0, 0, 0 }; local n = len(d); if n > 0.12 then d = mul(d, 0.12 / n) end
            W.hands[side] = { l = l, at = add(l, d), w = { x, y, z } }
        end
    end
end
function handPos(side)
    local h = W.hands and W.hands[side]
    if not h then return add(W.p, W.up or { 0, 0, 1 }, 0.5) end
    if not W.held then return h.w end
    local u = W.up; local f = unit(add(W.fwd, u, -dot(W.fwd, u)), { 0, 1, 0 }); local r = cross(f, u)
    local o = W.carried and W.p or add(W.pos, W.v, W.dtNow or 0)
    if not W.carried then u = { 0, 0, 1 }; f = unit({ f[1], f[2], 0 }, { 0, 1, 0 }); r = cross(f, u) end
    local p = add(add(add(o, r, h.at[1]), f, h.at[2]), u, h.at[3])
    if not W.lagTold and len(W.v) > 12 then W.lagTold = true; log(string.format("hand correction %.2f m at %.0f m/s", len(add(p, h.w, -1)), len(W.v))) end
    return p
end
local function webWorld(t) -- strands, the fan on the wall, the splash when it hits
    if W.web then
        local b = W.web; W.handPos = handPos(b.hand); local k = clamp01((t - b.t) / 0.09)
        strandObj(b.hand, W.handPos, add(W.handPos, add(b.p, W.handPos, -1), k))
        if b.hand == 1 then local o = handPos(0); strandObj(0, o, add(o, add(b.p, o, -1), k)) end
        if k >= 1 and not b.hit then
            b.hit = true; W.fanN = (W.fanN or 0) % 3 + 1; W.fans = W.fans or {}; W.fans[W.fanN] = { web = b }
            local n = b.n; fx("ent_dst_drugs_cocaine", add(b.p, n, 0.05), n, 0.55, 1); fx("ent_dst_polystyrene", add(b.p, n, 0.05), n, 0.5, 1)
        end
        W.loose = nil
    elseif W.loose then
        local l = W.loose; local k = (t - l.t) / 0.55
        if k >= 1 then W.loose = nil
        else -- the free end drops and the strand runs back to the wall
            local e = add(add(l.b, { 0, 0, -8 * (k * 0.55) ^ 2 }), l.v or { 0, 0, 0 }, 0.25 * k * (1 - 0.5 * k))
            strandObj(l.hand or 0, l.a, add(l.a, add(e, l.a, -1), 1 - k * k))
        end
    end
    for i, f in pairs(W.fans or {}) do
        local b = f.web
        if b ~= W.web then f.off = f.off or t end
        if b.car and f.off or f.off and t - f.off > 4 then W.fans[i] = nil
        else
            if not f.off or not f.d then f.d = unit(add(mul(b.n, 0.6), unit(add(W.handPos or W.pos, b.p, -1)))) end
            putObj(obj.fan[i], add(b.p, f.d, 0.01), f.d)
        end
    end
    hideUnused()
end
local function dust(t) -- heels on the road
    if not (W.held and (W.mode == "skid" or W.drag)) or len(W.v) < 3 or t - (W.dustT or 0) < 0.09 then return end
    W.dustT = t; W.foot = not W.foot
    local x, y, z = call("PED::GET_PED_BONE_COORDS", "h,u32,v3->v3", W.ped, J(W.foot and "SKEL_L_Foot" or "SKEL_R_Foot"), 0, 0, 0)
    if x and x ~= 0 then fx("ent_anm_human_foot_kick_sand_dust", { x, y, W.p[3] - 0.95 }, { 0, 0, 1 }, math.clamp(len(W.v) / 20, 0.35, 0.9), 0.75) end
end
local function webLine(t)
    if obj.phase == "ready" then webWorld(t); return nil end
    if W.web then
        W.handPos = handPos(W.web.hand); local k = clamp01((t - W.web.t) / 0.09)
        local w = { a = 1, lineFor(W.handPos, add(W.handPos, add(W.web.p, W.handPos, -1), k)) }
        if W.web.hand == 1 then local o = handPos(0); w.second = lineFor(o, add(o, add(W.web.p, o, -1), k)) end
        return w
    elseif W.loose then
        local k = (t - W.loose.t) / 0.35
        if k > 1 then W.loose = nil; return nil end
        return { a = 1 - k, lineFor(add(W.loose.b, { 0, 0, -3 * k * k }), W.loose.a) }
    end
    return nil
end

-- ---- tick ----
local webChecks = function(t, fire, why, cam) -- when the web comes off by itself
    local to = add(W.web.p, W.p, -1); local L = len(to)
    if not fire then
        if t - W.web.t < TUNE.tap and not W.web.tow then -- just a tap: up he goes
            W.v[3] = math.max(W.v[3], TUNE.lift); W.deg = 0; release(cam, "tap", true)
        else release(cam, "let go") end
    elseif W.web.gone then release(cam, "the vehicle is gone", true)
    elseif W.web.tow then
        if why == "wall" then release(cam, "wall", true) elseif L > F.maxWeb then release(cam, "web too long", true) end
    elseif L > F.maxWeb then release(cam, "web too long", true)
    elseif t - W.slowT > F.slowTick then -- standing on the ground with a web: that's no hanging
        W.slowT = t; W.slow = len(W.v) < F.slow and (W.ground or 9) < 0.3 and W.slow + 1 or 0
        if W.slow >= 3 and t - W.web.t > 0.6 then release(cam, "on the ground", true) end
    end
end
local function fly(t, dt, cam, fire)
    local ip = input(cam); local n = math.max(1, math.ceil(dt * 60)); local why = nil
    local b = W.web; local move = nil
    if b and b.car then -- the web stays on the vehicle
        if call("ENTITY::DOES_ENTITY_EXIST", "h->b", b.car) then
            local x, y, z = call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "h,v3->v3", b.car, b.off[1], b.off[2], b.off[3])
            local vx, vy, vz = call("ENTITY::GET_ENTITY_VELOCITY", "h,i32->v3", b.car, -1)
            if x then move = mul(add({ x, y, z }, b.p, -1), 1 / n); if len(move) * n > 25 then b.gone = true; move = nil end end
            b.va = { vx or 0, vy or 0, vz or 0 }
        else b.gone = true end
        local tow = towing(); if tow ~= b.tow then b.tow = tow; b.r = len(add(b.p, W.p, -1)); b.c = b.p; log(tow and "dragged behind it" or "lifted off the road") end
    end
    for _ = 1, n do
        if move then b.p = add(b.p, move); b.c = add(b.c, move) end
        why = step(dt / n, ip); if why then break end
    end
    if W.mode == "swing" then W.deg, W.roll, W.lean = arcAngle() end
    if W.mode == "swing" then webChecks(t, fire, why, cam) elseif why then giveBack(why); return end
    -- wading is fine, and a web pulls him out of deep water as well; back to the game only when he dives in without one
    local wet = call("ENTITY::IS_ENTITY_IN_WATER", "h->b", W.ped) and call("ENTITY::GET_ENTITY_SUBMERGED_LEVEL", "h->f32", W.ped) or 0
    if wet > 0.05 and not W.wetTold then W.wetTold = true; log(string.format("in water, %.2f of him", wet)) end
    if W.mode ~= "swing" and wet > 0.55 and t - W.lastDetach > 0.5 then giveBack("water"); return end
    if W.mode == "swing" and wet > 0.2 and W.v[3] < 4 then W.v[3] = math.min(W.v[3] + 40 * dt, 4) end
    if W.p[3] < -60 then giveBack("under the map"); return end
    turn(dt, cam); animTick(cam, ip); place()
    local s = len(W.v)
    swingSound(s, W.lean or 0, W.web and len(add(W.web.p, W.p, -1)) or 0, W.mode == "swing" and not W.drag, W.mode == "skid" or W.drag)
    if t - (W.logT or 0) > 0.5 then
        W.logT = t
        log(string.format("%s%s: %.1f %.1f %.1f, speed %.1f (up %.1f), ground %.1f, arc %.0f lean %.0f, clip %s, stick %.1f, frame %.0f ms", W.mode, W.web and string.format(" web %.0f%s", W.web.r, W.web.car and string.format(" %s %.0f m/s", W.web.tow and "car" or "flyer", len(W.web.va)) or "") or "", W.p[1], W.p[2], W.p[3], s, W.v[3], W.ground or 0, W.deg or 0, W.roll or 0, tostring(A.id), len(ip), dt * 1000))
    end
end
local last = nil
vise.on_tick(function()
    local t = now(); local dt = math.clamp(last and t - last or 1 / 30, 1 / 240, 0.1); last = t
    W.ped = playerPed(); if not W.ped then return end
    if W.pedWas and W.pedWas ~= W.ped then
        if W.held then quiet(); log("another character, web off") end
        W.held = false; W.mode = "off"; W.on = false; W.web = nil; W.loose = nil; A.id = nil; A.c = nil; camOff(); W.female = nil
    end
    W.pedWas = W.ped
    carrierTick(); objTick(); safeTick()
    local combo = not vise.input.is_down("RIGHT") and heldAny(RIGHT) and heldAny(LB)
    if vise.input.just_pressed("F8") or (combo and not W.combo) then toggle() end
    W.combo = combo
    if vise.input.just_pressed("F9") then Cam.wanted = not Cam.wanted; log("swing camera " .. (Cam.wanted and "wanted" or "off")) end
    if not W.on and not W.held and not Cam.id then HUD.aim = nil; HUD.web = nil; HUD.fast = nil; if obj.phase == "ready" and (W.fans or W.loose) and W.pos then W.fans = nil; W.loose = nil; hideUnused() end return end
    local cam = camera(); if not cam then return end
    W.cam = cam; HUD.cam = cam
    local x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", W.ped, true); W.pos = { x, y, z }
    if W.held or W.web or W.loose then grabHands(dt) end
    if call("ENTITY::IS_ENTITY_DEAD", "h->b", W.ped) then if W.held then giveBack("dead") end; camOff(); HUD.aim = nil; HUD.web = nil; return end
    if not W.held and call("PED::IS_PED_IN_ANY_VEHICLE", "h,i32,i32,i32->b", W.ped, 0, 0, 1) then HUD.aim = nil; HUD.web = nil; return end
    for _, h in ipairs(BLOCK) do call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, h, true) end
    if W.held then for _, h in ipairs(CHUTE) do call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, h, true) end end
    vise.audio.listener(0, 0, 0, 0)
    if W.equipping and (W.held or animDone(250)) then W.equipping = false; if not W.held then stopAnim(0.25) end end
    if W.female == nil then W.female = not call("PED::IS_PED_MALE", "h,i32->b", W.ped, 0); log(W.female and "female skids" or "male skids") end
    if vise.input.just_pressed("SPACE") or heldAny(JUMP) then W.jump = W.mode == "skid" else W.jump = false end
    local ready = dictsReady(); local fire = W.on and firing()
    local ladder = not W.held and call("PED::_IS_PED_CLIMBING_LADDER", "h->b", W.ped) or false -- both hands are busy: no webs, also not with the button still held afterwards
    if ladder ~= (W.ladder or false) then W.ladder = ladder; log(ladder and "on a ladder, no webs" or "off the ladder") end

    if W.on and W.mode ~= "swing" and not ladder then
        W.aimN = (W.aimN or 0) + 1
        if W.aimN % 3 == 0 or (fire and not W.fireWas) then
            local p, n, c = target(cam, W.held and W.ground or 0); W.aim = p and { p, n, c } or nil
        end
        HUD.aim = { p = W.aim and W.aim[1] }
    else HUD.aim = nil end
    if fire and not W.fireWas then W.used = false end
    if ladder then W.aim = nil; if fire and not W.fireWas then sound(S.cannot, 0.8) end; if fire then W.used = true end end
    local built = car.phase == "ready" and (obj.phase == "ready" or obj.phase == "failed") -- no swinging without the carrier: camera and webs would be off
    if fire and not W.fireWas and not built and not ladder then sound(S.cannot, 0.8); log("not loaded yet (carrier " .. car.phase .. ", webs " .. obj.phase .. ")") end
    local cool = t - (W.shotT or -9) < TUNE.wait; if cool then HUD.aim = nil end -- no aiming dot until the next web is ready; a button that is held shoots then
    if fire and not W.used and not cool and W.mode ~= "swing" and t - W.lastDetach > F.again and ready and (built or W.held) then
        if W.aim then W.used = true; W.shotT = t; attach(W.aim[1], W.aim[2], W.aim[3])
        elseif not W.fireWas then sound(S.cannot, 0.8); log("nothing to swing from there") end
    end
    W.fireWas = fire

    if W.held then
        if t - (W.diveT or 0) > 0.3 then W.diveT = t; if endDive() and W.carried then -- the game started one by itself while he was falling
            call("ENTITY::ATTACH_ENTITY_TO_ENTITY", "h,h,i32,v3,v3,b,b,b,b,i32->", W.ped, car.h, -1, 0, 0, 0, 0, 0, 0, false, false, false, false, 2) end end
        showTick(); fly(t, dt, cam, fire)
    end
    W.cam = camTick(dt, cam); HUD.cam = W.cam
    HUD.web = webLine(t); dust(t)
    HUD.fast = W.held and Cam.wanted and clamp01((len(W.v) - 15) / 10) or nil
end)
vise.on_unload(function()
    W.ped = playerPed(); if W.ped then giveBack("script unloaded"); invincible(false) end
    quiet(); camOff()
    for _, o in ipairs(obj.all) do if o.h then local b = buffer.create(16); buffer.writestring(b, 0, o.h, 16); call("ENTITY::DELETE_ENTITY", "buf->", b) end end
    if car.h then local b = buffer.create(16); buffer.writestring(b, 0, car.h, 16); call("ENTITY::DELETE_ENTITY", "buf->", b) end
end)

-- ---- drawing (render thread: no natives) ----
local function drawWeb(l, cam, vw, vh, a)
    if not l then return end
    local px, py, pk = project(cam, l[1], vw, vh); if not px then return end
    for i = 1, 10 do -- short pieces near the hand, where the width changes fast
        local x, y, k = project(cam, add(l[1], add(l[2], l[1], -1), (i / 10) ^ 2), vw, vh); if not x then return end
        local w = math.clamp((pk + k) / 2 * 0.016, 1.2, 26)
        vise.ui.draw_line(px, py, x, y, 0.62, 0.68, 0.74, 0.55 * a, w + 1.6); vise.ui.draw_line(px, py, x, y, 0.95, 0.97, 1, 0.95 * a, w)
        px, py, pk = x, y, k
    end
end
vise.ui.on_hud(function()
    local cam, web, aim = HUD.cam, HUD.web, HUD.aim
    local fast = HUD.fast
    if not cam or (not aim and not web and not fast) then return end
    local vw, vh = vise.ui.viewport_size(); if vw <= 0 then return end
    if fast and fast > 0.02 then
        local t = vise.time.clock()
        for i = 1, 16 do
            local n = t * 2.6 + i * 0.37; local k = n % 1; local q = math.sin((i * 12.9898 + math.floor(n) * 78.233)) * 43758.5453; q -= math.floor(q)
            local a = q * 2 * math.pi; local c, s = math.cos(a) * vw * 0.62, math.sin(a) * vh * 0.62; local r = 0.72 + 0.35 * k; local l = 0.06 + 0.1 * k
            vise.ui.draw_line(vw / 2 + c * r, vh / 2 + s * r, vw / 2 + c * (r + l), vh / 2 + s * (r + l), 1, 1, 1, 0.16 * fast * math.sin(math.pi * k), 1.6 * vh / 1080)
        end
    end
    if web then drawWeb(web[1], cam, vw, vh, web.a); drawWeb(web.second, cam, vw, vh, web.a) end
    if aim then
        local s = vh / 1080
        vise.ui.draw_rect(vw / 2 - 2 * s, vh / 2 - 2 * s, 4 * s, 4 * s, 1, 1, 1, aim.p and 0.95 or 0.4, 2 * s)
        local x, y; if aim.p then x, y = project(cam, aim.p, vw, vh) end
        if x then
            local r = 17 * s
            for k = 0, 23 do
                local a, b = k * math.pi / 12, (k + 1) * math.pi / 12
                if k % 6 ~= 5 then vise.ui.draw_line(x + math.cos(a) * r, y + math.sin(a) * r, x + math.cos(b) * r, y + math.sin(b) * r, 1, 1, 1, 0.9, 2.4 * s) end
            end
            vise.ui.draw_rect(x - 2.5 * s, y - 2.5 * s, 5 * s, 5 * s, 1, 1, 1, 0.95, 2.5 * s)
        end
    end
end)
log("ready: F8 or LB + D-pad right = web shooters on / off")
