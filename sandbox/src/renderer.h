#pragma once

#include "gl_loader.h"
#include "gym_map.h"
#include "player_rig.h"
#include "math_types.h"
#include "range_common.h"
#include "range_discs.h"

#include <string>
#include <vector>

namespace sb {

struct TracerBeam {
    Vec3  start;
    Vec3  end;
    bool  hit_target = false;
    float time_left  = 0.0f;
    float max_time   = 0.14f;
    bool  is_enemy   = false;
};

// Arbitrarily-pitched 3D solid beam rendered with unit_box_mesh_ (100% WebGL 2 & Desktop GL 3.3 safe,
// independent of glLineWidth limits). Used for the Pathfinder grapple rope and debug vectors.
struct OrientedBeam {
    Vec3  start{};
    Vec3  end{};
    float radius   = 0.025f;
    Vec3  color{0.25f, 0.94f, 1.0f};
    float emissive = 0.85f;
};

// A soft round cloud that always faces the camera: fire, smoke, glow. glow 1 = adds light, 0 = covers what is behind
struct RenderPuff {
    Vec3  center{};
    float radius = 0.5f;
    Vec3  color{1.0f, 1.0f, 1.0f};
    float alpha  = 0.5f;
    float glow   = 0.0f;
};

// One of the meshes given to Renderer::load_props, put somewhere in the world.
struct RenderProp {
    int   mesh = 0;
    Mat4  model{};
    Vec3  tint{1.0f, 1.0f, 1.0f};
    float emissive = 0.0f;
};

// Camera-space hip resting position of the viewmodel origin (+X right, +Y up, -Z forward)
inline constexpr float kViewmodelHipBase[3] = {0.19f, -0.17f, -0.05f};

struct ViewmodelRenderParams {
    Vec3  pos_offset_cam{}; // Camera-space offset (+X right, +Y up, -Z forward) from fa_compute_ads_sight_pose
    float rot_yaw_deg        = 0.0f;
    float rot_pitch_deg      = 0.0f;
    float ads_amount         = 0.0f;
    float recoil_kick        = 0.0f;
    float view_roll_deg      = 0.0f; // the whole weapon, about the middle of the view (+ = clockwise)
    float recoil_roll_deg    = 0.0f;
    float muzzle_flash       = 0.0f; // 0..1 brief flash intensity
    float muzzle_flash_angle = 0.0f; // radians around barrel axis
    float viewmodel_fovy_deg = 54.0f;
    int   weapon             = 0;        // 0 auto rifle, 1 battle rifle, 2 sniper, 3 shotgun, 4 SMG, 5 pistol, 6 rifle, 7 machine gun, 8 shotgun, 9 sniper, 10 Charge Rifle (placeholders)
    int   tint               = -1;       // 0.. = color of a mods/pilot-guns weapon
    float glow               = 0.0f;     // 0..1: charging, or hot
    bool  turn_bolt          = false;    // has the sniper's bolt
    float muzzle_z           = -0.605f;  // muzzle flash position along the barrel
    // Bolt-action cycle (sniper): handle lift 0..1, bolt pulled back 0..1, ready glint 0..1
    float bolt_lift          = 0.0f;
    float bolt_travel        = 0.0f;
    float bolt_ready_glint   = 0.0f;
};

struct DroneRenderParams {
    bool  visible = false;
    Vec3  position{};
    float rotation_quat[4] = {0, 0, 0, 1};
    Vec3  motor_pos[4]{};
    float prop_angle_rad[4] = {0, 0, 0, 0};
    bool  prop_broken[4]    = {false, false, false, false};
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    bool init(const MeshData& gym_mesh);
    void shutdown();

    void ensure_fbo(int width, int height);
    GLuint fbo_handle() const { return fbo_; }
    GLuint fbo_color_tex() const { return fbo_tex_; }
    int    fbo_width() const { return fbo_w_; }
    int    fbo_height() const { return fbo_h_; }

