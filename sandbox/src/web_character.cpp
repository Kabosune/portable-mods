#include "web_mode.h"
#include <lua.h>
#include <cstring>
#include <string_view>
namespace sb {
namespace {
using ID=std::string_view;
int equivalent(ID id) {
    static constexpr struct { ID id; int clip; } actions[]={
        {"equip",SP_HOP_KNEE_UP},{"up1",SP_REACH_UP_LUNGE},{"up2",SP_REACH_UP_BOTH},
        {"down1",SP_REACH_UP_SIDE_WHIP},{"down2",SP_REACH_UP_KNEES_SNAP},{"castskid",SP_PUSH_OFF_REACH_UP},
        {"hang",SP_HANG_STILL},{"low",SP_HANG_TUCK_OPEN},{"wall",SP_WALL_SLAM},
        {"freefall",SP_DIVE_ARMS_AHEAD},{"fallinto",SP_FALL_SIDE_ON},{"fallloop",SP_FALL_SPREAD},
        {"rground",SP_LEAP_OFF_GROUND},{"r90",SP_FLIP_BACK_STRAIGHT},{"r90b",SP_FLIP_BACK_TWO_TWISTS},
        {"g90",SP_FLIP_BACK_DOUBLE_TUCK},{"r45",SP_LEAP_LONG_REACH},{"r45b",SP_FLIP_FRONT_SCISSOR},
        {"r45c",SP_FLIP_BACK_KICK_TUCK},{"g45b",SP_QUICK_BACK_TUCK},{"g45c",SP_QUICK_BACK_SPLIT},
        {"g45l",SP_CARTWHEEL_SPLIT},{"g45r",SP_BARREL_ROLL_FLAT},{"r0",SP_RECLINE_MIDAIR},
        {"g0",SP_QUICK_SIDE_TUCK},{"g0a",SP_QUICK_SCREW},{"g0b",SP_SPIN_SHOE_GRAB},
        {"rm45",SP_QUICK_FRONT_PIKE},{"gm45",SP_QUICK_BACK_TWIST},{"rm90",SP_AIR_RISE}
    };
    for (auto& a:actions) if (a.id==id) return a.clip;
    if (id.size()>=2 && (id[0]=='a'||id[0]=='b') && id[1]>='1' && id[1]<='5') {
        static constexpr int arc[][5]={{SP_HANG_ARCH_KICK,SP_HANG_LEG_FOLDED,SP_HANG_AIR_RUN,SP_HANG_LEGS_AHEAD,SP_HANG_TUCK_OPEN},
                                       {SP_HANG_SPLIT_LEAP,SP_HANG_ANKLE_ON_KNEE,SP_HANG_LEGS_AHEAD,SP_HANG_LEG_FOLDED,SP_HANG_STILL_BOTH}};
        return id.size()==3 ? (id[1]<'3'?SP_HANG_SPLIT_LEAP:SP_HANG_ARCH_KICK) : arc[id[0]=='b'][id[1]-'1'];
    }
    if (id.substr(0,2)=="gl" || id.substr(0,2)=="gr") return id.back()<'3'?SP_SLIDE_LOW:SP_RUN_BRAKE;
    if (id.size()>2 && id[1]=='_') return id.substr(2)=="back" || id.back()=='t'?SP_RUN_BRAKE:SP_SLIDE_LOW;
    return -1;
}
void set(float* dst,Vec3 v) { dst[0]=v.x;dst[1]=v.y;dst[2]=v.z; }
Vec3 get(lua_State* L,int index) {
    Vec3 v{};
    for (int i=0;i<3;++i) { lua_rawgeti(L,index,i+1); v[i]=float(lua_tonumber(L,-1)); lua_pop(L,1); }
    return v;
}
}
void WebActor::reset() {
    *this={};
    sp_skeleton_default(&skeleton,1.8f);
    sp_track_init(&track); sp_state_init(&state); courier_init(&courier);
}
Vec3 WebActor::bone(int id) const {
    auto* p=id<2?body.palm[1-id]:body.pos[id==2?SP_FOOT_L:SP_FOOT_R];
    return {p[0],p[1],p[2]};
}
void WebActor::animate(lua_State* L,float step) {
    Vec3 p=get(L,1), v=get(L,2), up=get(L,3), forward=get(L,4);
    const std::string id=lua_tostring(L,5);
    const float stamp=float(lua_tonumber(L,6)), phase=float(lua_tonumber(L,7));
    const float duration=float(lua_tonumber(L,8))*.001f, blend=float(lua_tonumber(L,9));
    const bool attached=lua_istable(L,10);
    const int hand=int(lua_tonumber(L,11));
    const float floor=float(lua_tonumber(L,12));
    if (playing!=id || stamp!=start) {
        playing=id; start=stamp;
        const int clip=equivalent(id);
        sp_clip_info_t info{};
        sp_clip_info(clip,&info);
        const bool mirrored=id.substr(0,2)=="f_" || id=="g45l" || id.find("left")!=std::string::npos || id.substr(0,2)=="gl" ||
                            (id.size()==3 && id[2]=='l');
        sp_track_play(&track,clip,blend,duration>0?info.seconds/duration:1,mirrored);
        if (track.count) track.layer[0].time=phase*info.seconds;
    }
    sp_track_step(&track,step);
    sp_input_t in{};
    in.layer=track.layer; in.layers=track.count;
    set(in.forward,forward); set(in.up,up); set(in.velocity,v);
    set(in.hips,p+Vec3{0,0,skeleton.offset[SP_HIPS][2]-1});
    sp_pose_t base{};
    courier_pose(&courier,&skeleton,in.velocity,floor<.12f,floor,step,&base);
    in.base=&base;
    if (floor<2) {
        in.solids=1; in.solid[0].pos[2]=p.z-1-floor; in.solid[0].normal[2]=1;
    }
    grip=std::clamp(grip+(attached?9.f:-12.f)*step,0.f,1.f);
    if (attached) {
        Vec3 target=get(L,10);
        set(in.look,target); in.look_weight=.55f;
        for (int i=0;i<=hand;++i) {
            auto& h=in.hand[1-i];
            Vec3 shoulder=p+up*.43f+normalize(cross(forward,up))*(i?-.19f:.19f);
            Vec3 dir=normalize(target-shoulder);
            h.kind=SP_HOLD_LINE; h.weight=grip;
            set(h.pos,shoulder+dir*.58f); set(h.dir,dir);
        }
    }
    sp_params_t params{}; sp_params_default(&params);
    sp_step(&params,&skeleton,&in,step,&state,&body);
    courier_scarf(&courier,&body,in.velocity,step);
}

// MIT sandbox rounded-cone tessellation from rope_body.cpp, kept private to this TU.
static void add_part(MeshData& m, const courier_part_t& p) {
    const Vec3 a{p.a[0], p.a[1], p.a[2]}, b{p.b[0], p.b[1], p.b[2]};
    Vec3 axis = b - a, x{p.side[0], p.side[1], p.side[2]};
    const float len = length(axis), wide = std::max(1.0f, std::fabs(p.flat));
    axis = len > 1e-5f ? axis / len : Vec3{0.0f, 0.0f, 1.0f};
    x = x - axis * dot(x, axis);
    if (length(x) < 0.05f) {
        const Vec3 other = std::fabs(axis.z) < 0.9f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
        x = cross(other, axis);
    }
    x = normalize(x);
    const Vec3 y = cross(axis, x);
    const int around = std::max(p.ra, p.rb) > 0.03f ? 12 : 6;
    static constexpr float kRing[6][2] = {{0.0f, -1.0f}, {0.7071f, -0.7071f}, {1.0f, 0.0f}, {1.0f, 0.0f}, {0.7071f, 0.7071f}, {0.0f, 1.0f}}; // out, along
    const auto first = static_cast<uint32_t>(m.vertices.size());
    for (int r = 0; r < 6; ++r) {
        const Vec3  mid = r < 3 ? a : b;
        const float radius = r < 3 ? p.ra : p.rb;
        for (int i = 0; i < around; ++i) {
            const float t = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(around), c = std::cos(t), s = std::sin(t);
            const Vec3 at = mid + (x * (c * wide) + y * s) * (radius * kRing[r][0]) + axis * (radius * kRing[r][1]);
            const Vec3 n = normalize((x * (c / wide) + y * s) * kRing[r][0] + axis * kRing[r][1]);
            m.vertices.push_back({{at.x, at.y, at.z}, {n.x, n.y, n.z}, {p.color[0], p.color[1], p.color[2]}, 0.0f});
        }
    }
    for (uint32_t r = 0; r + 1 < 6; ++r) {
        for (uint32_t i = 0; i < static_cast<uint32_t>(around); ++i) {
            const uint32_t j = (i + 1) % static_cast<uint32_t>(around), n = static_cast<uint32_t>(around);
            const uint32_t q[4] = {first + r * n + i, first + r * n + j, first + (r + 1) * n + j, first + (r + 1) * n + i};
            for (int k : {0, 1, 2, 0, 2, 3}) m.indices.push_back(q[k]);
        }
    }
}

void WebActor::mesh(MeshData& out) const {
    out.vertices.clear(); out.indices.clear();
    if (!state.ready) return;
    courier_part_t parts[COURIER_PARTS];
    const int count=courier_parts(&courier,&body,parts);
    for (int i=0;i<count;++i) add_part(out,parts[i]);
}
}
