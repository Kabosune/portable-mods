-- Web Swing host bindings | Copyright (c) 2026 Web Swing contributors | SPDX-License-Identifier: MIT
car.phase="ready"; car.h=string.rep("C",16)
obj.phase="ready"; obj.fan={1,2,3}
carrierTick=noop; objTick=noop; hideUnused=noop
ray=function(a,b) return worldRay(a,b) end
vehicle=function(e) return e==3 and e or nil end
fx=function(name,p,up,scale,shade) particle(p,up,scale,shade or 1) end
putObj=function(id,p,d) fan(p,d) end
strandObj=function(slot,a,b) strand(slot,a,b) end
grabHands=noop
handPos=function(side) return {bone(side)} end
local originalWebLine=webLine
local function pose()
    local b=W.web
    animate(W.held and W.p or frame.pos, W.held and W.v or frame.vel,
        W.held and W.up or {0,0,1}, W.held and W.fwd or unit(flat(W.cam.f)),
        A.id or "", A.t0, A.phase or 0, A.c and A.c.ms or 0, frame.blend or .25,
        b and b.p, b and b.hand or 0, W.held and W.ground or frame.ground)
    frame.posed=true
end
webLine=function(t)
    pose()
    return originalWebLine(t)
end
local fields={range="range",assistRange="range1",inner="r1",outer="r2",near="near",longest="maxWeb",
    gravity="gravity",launch="jumpFirst",speed="hMax",skidEnd="skidEnd",skidDrag="skidFriction",
    skidJump="skidJump",reel="reel",reelLen="reelLen",nearAim="nearAim",high="rangeHigh",
    down="downExtra",startSpeed="attachSpeed",again="again",jumpMax="jumpMax",jumpLen="jumpLen",
    carReel="carReel",carMax="carMax",carFriction="carFriction",rotMax="rotMax",rotRamp="rotRamp",
    rotAir="rotAir",slow="slow",slowTick="slowTick",jumpGround="jumpGround",inputFull="inputFull",inputMin="inputMin"}
local tune={shortest="short",clearance="clear",offset="out",centering="side",pull="pull",slack="slack",
    climb="climb",extra="faster",driveLimit="swingTop",drive="swing",brake="swingBack",turn="swingSide",
    idleDrag="calm",activeDrag="calmStick",orbit="ring",air="air",skidSteer="accel",tap="tap",lift="lift",
    keep="keep",cooldown="wait",sideMax="sideMax",tow="tow",towPull="towPull",towOver="towOver"}
local defaults={}
for key,id in fields do defaults[key]=F[id] end
for key,id in tune do defaults[key]=TUNE[id] end
function sourceDefaults() return defaults end
function advance(input)
    frame=input
    if frame.settings then
        -- The original numeric literals are doubles. Never narrow unedited settings to float.
        for key,id in fields do F[id]=frame.settings[key] or defaults[key] end
        for key,id in tune do TUNE[id]=frame.settings[key] or defaults[key] end
    end
    if not frame.camera then Cam.wanted=frame.dynamic end
    local controlled,hadCamera=W.held,Cam.id
    -- The script normally caches two frames between sweeps, but always
    -- sweeps on a fresh press. Use that same path for each preview so a
    -- quick turn or a held re-fire cannot reuse an obsolete hit.
    W.aimN=2
    HUD.aim=nil
    tick()
    if not frame.posed then
        W.cam=camera()
        if W.cam then pose() end
    end
    local cam=W.cam
    local b=W.web
    -- The HUD is populated before attach, movement and camera blending.
    -- Show the next shot from the rendered eye, never a just-used target.
    if b or not W.on or frame.t-(W.shotT or -9)<TUNE.wait then
        HUD.aim=nil
    elseif HUD.aim and (controlled or hadCamera or Cam.id) then
        HUD.cam=camera()
        HUD.aim.p=target(HUD.cam,W.held and W.ground or 0)
    end
    return {pos=(W.held or controlled) and W.p or frame.pos, vel=(W.held or controlled) and W.v or frame.vel,
        held=W.held, on=W.on, mode=W.mode, aim=HUD.aim and HUD.aim.p, anchor=b and b.p, tow=b and b.tow,
        radius=b and b.r or 0, arc=W.deg or 0, calm=b and b.calm~=nil, ring=b and b.ring,
        eye=Cam.id and cam.p or frame.eye, fov=Cam.id and cam.fov or frame.fov, camera=Cam.wanted,
        remaining=math.max(0,TUNE.wait-frame.t+(W.shotT or -9)), clip=A.id or ""}
end
function paint(w,h) frame.w=w; frame.h=h; draw() end
function finish() unload() end
