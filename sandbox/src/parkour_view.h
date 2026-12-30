#pragma once

// Draws the parkour course: one streamed mesh for every piece, a sky that opens into a dark void, and the rope.
// Two draw calls plus the sky, no textures, so it stays cheap on phones and in the browser.

#include "gl_loader.h"
#include "parkour_mode.h"
#include "renderer.h"

#include <vector>

namespace sb {

// Fog runs out before PKG_AHEAD_M, so new pieces are never seen appearing.
inline constexpr float kParkourFogStart = 45.0f;
inline constexpr float kParkourFogEnd   = 125.0f;

struct ParkourView {
    void draw(const ParkourMode& mode, Vec3 eye, const CameraBasis& basis, float fovy_deg, float aspect,
              const std::vector<RenderBox>& marks, const std::vector<OrientedBeam>& beams, int vp_w, int vp_h);
    void shutdown();

private:
    struct Vertex {
        float pos[3];
        float normal[3];
        float color[3];
        float face[4]; // metres from the face centre, then the face's half size
        float style[2]; // surface style, clock when the piece appeared
    };
    struct Mesh {
        GLuint vao = 0, vbo = 0;
        int    count = 0;
    };

    bool init();
    void upload(Mesh& mesh, const std::vector<Vertex>& verts);
    static void add_box(std::vector<Vertex>& out, Vec3 c, Vec3 half, Vec3 r, Vec3 f, Vec3 u, Vec3 color, float style, float born);

    GLuint   scene_ = 0, sky_ = 0, empty_vao_ = 0;
    Mesh     course_, moving_;
    uint32_t version_ = 0xFFFFFFFFu;
    bool     failed_ = false;
    std::vector<Vertex> scratch_;
};

} // namespace sb
