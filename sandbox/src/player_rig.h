#pragma once
#include "gym_map.h"
#include "player_motion.h"

struct cgltf_data;
namespace sb {
// Indexed, rigid-joint TRS skin for the embedded V4 model.
class PlayerRig {
    struct Bind {
        float p[3], n[3], weights[4];
        unsigned joints[4];
    };
    cgltf_data* data=nullptr;
    std::vector<Bind> bind;
    std::vector<Mat4> inverse, palette;
    unsigned clips[8]{};
    void sample(PlayerMotion::Clip clip,float time,float blend);
public:
    MeshData mesh;
    PlayerRig()=default;
    PlayerRig(const PlayerRig&)=delete;
    PlayerRig& operator=(const PlayerRig&)=delete;
    ~PlayerRig();
    bool load();
    void pose(const PlayerMotion& motion);
};
} // namespace sb
