#pragma once
#include "../../mods/web-swing-inbox/core/web_swing.h"
#include "../../mods/swing-poses/courier/courier.h"
#include "physics_world.h"
#include <atomic>
#include <string>

struct lua_State;
namespace sb {
struct WebAudio {
    // Synthesized effects only. The audio callback owns oscillator and noise history.
    std::atomic<float> gain[8]{};
    std::atomic<float> event[6]{};
    std::atomic<bool> muted{false};
    float env[6]{}, phase[6]{}, filter[8]{};
    unsigned noise = 81;
    void stop();
    void mix(float* pcm, int frames, int rate);
};

struct WebActor {
    sp_skeleton_t skeleton{};
    sp_state_t state{};
    sp_track_t track{};
    sp_output_t body{};
    courier_t courier{};
    std::string playing;
    float start = -1, grip = 0;
    void reset();
    void animate(lua_State* L, float dt);
    Vec3 bone(int id) const;
    void mesh(MeshData& out) const;
};

struct WebMode {
    bool active = false, camera = true, switchCamera = false, switchEquip = false;
    bool enabled = true, held = false, tow = false, calm = false, reference = false;
    bool vehicle = true, female = false;
    float water = 0;
    bool ladder = false, dead = false, riding = false, dive = false;
    webs::Settings settings;
    struct { bool attached = false; Vec3 velocity{}, anchor{}; float remaining=0, radius=0; } flight;
    RaycastHit target;
    WebActor actor;
    WebAudio audio;
    struct Line { Vec3 a,b; float width; Vec3 color; };
    struct Puff { Vec3 p,v; float life, size, shade; };
    std::vector<Line> lines;
    std::vector<Puff> dust;
    struct Mark { float x,y,u,v,alpha,width; bool rect; };
    std::vector<Mark> marks;
    MeshData character;
    Vec3 feet{}, eye{}, return_feet{}, car{}, carVel{};
    float return_yaw=0, return_pitch=0, fov=50, arc=0, dt=0;
    double time=0;
    std::string mode, clip, error;
    PhysicsWorld* world=nullptr;
    lua_State* vm=nullptr;

    ~WebMode();
    void close();
    void reset_settings() { settings={}; vehicle=true; female=false; camera=true; switchCamera=false; }
    void reset(PhysicsWorld& physics, Vec3 spawn);
    void step(PhysicsWorld& physics, float frame_dt, CameraBasis basis, float x, float y, bool fire, bool jump);
    void paint(int width,int height);
    bool verify_defaults();
    static const char* notices();
};
}
