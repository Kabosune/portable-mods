-- Web Swing host adapter | Copyright (c) 2026 Web Swing contributors | SPDX-License-Identifier: MIT
local frame = {t=0}
local tick, draw, unload
local function noop() end
local hashes, names = {}, {}
local function hash(s)
    if not hashes[s] then table.insert(names,s); hashes[s]=#names end
    return hashes[s]
end
local function vec(t) return t[1],t[2],t[3] end
local function native(name, sig, a,b,c,d,e,f,g,h)
    if name == "PLAYER::PLAYER_PED_ID" then return 1 end
    if name == "ENTITY::GET_ENTITY_COORDS" then return vec(frame.pos) end
    if name == "ENTITY::GET_ENTITY_HEADING" then return frame.yaw end
    if name == "ENTITY::GET_ENTITY_VELOCITY" then
        return vec(a==1 and frame.vel or frame.carVel)
    end
    if name == "ENTITY::DOES_ENTITY_EXIST" then return a==1 or a==2 or frame.vehicle end
    if name == "ENTITY::IS_ENTITY_A_VEHICLE" then return a==3 end
    if name == "ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS" then
        local p=frame.car
        return b-p[1],c-p[2],d-p[3]
    end
    if name == "ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS" then
        local p=frame.car
        return b+p[1],c+p[2],d+p[3]
    end
    if name == "ENTITY::IS_ENTITY_PLAYING_ANIM" or name=="ENTITY::IS_ENTITY_VISIBLE" or
       name=="STREAMING::HAS_ANIM_DICT_LOADED" then return true end
    if name == "ENTITY::IS_ENTITY_IN_WATER" then return frame.water>0 end
    if name == "ENTITY::GET_ENTITY_SUBMERGED_LEVEL" then return frame.water end
    if name == "PED::IS_PED_MALE" then return not frame.female end
    if name == "PED::_IS_PED_CLIMBING_LADDER" then return frame.ladder end
    if name == "PED::GET_PED_PARACHUTE_STATE" then return frame.dive and 1 or -1 end
    if name == "TASK::CLEAR_PED_TASKS_IMMEDIATELY" then frame.dive=false end
    if name == "ENTITY::IS_ENTITY_DEAD" then return frame.dead end
    if name == "PED::IS_PED_IN_ANY_VEHICLE" then return frame.riding end
    if name == "PED::GET_PED_BONE_COORDS" then return bone(names[b]=="SKEL_L_Foot" and 2 or 3) end
    if name == "PAD::GET_CONTROL_NORMAL" then return b==0x4D8FB4C1 and frame.x or -frame.y end
    if name == "PAD::IS_CONTROL_PRESSED" then return names[b]=="INPUT_JUMP" and frame.jump end
    if name:find("^CAMERA::GET_") then
        if name:find("_ROT$") then return frame.pitch,0,frame.yaw end
        if name:find("_COORD$") then return vec(frame.eye) end
        return frame.fov
    end
    if name=="CAMERA::CREATE_CAMERA" then return 1 end
    if name=="TASK::PLAY_ENTITY_SCRIPTED_ANIM" then frame.blend=buffer.readf32(b,0x20) end
end
local vise = {
    log=noop, joaat=hash, mm3_64=hash, native={call=native}, time={clock=function() return frame.t end},
    on_tick=function(fn) tick=fn end, on_unload=function(fn) unload=fn end,
    input={is_down=function() return false end,is_key_down=function() return frame.fire end,
           just_pressed=function(k) return (k=="F8" and frame.equip) or (k=="F9" and frame.camera) end},
    audio={listener=noop,playing=function() return true end,
           play_at=function(file,x,y,z,s)
               if s.near==1000 then oneShot(file,s.volume) end
               return file
           end,
           move=function(file,x,y) loopGain(file,1-y/100) end,
           stop=function(file) loopGain(file,0) end},
    ui={on_hud=function(fn) draw=fn end,viewport_size=function() return frame.w,frame.h end,
        draw_rect=hudRect,draw_line=hudLine}
}
