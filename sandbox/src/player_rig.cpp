#include "player_rig.h"
#include "player_model.h"
#include "../third_party/cgltf/cgltf.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sb {
PlayerRig::~PlayerRig() { cgltf_free(data); }

bool PlayerRig::load() {
    cgltf_free(data);
    data=nullptr;
    mesh={};
    bind.clear();
    cgltf_options options{};
    if (cgltf_parse(&options,sb_hornet_glb,sb_hornet_glb_size,&data)!=cgltf_result_success ||
        cgltf_load_buffers(&options,data,nullptr)!=cgltf_result_success ||
        cgltf_validate(data)!=cgltf_result_success || data->skins_count!=1 || data->meshes_count!=1)
        return false;
    auto& skin=data->skins[0];
    if (skin.joints_count!=14 || !skin.inverse_bind_matrices) return false;
    inverse.resize(skin.joints_count);
    palette.resize(skin.joints_count);
    for (unsigned i=0;i<skin.joints_count;++i)
        cgltf_accessor_read_float(skin.inverse_bind_matrices,i,inverse[i].m,16);

    const char* names[]={"Idle","PogoDive","PogoMiss","ReboundTuck","ReboundLayout",
                         "ReboundWheel","Backflip","PogoDive"};
    for (unsigned i=0;i<8;++i) {
        unsigned j=0;
        for (;j<data->animations_count;++j)
            if (data->animations[j].name && !std::strcmp(names[i],data->animations[j].name)) break;
        if (j==data->animations_count || data->animations[j].channels_count!=42) return false;
        clips[i]=j;
    }
    auto& source=data->meshes[0];
    for (unsigned p=0;p<source.primitives_count;++p) {
        const auto& pr=source.primitives[p];
        auto attribute=[&](cgltf_attribute_type kind)->cgltf_accessor* {
            for (unsigned a=0;a<pr.attributes_count;++a)
                if (pr.attributes[a].type==kind) return pr.attributes[a].data;
            return nullptr;
        };
        auto pos=attribute(cgltf_attribute_type_position), normal=attribute(cgltf_attribute_type_normal);
        auto joints=attribute(cgltf_attribute_type_joints), weights=attribute(cgltf_attribute_type_weights);
        if (!pos || !normal || !joints || !weights || !pr.indices || !pr.material) return false;
        const auto offset=bind.size();
        GymVertex vertex{};
        for (int a=0;a<3;++a) {
            float c=pr.material->pbr_metallic_roughness.base_color_factor[a];
            vertex.color[a]=c<=.0031308f ? 12.92f*c : 1.055f*std::pow(c,1/2.4f)-.055f;
        }
        for (unsigned i=0;i<pos->count;++i) {
            Bind b{};
            cgltf_accessor_read_float(pos,i,b.p,3);
            cgltf_accessor_read_float(normal,i,b.n,3);
            cgltf_accessor_read_float(weights,i,b.weights,4);
            cgltf_accessor_read_uint(joints,i,b.joints,4);
            for (auto idx:b.joints) if (idx>=skin.joints_count) return false;
            bind.push_back(b);
            mesh.vertices.push_back(vertex);
        }
        for (unsigned i=0;i<pr.indices->count;++i)
            mesh.indices.push_back(offset+cgltf_accessor_read_index(pr.indices,i));
    }
    pose({});
    return !mesh.indices.empty();
}

// Shortest-arc normalized quaternion interpolation between sampled keys.
static void mix_track(float* a,const float* b,int n,float t) {
    if (n==4) {
        float dot=0;
        for (int j=0;j<4;++j) dot+=a[j]*b[j];
        float norm=0;
        for (int j=0;j<4;++j) {
            a[j]=a[j]*(1-t)+b[j]*(dot<0 ? -t : t);
            norm+=a[j]*a[j];
        }
        for (int j=0;j<4;++j) a[j]/=std::sqrt(norm);
    } else for (int j=0;j<n;++j) a[j]+=(b[j]-a[j])*t;
}

void PlayerRig::sample(PlayerMotion::Clip clip,float time,float blend) {
    auto& anim=data->animations[clips[clip]];
    if (clip==PlayerMotion::Air) time=0;
    for (unsigned i=0;i<anim.channels_count;++i) {
        auto& ch=anim.channels[i];
        auto& node=*ch.target_node;
        auto& track=*ch.sampler;
        auto key=[&](unsigned k) {
            float t=0;
            cgltf_accessor_read_float(track.input,k,&t,1);
            return t;
        };
        unsigned k=0;
        while (k+1<track.input->count && key(k+1)<=time) ++k;
        bool rotate=ch.target_path==cgltf_animation_path_type_rotation;
        float* dst=rotate ? node.rotation :
            ch.target_path==cgltf_animation_path_type_translation ? node.translation : node.scale;
        int n=rotate ? 4 : 3;
        float a[4],b[4];
        cgltf_accessor_read_float(track.output,k,a,n);
        if (k+1<track.input->count) {
            cgltf_accessor_read_float(track.output,k+1,b,n);
            mix_track(a,b,n,std::clamp((time-key(k))/(key(k+1)-key(k)),0.f,1.f));
        }
        if (blend>=1) std::memcpy(dst,a,n*sizeof(float));
        else mix_track(dst,a,n,blend);
    }
}

void PlayerRig::pose(const PlayerMotion& motion) {
    float blend=motion.clip==PlayerMotion::Dive ? std::min(1.f,motion.time*24) : 1;
    if (blend<1) sample(motion.previous,motion.previousTime,1);
    sample(motion.clip,motion.time,blend);
    for (unsigned i=0;i<palette.size();++i) {
        Mat4 world;
        cgltf_node_transform_world(data->skins[0].joints[i],world.m);
        palette[i]=mat4_mul(world,inverse[i]);
    }
    // Bind-pose sole and crown, fixed across all poses. glTF Y-up to sandbox Z-up.
    constexpr float scale=1.8f/(3.4123912f-.00876662f);
    for (unsigned i=0;i<bind.size();++i) {
        auto& v=mesh.vertices[i];
        const auto& src=bind[i];
        float p[3]{},n[3]{};
        for (int j=0;j<4;++j) {
            float w=src.weights[j];
            if (w==0) continue;
            auto m=palette[src.joints[j]].m;
            for (int a=0;a<3;++a) {
                p[a]+=w*(m[a]*src.p[0]+m[a+4]*src.p[1]+m[a+8]*src.p[2]+m[a+12]);
                n[a]+=w*(m[a]*src.n[0]+m[a+4]*src.n[1]+m[a+8]*src.n[2]);
            }
        }
        v.pos[0]=-p[0]*scale;
        v.pos[1]=p[2]*scale;
        v.pos[2]=(p[1]-.00876662f)*scale;
        float inv=1/std::max(.00001f,std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]));
        v.normal[0]=-n[0]*inv;
        v.normal[1]=n[2]*inv;
        v.normal[2]=n[1]*inv;
    }
}
} // namespace sb