    // Render 3D gym, dynamic targets, tracers, and optional drone mesh to currently bound framebuffer
    void render_world(
        const Mat4& view,
        const Mat4& proj,
        Vec3 eye_pos,
        const std::vector<RangeTarget>& targets,
        const std::vector<TracerBeam>& tracers,
        const DroneRenderParams& drone,
        int vp_w,
        int vp_h,
        const std::vector<RenderBox>* extra_boxes = nullptr,  // Yaw-oriented dynamic boxes (strafe dummy, drill targets, course gates)
        const std::vector<RenderDisc>* discs = nullptr, bool tower = false,
        const std::vector<OrientedBeam>* beams = nullptr);    // 3D solid oriented beams (grapple rope, debug vectors)

    // Separate depth-cleared first-person weapon viewmodel pass with independent viewmodel FOV
    void render_viewmodel(const ViewmodelRenderParams& vm, int vp_w, int vp_h);

    // Blit offscreen FBO to default framebuffer (used when FPV video shader is not active)
    void blit_fbo_to_screen(int fb_w, int fb_h);

    // "ASCII mode :3": draw the offscreen FBO to the default framebuffer as tinted ASCII glyphs.
    // Shader + glyph atlas are created on first use, so the pass costs nothing while the mode is off.
    void render_ascii_to_screen(int fb_w, int fb_h, int cell_px, bool edges);

    // Save current front/back framebuffer as an uncompressed PNG file (zero external deps)
    static bool save_png_screenshot(const std::string& path, int width, int height);

    // Hornet V4 player model (embedded GLB). False when it failed to load: callers draw the box placeholder.
    bool has_player_model() const { return player_mesh_.index_count > 0; }
    // Drawn by the next render_world when visible (set per frame).
    ActorPose actor{};
    // World-space mesh that changes every frame (Rope Swing character). Drawn when set (per frame).
    const MeshData* moving_mesh = nullptr;
    // The same, but the world shows through it (lesson ghosts). It hides its own far side.
    const MeshData* see_through_mesh = nullptr;
    // Meshes that stay on the GPU, and where to draw them (Maneuver Gear dummies). Drawn when set (per frame).
    const std::vector<RenderProp>* props = nullptr;
    // Soft clouds over everything else in the world. Drawn when set (per frame), sorted here.
    const std::vector<RenderPuff>* puffs = nullptr;
    bool has_props() const { return !prop_gpu_.empty(); }
    void load_props(const std::vector<MeshData>& meshes);

private:
    struct GpuMesh {
        GLuint   vao = 0;
        GLuint   vbo = 0;
        GLuint   ebo = 0;
        uint32_t index_count = 0;

        void upload(const MeshData& data, GLenum usage = GL_STATIC_DRAW);
        void draw() const;
        void destroy();
    };

    GLuint scene_prog_ = 0;
    GLuint line_prog_  = 0;
    GLuint blit_prog_  = 0;
    GLuint ascii_prog_ = 0;
    GLuint glyph_tex_  = 0;
    bool   ascii_init_failed_ = false;
    GLuint empty_vao_  = 0;

    void draw_puffs(const Mat4& vp, const Mat4& view);
    GLuint puff_prog_  = 0;
    GLuint puff_vao_   = 0;
    GLuint puff_vbo_   = 0;

    GLuint line_vao_   = 0;
    GLuint line_vbo_   = 0;

    GLuint fbo_        = 0;
    GLuint fbo_tex_    = 0;
    GLuint fbo_depth_  = 0;
    int    fbo_w_      = 0;
    int    fbo_h_      = 0;

    GpuMesh gym_mesh_;
    GpuMesh unit_box_mesh_;
    GpuMesh weapon_mesh_;
    GpuMesh pilot_gun_mesh_[8]; // one per class of mods/pilot-guns, and the Charge Rifle
    GpuMesh battle_rifle_mesh_;
    GpuMesh sniper_mesh_;
    GpuMesh sniper_bolt_mesh_;
    GpuMesh clay_disc_mesh_;
    GpuMesh shotgun_mesh_;
    GpuMesh shotgun_pump_mesh_;
    GpuMesh muzzle_flash_mesh_;
    GpuMesh drone_body_mesh_;
    GpuMesh drone_prop_mesh_;
    GpuMesh player_mesh_;
    GpuMesh moving_gpu_;
    std::vector<GpuMesh> prop_gpu_;
#if SB_WITH_POGO
    PlayerRig player_rig_;
#endif
};

} // namespace sb
