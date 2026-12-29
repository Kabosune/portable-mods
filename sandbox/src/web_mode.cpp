#include "web_mode.h"
#include <lua.h>
#include <luacode.h>
#include <cstdlib>
#include <lualib.h>
#include <cstdio>
#include <cstring>

namespace sb {
namespace {
#include "web_script.inc"
// Compile the bundled source once, then load a fresh instance on each mode reset.
const std::string& bytecode() {
    static const std::string program=[] {
        size_t size=0;
        char* data=luau_compile(reinterpret_cast<const char*>(scriptBytes),sizeof scriptBytes,nullptr,&size);
        std::string result(data,size);
        std::free(data);
        return result;
    }();
    return program;
}
WebMode& host(lua_State* L) { return *static_cast<WebMode*>(lua_getthreaddata(L)); }
float num(lua_State* L,int i) { return float(lua_tonumber(L,i)); }
Vec3 vec(lua_State* L,int i) {
    Vec3 v{};
    if (lua_istable(L,i)) for (int k=0;k<3;++k) {
        lua_rawgeti(L,i,k+1); v[k]=num(L,-1); lua_pop(L,1);
    }
    return v;
}
void push(lua_State* L,Vec3 v) {
    lua_createtable(L,3,0);
    for (int k=0;k<3;++k) { lua_pushnumber(L,v[k]); lua_rawseti(L,-2,k+1); }
}
void put(lua_State* L,const char* key,Vec3 v) { push(L,v); lua_setfield(L,-2,key); }
void put(lua_State* L,const char* key,double n) { lua_pushnumber(L,n); lua_setfield(L,-2,key); }
void flag(lua_State* L,const char* key,bool v) { lua_pushboolean(L,v); lua_setfield(L,-2,key); }
Vec3 vectorField(lua_State* L,const char* k) { lua_getfield(L,-1,k); Vec3 v=vec(L,-1); lua_pop(L,1); return v; }
float scalar(lua_State* L,const char* k) { lua_getfield(L,-1,k); float v=num(L,-1); lua_pop(L,1); return v; }
bool boolean(lua_State* L,const char* k) { lua_getfield(L,-1,k); bool v=lua_toboolean(L,-1); lua_pop(L,1); return v; }
std::string label(lua_State* L,const char* k) {
    lua_getfield(L,-1,k); const char* s=lua_tostring(L,-1); std::string v=s?s:""; lua_pop(L,1); return v;
}
bool invoke(lua_State* L,int args,int results) {
    if (lua_pcall(L,args,results,0)==0) return true;
    host(L).error=lua_tostring(L,-1);
    std::fprintf(stderr,"Web Swing Luau: %s\n",host(L).error.c_str());
    lua_settop(L,0); return false;
}

// The traffic surrogate shares the same segment tests as city geometry.
int ray(lua_State* L) {
    WebMode& w=host(L);
    Vec3 a=vec(L,1), line=vec(L,2)-a;
    float far=length(line);
    if (far<1e-6f) return 0;
    Vec3 d=line/far;
    auto hit=w.world->raycast_world(a,d,far);
    bool vehicle=false;
    if (w.vehicle) {
        Vec3 half{1,2.2f,.85f}, off=a-w.car, normal{};
        float t=0, stop=hit.hit?hit.distance:far;
        for (int i=0;i<3;++i) {
            if (std::abs(d[i])<1e-6f) {
                if (std::abs(off[i])>half[i]) stop=-1;
                continue;
            }
            float lo=(-half[i]-off[i])/d[i], hi=(half[i]-off[i])/d[i];
            if (lo>hi) std::swap(lo,hi);
            if (lo>t) { t=lo; normal={}; normal[i]=d[i]>0?-1.f:1.f; }
            stop=std::min(stop,hi);
        }
        if (t>0 && t<=stop) { vehicle=true; hit={true,t,a+d*t,normal}; }
    }
    if (!hit.hit) return 0;
    push(L,hit.point); push(L,hit.normal); lua_pushnumber(L,hit.distance);
    if (vehicle) lua_pushinteger(L,3); else lua_pushnil(L);
    return 4;
}
int burst(lua_State* L) {
    auto& w=host(L);
    for (int i=0;i<9 && w.dust.size()<160;i++) {
        float a=i*2.4f;
        Vec3 v=vec(L,2)+Vec3{std::sin(a),std::cos(a),.13f*i};
        w.dust.push_back({vec(L,1),v*num(L,3)*2,.34f,.055f*num(L,3),num(L,4)});
    }
    return 0;
}
int fan(lua_State* L) {
    auto& w=host(L); Vec3 a=vec(L,1),d=vec(L,2);
    Vec3 u=normalize(cross(d,std::abs(d.z)>.9f?Vec3{1,0,0}:Vec3{0,0,1})),v=cross(d,u);
    for (int i=0;i<7;++i) {
        float theta=i*2*kPi/7;
        w.lines.push_back({a+d*.44f,a+(u*std::cos(theta)+v*std::sin(theta))*.29f,.012f,{.85f,.94f,1}});
    }
    return 0;
}
int mark(lua_State* L,bool rect) {
    host(L).marks.push_back({num(L,1),num(L,2),num(L,3),num(L,4),num(L,8),num(L,9),rect});
    return 0;
}
int sound(lua_State* L,bool loop) {
    auto& a=host(L).audio;
    const char* file=lua_tostring(L,1);
    static const char* names[]={"VerticalAngle","HorizontalAngle","Rope_Stress","SwingSpeed","LowestPoint","Layer01","Layer02","Debris",
                                "Fire_","Swing_Start","CannotFire","Equip","Land","Collision"};
    for (int i=loop?0:8;i<(loop?8:14);++i) if (std::strstr(file,names[i]) && !(i==8 && std::strstr(file,"Cannot"))) {
        if (loop) a.gain[i]=num(L,2)*.35f;
        else a.event[i-8]=num(L,2);
        break;
    }
    return 0;
}
}

void WebAudio::stop() {
    for (auto& g:gain) g=0;
    for (auto& e:event) e=0;
}
void WebAudio::mix(float* pcm,int frames,int rate) {
    float weights[8], decay[6];
    bool active=false;
    for (int i=0;i<8;++i) { weights[i]=gain[i]; active|=weights[i]>0; }
    for (int i=0;i<6;++i) {
        float next=event[i].exchange(0);
        if (next>0) { env[i]=next; phase[i]=0; }
        decay[i]=std::exp(-(i==1?6.f:16.f)/rate);
        active|=env[i]>.0001f;
    }
    if (!active) return;
    constexpr float pitch[]={920,135,165,440,260,80};
    constexpr float cutoff[]={.025f,.06f,.14f,.045f,.012f,.35f,.19f,.61f};
    for (int j=0;j<frames;++j) {
        noise=1664525u*noise+1013904223u;
        float white=float(noise>>8)/8388608.f-1, sum=0;
        for (int i=0;i<8;++i) {
            filter[i]+=cutoff[i]*(white-filter[i]);
            sum+=weights[i]*filter[i];
        }
        for (int i=0;i<6;++i) if (env[i]>.0001f) {
            env[i]*=decay[i]; phase[i]+=2*kPi*pitch[i]*(.42f+4*env[i])/rate;
            sum+=env[i]*(std::sin(phase[i])*.62f+white*.38f);
        }
        if (!muted) { pcm[2*j]+=.36f*sum; pcm[2*j+1]+=.36f*sum; }
    }
}
const char* WebMode::notices() { return webNotices; }
WebMode::~WebMode() { close(); }
void WebMode::close() {
    if (vm) { lua_getglobal(vm,"finish"); if (lua_isfunction(vm,-1)) invoke(vm,0,0); lua_close(vm); vm=nullptr; }
    audio.stop();
}
void WebMode::reset(PhysicsWorld& physics,Vec3 spawn) {
    close(); world=&physics; feet=spawn; physics.teleport_player(feet);
    actor.reset(); lines.clear(); dust.clear(); marks.clear(); error.clear();
    flight={}; time=0; target={}; eye=feet+Vec3{0,-4,2}; fov=50; mode="ready"; clip.clear();
    held=tow=calm=false; enabled=true; switchEquip=true; switchCamera=false;
    vm=luaL_newstate(); auto* L=vm; luaL_openlibs(L); lua_setthreaddata(L,this);
    auto bind=[&](const char* name,lua_CFunction fn){lua_pushcfunction(L,fn,name);lua_setglobal(L,name);};
    bind("worldRay",ray); bind("particle",burst); bind("fan",fan);
    bind("oneShot",[](lua_State* l){return sound(l,false);});
    bind("loopGain",[](lua_State* l){return sound(l,true);});
    bind("hudRect",[](lua_State* l){return mark(l,true);});
    bind("hudLine",[](lua_State* l){return mark(l,false);});
    bind("animate",[](lua_State* l){host(l).actor.animate(l,host(l).dt);return 0;});
    bind("bone",[](lua_State* l){
        Vec3 v=host(l).actor.bone(int(num(l,1)));
        for(int i=0;i<3;++i) lua_pushnumber(l,v[i]);
        return 3;
    });
    bind("strand",[](lua_State* l){
        host(l).lines.push_back({vec(l,2),vec(l,3),.018f,{.91f,.96f,1}});
        return 0;
    });
    luaL_sandbox(L); luaL_sandboxthread(L);
    if (luau_load(L,"web-shooters",bytecode().data(),bytecode().size(),0)!=0) {
        error=lua_tostring(L,-1); std::fprintf(stderr,"%s\n",error.c_str()); return;
    }
    invoke(L,0,0);
}

bool WebMode::verify_defaults() {
    if (!vm || !error.empty()) return false;
    lua_getglobal(vm,"sourceDefaults"); if (!invoke(vm,0,1)) return false;
    bool ok=true;
    for (auto& c:webs::controls) {
        float value=scalar(vm,c.key+4);
        if (value!=webs::Settings{}.*c.field || value<c.low || value>c.high) {
            std::fprintf(stderr,"%s differs: %g\n",c.key,value); ok=false;
        }
    }
    lua_pop(vm,1); return ok;
}

void WebMode::step(PhysicsWorld& physics,float frame_dt,CameraBasis basis,float x,float y,bool fire,bool jump) {
    auto* L=vm;
    if (!L || !error.empty() || frame_dt<=0) return;
    dt=std::clamp(frame_dt,1.f/240,.1f); time+=frame_dt;
    lines.clear();
    for (auto& p:dust) { p.p=p.p+p.v*dt; p.life-=dt; p.v.z-=dt*4; }
    dust.erase(std::remove_if(dust.begin(),dust.end(),[](const Puff& p){return p.life<=0;}),dust.end());
    // One vehicle on the clear avenue, at 12 m/s. The wrap exercises the lost-vehicle path.
    car={3,-1270+float(std::fmod(time*12,790.)),.87f}; carVel={0,12,0};
    const Vec3 forward{-basis.right.y,basis.right.x,0}, pos=feet+Vec3{0,0,1};
    const auto floor=physics.raycast_world(pos,{0,0,-1},70);
    const float g=floor.hit?floor.distance-1:99;
    Vec3 pivot=pos+Vec3{0,0,.74f}+basis.right*.48f;
    const auto obstruction=physics.raycast_world(pivot,-basis.forward,4.8f);
    const Vec3 base=pivot-basis.forward*(obstruction.hit?std::max(.3f,obstruction.distance-.25f):4.55f);
    lua_getglobal(L,"advance"); lua_createtable(L,0,24);
    put(L,"t",time); put(L,"pos",pos); put(L,"vel",flight.velocity); put(L,"eye",base);
    put(L,"pitch",std::asin(std::clamp(basis.forward.z,-1.f,1.f))); put(L,"yaw",std::atan2(-forward.x,forward.y));
    put(L,"fov",50); put(L,"x",x); put(L,"y",y); put(L,"ground",g);
    put(L,"car",car); put(L,"carVel",carVel); put(L,"water",water);
    if (switchCamera) camera=!camera;
    flag(L,"dynamic",camera);
    flag(L,"jump",jump); flag(L,"fire",fire); flag(L,"camera",switchCamera); flag(L,"equip",switchEquip);
    flag(L,"vehicle",vehicle); flag(L,"female",female); flag(L,"ladder",ladder); flag(L,"riding",riding);
    flag(L,"dead",dead); flag(L,"dive",dive);
    switchCamera=switchEquip=false;
    if (!reference) {
        lua_createtable(L,0,int(std::size(webs::controls)));
        const webs::Settings defaults{};
        for (auto& c:webs::controls)
            if (settings.*c.field!=defaults.*c.field) put(L,c.key+4,settings.*c.field);
        lua_setfield(L,-2,"settings");
    }
    if (!invoke(L,1,1)) return;
    bool wasHeld=held;
    held=boolean(L,"held"); enabled=boolean(L,"on"); camera=boolean(L,"camera");
    mode=label(L,"mode"); clip=label(L,"clip"); tow=boolean(L,"tow"); calm=boolean(L,"calm");
    flight.attached=mode=="swing"; flight.anchor=vectorField(L,"anchor");
    flight.radius=scalar(L,"radius"); flight.remaining=scalar(L,"remaining"); arc=scalar(L,"arc");
    target.hit=boolean(L,"aim"); target.point=vectorField(L,"aim");
    eye=vectorField(L,"eye"); fov=scalar(L,"fov");
    if (held || wasHeld) {
        feet=vectorField(L,"pos")-Vec3{0,0,1}; flight.velocity=vectorField(L,"vel");
        physics.teleport_player(feet);
    } else {
        Vec3 wish=forward*y+basis.right*x;
        wish=wish/std::max(1.f,length(wish));
        Vec3 v=flight.velocity;
        if (g<.09f && v.z<=0) { v=wish*6; v.z=jump?6:0; }
        else { v=v+wish*(8*dt); v.z-=18*dt; }
        auto result=physics.step_character(v,dt,false,v.z>0,g>.1f);
        feet=result.feet_pos; flight.velocity=result.velocity;
        if (result.on_ground && flight.velocity.z<0) flight.velocity.z=0;
    }
    lua_pop(L,1);
}
void WebMode::paint(int width,int height) {
    marks.clear(); if (!vm || !error.empty()) return;
    lua_getglobal(vm,"paint"); lua_pushinteger(vm,width); lua_pushinteger(vm,height); invoke(vm,2,0);
}
}
