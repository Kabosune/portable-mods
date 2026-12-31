#include "renderer.h"
#include "ascii_glyphs.h"
#include "weapons.h"
#include "shader_preamble.h"
#include "player_model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[renderer] Shader compile error: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link_program(const char* vs_body, const char* fs_body) {
    const ShaderTarget target = default_shader_target();
    const std::string vs_src = build_shader_source(target, ShaderStage::Vertex, vs_body);
    const std::string fs_src = build_shader_source(target, ShaderStage::Fragment, fs_body);

    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src.c_str());
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src.c_str());
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[renderer] Program link error: %s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

void Renderer::GpuMesh::upload(const MeshData& data, GLenum usage) {
    if (usage != GL_STREAM_DRAW) destroy();
    if (data.vertices.empty() || data.indices.empty()) return;

    if (!vao) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
    }

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.vertices.size() * sizeof(GymVertex)),
                 data.vertices.data(), usage);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.indices.size() * sizeof(uint32_t)),
                 data.indices.data(), usage);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GymVertex), reinterpret_cast<void*>(offsetof(GymVertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GymVertex), reinterpret_cast<void*>(offsetof(GymVertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GymVertex), reinterpret_cast<void*>(offsetof(GymVertex, color)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(GymVertex), reinterpret_cast<void*>(offsetof(GymVertex, grid_scale)));

    glBindVertexArray(0);
    index_count = static_cast<uint32_t>(data.indices.size());
}

void Renderer::GpuMesh::draw() const {
    if (!vao || index_count == 0) return;
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(index_count), GL_UNSIGNED_INT, nullptr);
}

void Renderer::GpuMesh::destroy() {
    if (ebo) glDeleteBuffers(1, &ebo);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = vbo = ebo = 0;
    index_count = 0;
}

Renderer::~Renderer() {
    shutdown();
}

static MeshData build_weapon_viewmodel_mesh() {
    // Built in camera space (+X right, +Y up, -Z forward)
    MeshData m{};
    const Vec3 gun_dark{0.16f, 0.18f, 0.21f};
    const Vec3 gun_mid{0.28f, 0.31f, 0.36f};
    const Vec3 accent{0.92f, 0.48f, 0.14f};
    const Vec3 sight_glow{0.18f, 0.96f, 0.56f};

    // Receiver body
    m.add_box({0.0f, -0.02f, -0.26f}, {0.028f, 0.038f, 0.14f}, gun_dark);
    // Upper slide / rail
    m.add_box({0.0f,  0.024f, -0.2715f}, {0.024f, 0.014f, 0.1485f}, gun_mid); // rear face 1.5 mm ahead of the receiver's (no coplanar faces)
    // Barrel shroud + muzzle tip
    m.add_box({0.0f,  0.012f, -0.48f}, {0.014f, 0.014f, 0.09f}, gun_dark);
    m.add_box({0.0f,  0.012f, -0.58f}, {0.017f, 0.017f, 0.018f}, accent);
    // Magazine / grip
    m.add_box({0.0f, -0.085f, -0.18f}, {0.020f, 0.052f, 0.032f}, gun_mid);
    // Iron sights (rear notch + glowing front post aligned with Y=0.048)
    m.add_box({-0.015f, 0.046f, -0.14f}, {0.005f, 0.011f, 0.010f}, gun_dark);
    m.add_box({ 0.015f, 0.046f, -0.14f}, {0.005f, 0.011f, 0.010f}, gun_dark);
    m.add_box({ 0.000f, 0.049f, -0.54f}, {0.004f, 0.012f, 0.006f}, sight_glow);
    return m;
}

// Placeholder shapes for the mods/pilot-guns classes, in near-white so each gun can be tinted.
// Sight line Y = 0.061 with the front post tip on it. Boxes never share a face.
static MeshData build_pilot_gun_mesh(int gun_class) {
    MeshData m{};
    const Vec3 body{0.62f, 0.64f, 0.68f};
    const Vec3 dark{0.24f, 0.25f, 0.28f};
    const Vec3 glow{0.30f, 1.00f, 0.80f};
    float front = -0.50f, rear = -0.13f;
    if (gun_class == 1) {        // pistol: slide, frame, grip
        front = -0.38f;
        rear = -0.16f;
        m.add_box({0.0f,  0.018f, -0.27f}, {0.016f, 0.020f, 0.135f}, body);
        m.add_box({0.0f, -0.014f, -0.26f}, {0.014f, 0.013f, 0.110f}, dark);
        m.add_box({0.0f, -0.072f, -0.17f}, {0.0135f, 0.050f, 0.026f}, dark);
        m.add_box({0.0f,  0.018f, -0.41f}, {0.007f, 0.007f, 0.010f}, dark);
    } else if (gun_class == 0) { // SMG: short, magazine ahead of the grip
        m.add_box({0.0f, -0.004f, -0.29f}, {0.025f, 0.034f, 0.160f}, body);
        m.add_box({0.0f,  0.006f, -0.49f}, {0.012f, 0.012f, 0.045f}, dark);
        m.add_box({0.0f, -0.098f, -0.32f}, {0.015f, 0.064f, 0.022f}, dark);
        m.add_box({0.0f, -0.080f, -0.16f}, {0.017f, 0.046f, 0.024f}, dark);
    } else if (gun_class == 3) { // machine gun: heavy body, box of rounds, legs folded under the barrel
        front = -0.66f;
        m.add_box({0.0f, -0.010f, -0.27f}, {0.034f, 0.044f, 0.180f}, body);
        m.add_box({0.0f,  0.002f, -0.53f}, {0.026f, 0.026f, 0.085f}, dark);
        m.add_box({0.0f,  0.002f, -0.69f}, {0.013f, 0.013f, 0.080f}, body);
        m.add_box({0.0f, -0.108f, -0.31f}, {0.040f, 0.056f, 0.058f}, dark);
        m.add_box({-0.012f, -0.032f, -0.58f}, {0.004f, 0.006f, 0.090f}, body);
        m.add_box({ 0.012f, -0.032f, -0.58f}, {0.004f, 0.006f, 0.090f}, body);
        m.add_box({0.0f, -0.092f, -0.13f}, {0.018f, 0.044f, 0.025f}, dark);
        m.add_box({0.0f, -0.030f, -0.02f}, {0.026f, 0.040f, 0.070f}, dark);
    } else if (gun_class == 4) { // shotgun: wide barrel over a tube
        front = -0.60f;
        m.add_box({0.0f, -0.004f, -0.25f}, {0.028f, 0.036f, 0.150f}, body);
        m.add_box({0.0f,  0.014f, -0.51f}, {0.018f, 0.018f, 0.125f}, dark);
        m.add_box({0.0f, -0.024f, -0.48f}, {0.014f, 0.014f, 0.085f}, body);
        m.add_box({0.0f, -0.026f, -0.43f}, {0.024f, 0.021f, 0.050f}, dark);
        m.add_box({0.0f, -0.086f, -0.14f}, {0.018f, 0.046f, 0.025f}, dark);
        m.add_box({0.0f, -0.034f, -0.03f}, {0.022f, 0.036f, 0.065f}, dark);
    } else if (gun_class == 5) { // sniper: long barrel and a scope on its rings; the sights are the scope
        m.add_box({0.0f, -0.020f, -0.24f}, {0.028f, 0.034f, 0.150f}, body);
        m.add_box({0.0f, -0.026f, -0.44f}, {0.030f, 0.026f, 0.110f}, dark);
        m.add_box({0.0f,  0.002f, -0.68f}, {0.011f, 0.011f, 0.150f}, body);
        m.add_box({0.0f,  0.002f, -0.83f}, {0.019f, 0.016f, 0.024f}, dark);
        m.add_box({0.0f, -0.096f, -0.27f}, {0.016f, 0.044f, 0.030f}, dark);
        m.add_box({0.0f, -0.078f, -0.11f}, {0.018f, 0.044f, 0.026f}, dark);
        m.add_box({0.0f, -0.036f, -0.01f}, {0.024f, 0.040f, 0.075f}, dark);
        m.add_box({0.0f,  0.028f, -0.20f}, {0.009f, 0.014f, 0.009f}, dark);
        m.add_box({0.0f,  0.028f, -0.34f}, {0.009f, 0.014f, 0.009f}, dark);
        m.add_box({0.0f,  0.049f, -0.27f}, {0.016f, 0.016f, 0.150f}, body);
        m.add_box({0.0f,  0.049f, -0.43f}, {0.023f, 0.023f, 0.030f}, dark);
        m.add_box({0.0f,  0.049f, -0.11f}, {0.020f, 0.020f, 0.020f}, dark);
        m.add_box({0.0f,  0.049f, -0.464f}, {0.018f, 0.018f, 0.003f}, glow);
        return m;
    } else if (gun_class == 6) { // launcher: a wide tube with a grip under it
        front = -0.60f;
        m.add_box({0.0f, -0.012f, -0.24f}, {0.036f, 0.044f, 0.150f}, body);
        m.add_box({0.0f, -0.006f, -0.50f}, {0.038f, 0.038f, 0.120f}, dark);
        m.add_box({0.0f, -0.006f, -0.63f}, {0.042f, 0.042f, 0.018f}, body);
        m.add_box({0.0f, -0.006f, -0.649f}, {0.026f, 0.026f, 0.002f}, {0.06f, 0.06f, 0.08f});
        m.add_box({0.0f, -0.072f, -0.36f}, {0.030f, 0.026f, 0.050f}, dark);
        m.add_box({0.0f, -0.094f, -0.14f}, {0.018f, 0.046f, 0.025f}, dark);
        m.add_box({0.0f, -0.036f, -0.02f}, {0.030f, 0.040f, 0.070f}, dark);
    } else if (gun_class == 7) { // Charge Rifle: open rails around a glowing core
        front = -0.62f;
        m.add_box({0.0f, -0.010f, -0.24f}, {0.030f, 0.040f, 0.150f}, body);
        m.add_box({-0.022f, 0.004f, -0.56f}, {0.006f, 0.024f, 0.175f}, dark);
        m.add_box({ 0.022f, 0.004f, -0.56f}, {0.006f, 0.024f, 0.175f}, dark);
        m.add_box({0.0f,  0.004f, -0.54f}, {0.008f, 0.008f, 0.160f}, glow);
        m.add_box({0.0f, -0.026f, -0.70f}, {0.026f, 0.006f, 0.022f}, body);
        m.add_box({0.0f, -0.088f, -0.14f}, {0.018f, 0.046f, 0.025f}, dark);
        m.add_box({0.0f, -0.034f, -0.02f}, {0.024f, 0.038f, 0.065f}, dark);
    } else {                     // rifle: long handguard, stock
        front = -0.62f;
        m.add_box({0.0f, -0.006f, -0.26f}, {0.027f, 0.038f, 0.170f}, body);
        m.add_box({0.0f,  0.004f, -0.52f}, {0.022f, 0.022f, 0.095f}, dark);
        m.add_box({0.0f,  0.004f, -0.66f}, {0.010f, 0.010f, 0.050f}, body);
        m.add_box({0.0f, -0.104f, -0.30f}, {0.018f, 0.064f, 0.030f}, dark);
        m.add_box({0.0f, -0.088f, -0.14f}, {0.018f, 0.046f, 0.025f}, dark);
        m.add_box({0.0f, -0.030f, -0.03f}, {0.022f, 0.034f, 0.062f}, dark);
    }
    m.add_box({-0.013f, 0.046f, rear}, {0.004f, 0.012f, 0.007f}, dark);
    m.add_box({ 0.013f, 0.046f, rear}, {0.004f, 0.012f, 0.007f}, dark);
    m.add_box({ 0.000f, 0.041f, front}, {0.003f, 0.020f, 0.004f}, glow);
    return m;
}

static MeshData build_battle_rifle_viewmodel_mesh() {
    // Original semi-auto battle rifle: long receiver, olive furniture, carry-handle-free top with an
    // aperture rear sight and hooded front post (sight line Y = 0.049 like the auto rifle). Camera space.
    MeshData m{};
    const Vec3 steel{0.20f, 0.21f, 0.23f};
    const Vec3 steel_hi{0.33f, 0.34f, 0.37f};
    const Vec3 olive{0.33f, 0.36f, 0.22f};
    const Vec3 olive_dark{0.25f, 0.27f, 0.17f};
    const Vec3 sight_glow{1.00f, 0.66f, 0.16f};
    m.add_box({0.0f, -0.018f, -0.25f}, {0.030f, 0.040f, 0.17f}, steel);        // receiver
    m.add_box({0.0f,  0.026f, -0.27f}, {0.022f, 0.012f, 0.16f}, steel_hi);     // top cover
    m.add_box({0.0f, -0.004f, -0.5105f}, {0.0315f, 0.030f, 0.0925f}, olive);   // handguard (2 mm into the receiver, 1.5 mm proud of its sides: no shared faces)
    m.add_box({0.0f,  0.008f, -0.66f}, {0.012f, 0.012f, 0.07f}, steel);        // barrel
    m.add_box({0.0f,  0.008f, -0.71f}, {0.020f, 0.020f, 0.022f}, steel_hi);    // muzzle brake
    m.add_box({0.0f, -0.100f, -0.27f}, {0.022f, 0.060f, 0.040f}, steel);       // box magazine
    m.add_box({0.0f, -0.085f, -0.12f}, {0.020f, 0.048f, 0.026f}, olive_dark);  // pistol grip
    m.add_box({0.0f, -0.030f, -0.03f}, {0.026f, 0.040f, 0.070f}, olive);       // stock (toward the camera)
    m.add_box({-0.0350f, 0.004f, -0.37f}, {0.004f, 0.010f, 0.008f}, steel);    // side charging handle (1 mm off the receiver's left side)
    // Rear aperture (two posts) + hooded front post
    m.add_box({-0.012f, 0.046f, -0.13f}, {0.004f, 0.011f, 0.008f}, steel);
    m.add_box({ 0.012f, 0.046f, -0.13f}, {0.004f, 0.011f, 0.008f}, steel);
    m.add_box({-0.012f, 0.050f, -0.62f}, {0.003f, 0.014f, 0.006f}, steel);
    m.add_box({ 0.012f, 0.050f, -0.62f}, {0.003f, 0.014f, 0.006f}, steel);
    m.add_box({ 0.000f, 0.049f, -0.62f}, {0.003f, 0.011f, 0.004f}, sight_glow);
    return m;
}

static MeshData build_sniper_viewmodel_mesh() {
    // Original bolt-action sniper: long fluted barrel, chunky scope tube on rings, bolt handle, dark grey/sand.
    MeshData m{};
    const Vec3 steel{0.16f, 0.17f, 0.19f};
    const Vec3 steel_hi{0.30f, 0.31f, 0.34f};
    const Vec3 sand{0.62f, 0.55f, 0.40f};
    const Vec3 lens{0.20f, 0.55f, 0.85f};
    m.add_box({0.0f, -0.020f, -0.24f}, {0.028f, 0.034f, 0.15f}, steel);        // receiver
    m.add_box({0.0f, -0.030f, -0.42f}, {0.034f, 0.030f, 0.12f}, sand);         // fore-end
    m.add_box({0.0f,  0.004f, -0.6775f}, {0.011f, 0.011f, 0.1575f}, steel);    // long barrel (tip ends inside the brake)
    m.add_box({0.0f,  0.004f, -0.82f}, {0.018f, 0.018f, 0.020f}, steel_hi);    // muzzle brake
    m.add_box({0.0f, -0.075f, -0.10f}, {0.022f, 0.045f, 0.030f}, sand);        // grip
    m.add_box({0.0f, -0.040f, -0.00f}, {0.028f, 0.046f, 0.080f}, sand);        // stock
    // Bolt + handle are a separate animated mesh (build_sniper_bolt_mesh / render_viewmodel)
    // Scope: rings + tube + objective/ocular bells; tube centre sits on the sight line (Y ~ 0.049)
    m.add_box({0.0f, 0.030f, -0.20f}, {0.010f, 0.012f, 0.010f}, steel);
    m.add_box({0.0f, 0.030f, -0.34f}, {0.010f, 0.012f, 0.010f}, steel);
    m.add_box({0.0f, 0.049f, -0.27f}, {0.016f, 0.016f, 0.15f}, steel_hi);
    m.add_box({0.0f, 0.049f, -0.44f}, {0.024f, 0.024f, 0.035f}, steel);
    m.add_box({0.0f, 0.049f, -0.11f}, {0.020f, 0.020f, 0.020f}, steel);
    m.add_box({0.0f, 0.049f, -0.479f}, {0.019f, 0.019f, 0.003f}, lens);       // 1 mm in front of the objective bell
    return m;
}

// Sniper bolt, modelled around its own axis (local origin = bolt axis at the handle root, +Z toward
// the shooter). render_viewmodel rotates it about Z (handle lift) and slides it along +Z (pull back).
static MeshData build_sniper_bolt_mesh() {
    MeshData m{};
    const Vec3 bolt{0.62f, 0.63f, 0.66f};
    const Vec3 steel{0.20f, 0.21f, 0.23f};
    const Vec3 knob{0.08f, 0.08f, 0.09f};
    m.add_box({0.0f, 0.0f, -0.040f}, {0.0105f, 0.0105f, 0.060f}, bolt);    // bolt body (polished)
    m.add_box({0.0f, 0.0f,  0.024f}, {0.0130f, 0.0130f, 0.012f}, steel);   // bolt shroud / cocking piece
    m.add_box({0.030f, 0.0f, 0.0f},  {0.028f, 0.0050f, 0.0060f}, bolt);    // handle arm (points +X when "down")
    m.add_box({0.064f, 0.0f, 0.0f},  {0.0120f, 0.0120f, 0.0120f}, knob);   // handle knob
    return m;
}

// Clay disc: unit radius in the local XZ plane, slight dome on the +Y (front) face, thin rim.
static MeshData build_clay_disc_mesh() {
    MeshData m{};
    const Vec3 orange{1.00f, 0.46f, 0.10f};
    const Vec3 orange_hi{1.00f, 0.66f, 0.24f};
    const Vec3 band{0.14f, 0.10f, 0.08f};
    const Vec3 rim{0.80f, 0.33f, 0.07f};
    const Vec3 back{0.16f, 0.12f, 0.10f};
    constexpr int kSeg = 28;
    // Rings on the front face: radius, front height (Y), color
    struct Ring { float r; float y; Vec3 c; };
    const Ring rings[] = {{0.0f, 0.24f, orange_hi}, {0.40f, 0.22f, orange_hi}, {0.62f, 0.18f, band},
                          {0.74f, 0.16f, orange}, {1.0f, 0.10f, orange}};
    auto tri = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 col, Vec3 want) {
        const Vec3 n = cross(b - a, c - a);
        if (dot(n, want) < 0.0f) m.add_tri(a, c, b, col);
        else                     m.add_tri(a, b, c, col);
    };
    auto pt = [](float r, float y, float ang) { return Vec3{r * std::cos(ang), y, r * std::sin(ang)}; };
    for (int i = 0; i < kSeg; ++i) {
        const float a0 = static_cast<float>(i) * (2.0f * kPi / kSeg);
        const float a1 = static_cast<float>(i + 1) * (2.0f * kPi / kSeg);
        // Front face rings (+Y)
        for (int k = 0; k + 1 < 5; ++k) {
            const Ring& in = rings[k];
            const Ring& out = rings[k + 1];
            const Vec3 c = (k == 2) ? band : out.c;
            if (in.r <= 0.0f) {
                tri(pt(0.0f, in.y, 0.0f), pt(out.r, out.y, a0), pt(out.r, out.y, a1), c, {0, 1, 0});
            } else {
                tri(pt(in.r, in.y, a0), pt(out.r, out.y, a0), pt(out.r, out.y, a1), c, {0, 1, 0});
                tri(pt(in.r, in.y, a0), pt(out.r, out.y, a1), pt(in.r, in.y, a1), c, {0, 1, 0});
            }
        }
        // Rim (outward)
        const Vec3 out_dir{std::cos(0.5f * (a0 + a1)), 0.0f, std::sin(0.5f * (a0 + a1))};
        tri(pt(1.0f, 0.10f, a0), pt(1.0f, -0.10f, a0), pt(1.0f, -0.10f, a1), rim, out_dir);
        tri(pt(1.0f, 0.10f, a0), pt(1.0f, -0.10f, a1), pt(1.0f, 0.10f, a1), rim, out_dir);
        // Back face (-Y)
        tri(pt(0.0f, -0.10f, 0.0f), pt(1.0f, -0.10f, a0), pt(1.0f, -0.10f, a1), back, {0, -1, 0});
    }
    return m;
}

static MeshData build_shotgun_viewmodel_mesh() {
    // Original box-built 12-gauge pump shotgun: matte receiver, heavy barrel + underbarrel mag tube,
    // walnut stock, ejection port, brass bead front sight. Pump fore-end is a separate animated mesh.
    MeshData m{};
    const Vec3 steel{0.15f, 0.16f, 0.18f};
    const Vec3 steel_hi{0.34f, 0.36f, 0.40f};
    const Vec3 wood{0.46f, 0.25f, 0.12f};
    const Vec3 wood_dark{0.34f, 0.18f, 0.09f};
    const Vec3 brass{0.96f, 0.78f, 0.24f};

    m.add_box({0.0f, -0.018f, -0.22f}, {0.030f, 0.036f, 0.12f}, steel);          // chunky receiver
    m.add_box({0.031f, -0.008f, -0.20f}, {0.003f, 0.013f, 0.042f}, steel_hi);    // ejection port plate
    m.add_box({0.0f,  0.009f, -0.50f}, {0.015f, 0.015f, 0.17f}, steel);          // heavy top barrel
    m.add_box({0.0f, -0.022f, -0.48f}, {0.014f, 0.014f, 0.15f}, steel_hi);       // underbarrel mag tube
    m.add_box({0.0f, -0.006f, -0.61f}, {0.016f, 0.026f, 0.009f}, steel_hi);      // barrel clamp
    // Wood grip & stock
    m.add_box({0.0f, -0.056f, -0.08f}, {0.022f, 0.036f, 0.042f}, wood);
    m.add_box({0.0f, -0.046f,  0.02f}, {0.027f, 0.048f, 0.075f}, wood_dark);
    // Ventilated sight rib + bright brass bead sight at muzzle
    m.add_box({0.0f,  0.026f, -0.4815f}, {0.008f, 0.005f, 0.1485f}, steel_hi); // rib rear face 1.5 mm ahead of the barrel's
    m.add_box({0.0f,  0.035f, -0.64f}, {0.0045f, 0.0065f, 0.0045f}, brass);
    return m;
}

static MeshData build_shotgun_pump_mesh() {
    // Ribbed walnut pump fore-end around the underbarrel mag tube (slides along +Z during pump cycle)
    MeshData m{};
    const Vec3 wood{0.46f, 0.25f, 0.12f};
    const Vec3 wood_dark{0.34f, 0.18f, 0.09f};
    m.add_box({0.0f, -0.024f, -0.43f}, {0.024f, 0.024f, 0.085f}, wood);
    for (int i = -2; i <= 2; ++i) {
        m.add_box({0.0f, -0.024f, -0.43f + static_cast<float>(i) * 0.028f}, {0.026f, 0.025f, 0.006f}, wood_dark);
    }
    return m;
}

static MeshData build_muzzle_flash_mesh() {
    // Emissive starburst fins centered at local origin (placed at barrel muzzle in render_viewmodel)
    MeshData m{};
    const Vec3 hot_core{1.00f, 0.98f, 0.78f};
    const Vec3 hot_tip{1.00f, 0.62f, 0.14f};
    const float r = 0.068f;
    const float w = 0.015f;
    const float z_len = 0.095f;

    // 4 radial star spikes in XY plane
    for (int i = 0; i < 4; ++i) {
        const float a = static_cast<float>(i) * (kPi * 0.25f);
        const Vec3 dir{std::cos(a), std::sin(a), 0.0f};
        const Vec3 perp{-std::sin(a) * w, std::cos(a) * w, 0.0f};
        const Vec3 tip_a = dir * r;
        const Vec3 tip_b = -dir * r;
        m.add_tri(perp, -perp, tip_a, hot_tip);
        m.add_tri(-perp, perp, tip_b, hot_tip);
    }
    // 2 crossed longitudinal flame cones along -Z
    m.add_tri({-w * 1.1f, 0.0f, 0.015f}, { w * 1.1f, 0.0f, 0.015f}, {0.0f, 0.0f, -z_len}, hot_core);
    m.add_tri({0.0f, -w * 1.1f, 0.015f}, {0.0f,  w * 1.1f, 0.015f}, {0.0f, 0.0f, -z_len}, hot_core);
    return m;
}

static MeshData build_drone_body_mesh() {
    // Z-up quadcopter frame (+X right, +Y forward, +Z up)
    MeshData m{};
    const Vec3 carbon{0.12f, 0.13f, 0.16f};
    const Vec3 canopy{0.92f, 0.24f, 0.16f};
    const Vec3 arm_col{0.20f, 0.22f, 0.26f};

    m.add_box({0.0f, 0.0f, 0.015f}, {0.045f, 0.075f, 0.018f}, carbon);
    m.add_box({0.0f, 0.055f, 0.038f}, {0.022f, 0.022f, 0.018f}, canopy); // FPV camera front (+Y)
    // X-arms (45 deg diagonals)
    m.add_box({0.0f, 0.0f, 0.008f}, {0.14f, 0.010f, 0.005f}, arm_col, 0.0f,  0.785398f);
    m.add_box({0.0f, 0.0f, 0.008f}, {0.14f, 0.010f, 0.005f}, arm_col, 0.0f, -0.785398f);
    return m;
}

static MeshData build_drone_prop_mesh() {
    // 3-blade prop spinning around local +Z
    MeshData m{};
    const Vec3 col{0.18f, 0.78f, 1.0f};
    for (int b = 0; b < 3; ++b) {
        const float a = static_cast<float>(b) * (2.0f * kPi / 3.0f);
        const Vec3 hub{0.0f, 0.0f, 0.024f};
        const Vec3 tip{std::cos(a) * 0.064f, std::sin(a) * 0.064f, 0.024f};
        const Vec3 side{-std::sin(a) * 0.009f, std::cos(a) * 0.009f, 0.0f};
        m.add_tri(hub, tip + side, tip - side, col);
        m.add_tri(hub, tip - side, tip + side, col);
    }
    return m;
}

bool Renderer::init(const MeshData& gym_mesh) {
    scene_prog_ = link_program(kSceneVsBody, kSceneFsBody);
    line_prog_  = link_program(kLineVsBody, kLineFsBody);
    blit_prog_  = link_program(kBlitVsBody, kBlitFsBody);
    puff_prog_  = link_program(kPuffVsBody, kPuffFsBody);
    if (!scene_prog_ || !line_prog_ || !blit_prog_ || !puff_prog_) return false;

    glGenVertexArrays(1, &empty_vao_);

    // Dynamic line buffer for hitscan tracers
    glGenVertexArrays(1, &line_vao_);
    glGenBuffers(1, &line_vbo_);
    glBindVertexArray(line_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glGenVertexArrays(1, &puff_vao_);
    glGenBuffers(1, &puff_vbo_);
    glBindVertexArray(puff_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, puff_vbo_);
    const int parts[4][2] = {{3, 0}, {2, 3}, {4, 5}, {1, 9}};
    for (int i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(static_cast<GLuint>(i));
        glVertexAttribPointer(static_cast<GLuint>(i), parts[i][0], GL_FLOAT, GL_FALSE, 10 * sizeof(float),
                              reinterpret_cast<void*>(static_cast<size_t>(parts[i][1]) * sizeof(float)));
    }
    glBindVertexArray(0);

    gym_mesh_.upload(gym_mesh);

    MeshData box_data{};
    box_data.add_box({0, 0, 0}, {1, 1, 1}, {1, 1, 1}, 0.0f);
    unit_box_mesh_.upload(box_data);

    weapon_mesh_.upload(build_weapon_viewmodel_mesh());
    battle_rifle_mesh_.upload(build_battle_rifle_viewmodel_mesh());
    for (int i = 0; i < 8; ++i) pilot_gun_mesh_[i].upload(build_pilot_gun_mesh(i));
    sniper_mesh_.upload(build_sniper_viewmodel_mesh());
    sniper_bolt_mesh_.upload(build_sniper_bolt_mesh());
    clay_disc_mesh_.upload(build_clay_disc_mesh());
    shotgun_mesh_.upload(build_shotgun_viewmodel_mesh());
    shotgun_pump_mesh_.upload(build_shotgun_pump_mesh());
    muzzle_flash_mesh_.upload(build_muzzle_flash_mesh());
    drone_body_mesh_.upload(build_drone_body_mesh());
    drone_prop_mesh_.upload(build_drone_prop_mesh());

#if SB_WITH_POGO
    if (player_rig_.load()) {
        player_mesh_.upload(player_rig_.mesh);
        std::printf("[Renderer] Hornet V4 player model: %u triangles\n", player_mesh_.index_count/3);
    } else {
        std::printf("[Renderer] Hornet V4 load failed, using box placeholder\n");
    }
#endif
    return true;
}

void Renderer::load_props(const std::vector<MeshData>& meshes) {
    for (GpuMesh& m : prop_gpu_) m.destroy();
    prop_gpu_.assign(meshes.size(), {});
    for (size_t i = 0; i < meshes.size(); ++i) prop_gpu_[i].upload(meshes[i]);
}

void Renderer::shutdown() {
    gym_mesh_.destroy();
    unit_box_mesh_.destroy();
    weapon_mesh_.destroy();
    for (GpuMesh& m : pilot_gun_mesh_) m.destroy();
    battle_rifle_mesh_.destroy();
    sniper_mesh_.destroy();
    sniper_bolt_mesh_.destroy();
    clay_disc_mesh_.destroy();
    shotgun_mesh_.destroy();
    shotgun_pump_mesh_.destroy();
    muzzle_flash_mesh_.destroy();
    drone_body_mesh_.destroy();
    drone_prop_mesh_.destroy();
    player_mesh_.destroy();
    moving_gpu_.destroy();
    for (GpuMesh& m : prop_gpu_) m.destroy();
    prop_gpu_.clear();

    if (fbo_)       glDeleteFramebuffers(1, &fbo_);
    if (fbo_tex_)   glDeleteTextures(1, &fbo_tex_);
    if (fbo_depth_) glDeleteRenderbuffers(1, &fbo_depth_);
    fbo_ = fbo_tex_ = fbo_depth_ = 0;
    fbo_w_ = fbo_h_ = 0;

    if (puff_vbo_)  glDeleteBuffers(1, &puff_vbo_);
    if (puff_vao_)  glDeleteVertexArrays(1, &puff_vao_);
    if (puff_prog_) glDeleteProgram(puff_prog_);
    puff_vbo_ = puff_vao_ = puff_prog_ = 0;
    if (line_vbo_)  glDeleteBuffers(1, &line_vbo_);
    if (line_vao_)  glDeleteVertexArrays(1, &line_vao_);
    if (empty_vao_) glDeleteVertexArrays(1, &empty_vao_);
    if (scene_prog_) glDeleteProgram(scene_prog_);
    if (line_prog_)  glDeleteProgram(line_prog_);
    if (blit_prog_)  glDeleteProgram(blit_prog_);
    if (ascii_prog_) glDeleteProgram(ascii_prog_);
    if (glyph_tex_)  glDeleteTextures(1, &glyph_tex_);
    ascii_prog_ = glyph_tex_ = 0;
    ascii_init_failed_ = false;
    line_vbo_ = line_vao_ = empty_vao_ = scene_prog_ = line_prog_ = blit_prog_ = 0;
}

void Renderer::ensure_fbo(int width, int height) {
    width  = std::max(1, width);
    height = std::max(1, height);
    if (fbo_ && width == fbo_w_ && height == fbo_h_) return;

    if (fbo_)       glDeleteFramebuffers(1, &fbo_);
    if (fbo_tex_)   glDeleteTextures(1, &fbo_tex_);
    if (fbo_depth_) glDeleteRenderbuffers(1, &fbo_depth_);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);

    glGenTextures(1, &fbo_tex_);
    glBindTexture(GL_TEXTURE_2D, fbo_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbo_tex_, 0);

    glGenRenderbuffers(1, &fbo_depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, fbo_depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fbo_depth_);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    fbo_w_ = width;
    fbo_h_ = height;
}

void Renderer::render_world(
    const Mat4& view,
    const Mat4& proj,
    Vec3 eye_pos,
    const std::vector<RangeTarget>& targets,
    const std::vector<TracerBeam>& tracers,
    const DroneRenderParams& drone,
    int vp_w,
    int vp_h,
    const std::vector<RenderBox>* extra_boxes,
    const std::vector<RenderDisc>* discs, bool tower,
    const std::vector<OrientedBeam>* beams) {
    glViewport(0, 0, vp_w, vp_h);
    glClearColor(0.56f, 0.70f, 0.84f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);

    const Mat4 vp = mat4_mul(proj, view);
    glUseProgram(scene_prog_);
    glUniformMatrix4fv(glGetUniformLocation(scene_prog_, "u_viewProj"), 1, GL_FALSE, vp.m);
    glUniform3f(glGetUniformLocation(scene_prog_, "u_eye"), eye_pos.x, eye_pos.y, eye_pos.z);
    glUniform1f(glGetUniformLocation(scene_prog_, "u_fog_scale"), 1.0f / 340.0f);

    const GLint loc_model = glGetUniformLocation(scene_prog_, "u_model");
    const GLint loc_tint  = glGetUniformLocation(scene_prog_, "u_tint");
    const GLint loc_emis  = glGetUniformLocation(scene_prog_, "u_emissive");

    // 1. Static Testing Gym
    const Mat4 ident = mat4_identity();
    glUniformMatrix4fv(loc_model, 1, GL_FALSE, ident.m);
    glUniform3f(loc_tint, 1.0f, 1.0f, 1.0f);
    glUniform1f(loc_emis, 0.0f);
    glUniform1i(glGetUniformLocation(scene_prog_, "u_tower"), tower);
    if (!tower) gym_mesh_.draw();

    // 2. Dynamic Aiming Range Targets (highlight bright gold/white on hit)
    for (const auto& t : targets) {
        if (t.hidden) continue;
        const Mat4 m = mat4_mul(mat4_translate(t.current_pos), mat4_scale(t.half_extents));
        glUniformMatrix4fv(loc_model, 1, GL_FALSE, m.m);
        const float flash = std::clamp(t.hit_flash_timer / 0.22f, 0.0f, 1.0f);
        const Vec3 c = t.color * (1.0f - flash) + Vec3{1.0f, 0.96f, 0.45f} * flash;
        glUniform3f(loc_tint, c.x, c.y, c.z);
        glUniform1f(loc_emis, flash * 0.85f);
        unit_box_mesh_.draw();
    }

    // 2b. Yaw-oriented dynamic boxes: strafe dummy body parts + drill targets + course gates
    if (extra_boxes) {
        for (const auto& b : *extra_boxes) {
            const Mat4 m = mat4_mul(mat4_translate(b.center), mat4_mul(mat4_rot_z(b.yaw_rad), mat4_scale(b.half)));
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, m.m);
            glUniform3f(loc_tint, b.color.x, b.color.y, b.color.z);
            glUniform1f(loc_emis, b.emissive);
            unit_box_mesh_.draw();
        }
    }

    // 2b2. Arbitrarily-oriented 3D beams (Pathfinder grapple rope & optional debug vectors)
    if (beams && !beams->empty()) {
        for (const auto& bm : *beams) {
            const Vec3 delta = bm.end - bm.start;
            const float len = length(delta);
            if (len < 1e-4f) continue;
            const Vec3 dir = delta / len;
            const Vec3 ref = (std::fabs(dir.z) < 0.95f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
            const Vec3 right = normalize(cross(dir, ref));
            const Vec3 up = cross(right, dir);
            const Vec3 mid = (bm.start + bm.end) * 0.5f;
            const float r = std::max(0.004f, bm.radius);
            const float half_len = len * 0.5f;
            Mat4 m = mat4_identity();
            m.m[0]  = right.x * r;        m.m[1]  = right.y * r;        m.m[2]  = right.z * r;        m.m[3]  = 0.0f;
            m.m[4]  = up.x * r;           m.m[5]  = up.y * r;           m.m[6]  = up.z * r;           m.m[7]  = 0.0f;
            m.m[8]  = dir.x * half_len;   m.m[9]  = dir.y * half_len;   m.m[10] = dir.z * half_len;   m.m[11] = 0.0f;
            m.m[12] = mid.x;              m.m[13] = mid.y;              m.m[14] = mid.z;              m.m[15] = 1.0f;
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, m.m);
            glUniform3f(loc_tint, bm.color.x, bm.color.y, bm.color.z);
            glUniform1f(loc_emis, bm.emissive);
            unit_box_mesh_.draw();
        }
    }

#if SB_WITH_POGO
    // 2b. Player model (Pogo third person)
    if (actor.visible && has_player_model()) {
        const Vec3 hip{0.0f, 0.0f, 0.9f};
        const Mat4 m = mat4_mul(mat4_translate(actor.feet),
                       mat4_mul(mat4_rot_z(actor.yaw_rad),
                       mat4_mul(mat4_translate(hip),
                       mat4_mul(mat4_rot_x(-actor.pitch_rad),
                       mat4_mul(mat4_translate(hip * -1.0f), mat4_scale(actor.scale))))));
        glUniformMatrix4fv(loc_model, 1, GL_FALSE, m.m);
        glUniform3f(loc_tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(loc_emis, actor.emissive);
        player_rig_.pose(actor.motion);
        const auto& vertices=player_rig_.mesh.vertices;
        glBindBuffer(GL_ARRAY_BUFFER,player_mesh_.vbo);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(GymVertex),vertices.data(),GL_STREAM_DRAW);
        player_mesh_.draw();
    }

#endif
    // 2b3. Character that is built anew every frame
    if (moving_mesh && !moving_mesh->indices.empty()) {
        glUniformMatrix4fv(loc_model, 1, GL_FALSE, ident.m);
        glUniform3f(loc_tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(loc_emis, 0.0f);
        moving_gpu_.upload(*moving_mesh, GL_STREAM_DRAW);
        moving_gpu_.draw();
    }

    // 2b4. Props
    if (props) {
        for (const RenderProp& p : *props) {
            if (p.mesh < 0 || p.mesh >= static_cast<int>(prop_gpu_.size())) continue;
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, p.model.m);
            glUniform3f(loc_tint, p.tint.x, p.tint.y, p.tint.z);
            glUniform1f(loc_emis, p.emissive);
            prop_gpu_[static_cast<size_t>(p.mesh)].draw();
        }
    }

    // 2c. Clay discs: flat round discs turned to face the shooter (hit test = disc radius)
    if (discs) {
        glUniform3f(loc_tint, 1.0f, 1.0f, 1.0f);
        for (const auto& d : *discs) {
            const Vec3 to_eye = d.face_toward - d.center;
            const float yaw = dir_yaw_rad(to_eye);
            const float pitch = dir_pitch_rad(to_eye);
            const Mat4 m = mat4_mul(mat4_translate(d.center),
                                    mat4_mul(mat4_rot_z(yaw), mat4_mul(mat4_rot_x(pitch), mat4_scale({d.radius, d.radius, d.radius}))));
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, m.m);
            glUniform3f(loc_tint, d.tint.x, d.tint.y, d.tint.z);
            glUniform1f(loc_emis, d.emissive);
            clay_disc_mesh_.draw();
        }
    }

    // 3. Drone visual mesh (in FPS mode, Chase cam, or LOS cam)
    if (drone.visible) {
        const Mat4 dm = mat4_mul(mat4_translate(drone.position), mat4_from_quat(drone.rotation_quat));
        glUniformMatrix4fv(loc_model, 1, GL_FALSE, dm.m);
        glUniform3f(loc_tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(loc_emis, 0.0f);
        drone_body_mesh_.draw();

        for (int i = 0; i < 4; ++i) {
            if (drone.prop_broken[i]) continue;
            const Mat4 pm = mat4_mul(dm, mat4_mul(mat4_translate(drone.motor_pos[i]), mat4_rot_z(drone.prop_angle_rad[i])));
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, pm.m);
            drone_prop_mesh_.draw();
        }
    }

    // 4. Hitscan Tracer Beams
    if (!tracers.empty()) {
        std::vector<float> line_data;
        line_data.reserve(tracers.size() * 14);
        for (const auto& b : tracers) {
            const float a = std::clamp(b.time_left / std::max(0.01f, b.max_time), 0.0f, 1.0f);
            const float r = b.is_enemy ? 1.00f : (b.hit_target ? 1.0f : 0.95f);
            const float g = b.is_enemy ? (b.hit_target ? 0.18f : 0.38f) : (b.hit_target ? 0.92f : 0.72f);
            const float bl = b.is_enemy ? 0.14f : (b.hit_target ? 0.25f : 0.30f);
            const float v0[7] = {b.start.x, b.start.y, b.start.z, r, g, bl, a * 0.45f};
            const float v1[7] = {b.end.x,   b.end.y,   b.end.z,   r, g, bl, a};
            line_data.insert(line_data.end(), v0, v0 + 7);
            line_data.insert(line_data.end(), v1, v1 + 7);
        }
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(line_prog_);
        glUniformMatrix4fv(glGetUniformLocation(line_prog_, "u_viewProj"), 1, GL_FALSE, vp.m);
        glBindVertexArray(line_vao_);
        glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(line_data.size() * sizeof(float)),
                     line_data.data(), GL_STREAM_DRAW);
        glLineWidth(2.0f);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(tracers.size() * 2));
        glDisable(GL_BLEND);
    }

    // 4b. See-through figures: depth first, so only their near side shows, then the colour once
    if (see_through_mesh && !see_through_mesh->indices.empty()) {
        glUseProgram(scene_prog_);
        glUniformMatrix4fv(loc_model, 1, GL_FALSE, ident.m);
        glUniform3f(loc_tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(loc_emis, 0.70f);
        const GLint loc_clear = glGetUniformLocation(scene_prog_, "u_clear");
        moving_gpu_.upload(*see_through_mesh, GL_STREAM_DRAW);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glUniform1f(loc_clear, 1.0f);
        moving_gpu_.draw();
        glDepthFunc(GL_LEQUAL);
        glUniform1f(loc_clear, 0.30f);
        moving_gpu_.draw();
        glUniform1f(loc_clear, 0.0f);
        glDepthFunc(GL_LESS);
        glDisable(GL_BLEND);
    }

    // 5. Fire, smoke and glow
    if (puffs && !puffs->empty()) draw_puffs(vp, view);
}

// All of them in one draw call, the farthest first
void Renderer::draw_puffs(const Mat4& vp, const Mat4& view) {
    const Vec3 right{view.m[0], view.m[4], view.m[8]}, up{view.m[1], view.m[5], view.m[9]}, back{view.m[2], view.m[6], view.m[10]};
    std::vector<const RenderPuff*> order;
    order.reserve(puffs->size());
    for (const RenderPuff& p : *puffs) order.push_back(&p);
    std::sort(order.begin(), order.end(), [&](const RenderPuff* a, const RenderPuff* b) { return dot(a->center, back) < dot(b->center, back); });
    std::vector<float> data;
    data.reserve(order.size() * 60);
    static constexpr float kCorner[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    for (const RenderPuff* p : order) {
        for (const auto& q : kCorner) {
            const Vec3 at = p->center + right * (q[0] * p->radius) + up * (q[1] * p->radius);
            const float v[10] = {at.x, at.y, at.z, q[0], q[1], p->color.x, p->color.y, p->color.z, p->alpha, p->glow};
            data.insert(data.end(), v, v + 10);
        }
    }
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(puff_prog_);
    glUniformMatrix4fv(glGetUniformLocation(puff_prog_, "u_viewProj"), 1, GL_FALSE, vp.m);
    glBindVertexArray(puff_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, puff_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(order.size() * 6));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Renderer::render_viewmodel(const ViewmodelRenderParams& vm, int vp_w, int vp_h) {
    glViewport(0, 0, vp_w, vp_h);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);

    const float aspect = static_cast<float>(vp_w) / static_cast<float>(std::max(1, vp_h));
    // Tight near/far for the viewmodel pass (the gun is within ~1 m): better depth precision on 16-bit depth buffers
    const Mat4 proj = mat4_perspective(vm.viewmodel_fovy_deg, aspect, 0.03f, 2.0f);

    // Hip resting position in camera space (+X right, +Y up, -Z forward); ADS centers barrel
    const Vec3 hip_base{kViewmodelHipBase[0], kViewmodelHipBase[1], kViewmodelHipBase[2]};
    // Working the bolt (sniper) or racking the pump (shotgun): brings/cants the weapon subtly while cycling
    const bool  turn_bolt  = vm.weapon == 2 || vm.turn_bolt;
    const float bolt_work  = turn_bolt ? std::clamp(std::max(vm.bolt_lift, vm.bolt_travel), 0.0f, 1.0f) : 0.0f;
    const float bolt_bring = bolt_work * (1.0f - 0.7f * std::clamp(vm.ads_amount, 0.0f, 1.0f));
    const float pump_work  = (vm.weapon == 3) ? std::clamp(vm.bolt_travel, 0.0f, 1.0f) * (1.0f - 0.65f * std::clamp(vm.ads_amount, 0.0f, 1.0f)) : 0.0f;
    const Vec3 pos = {
        hip_base.x + vm.pos_offset_cam.x - 0.080f * bolt_bring - 0.015f * pump_work,
        hip_base.y + vm.pos_offset_cam.y + 0.075f * bolt_bring + 0.018f * pump_work,
        hip_base.z + vm.pos_offset_cam.z + vm.recoil_kick * 0.045f - 0.080f * bolt_bring + 0.018f * pump_work,
    };

    // Apply free-aim yaw (-Y rotation in OpenGL camera space turns right), pitch (+X pitches up), and subtle recoil roll
    const Mat4 rot_y = mat4_rot_y((-vm.rot_yaw_deg + 8.0f * bolt_bring) * kDegToRad);
    const Mat4 rot_x = mat4_rot_x((vm.rot_pitch_deg + vm.recoil_kick * 3.8f - 2.5f * bolt_work + 3.5f * pump_work) * kDegToRad);
    const Mat4 rot_z = mat4_rot_z((vm.recoil_roll_deg - 14.0f * bolt_work - 5.0f * pump_work) * kDegToRad);
    const Mat4 model = mat4_mul(mat4_rot_z(-vm.view_roll_deg * kDegToRad), mat4_mul(mat4_translate(pos), mat4_mul(rot_y, mat4_mul(rot_x, rot_z))));

    glUseProgram(scene_prog_);
    glUniformMatrix4fv(glGetUniformLocation(scene_prog_, "u_viewProj"), 1, GL_FALSE, proj.m);
    glUniformMatrix4fv(glGetUniformLocation(scene_prog_, "u_model"), 1, GL_FALSE, model.m);
    glUniform3f(glGetUniformLocation(scene_prog_, "u_eye"), 0.0f, 0.0f, 0.0f);
    glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f, 1.0f, 1.0f);
    glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.0f);
    glUniform1i(glGetUniformLocation(scene_prog_, "u_tower"), 0);
    glUniform1f(glGetUniformLocation(scene_prog_, "u_fog_scale"), 0.0f);

    if (vm.weapon == 1)      battle_rifle_mesh_.draw();
    else if (vm.weapon == 2) sniper_mesh_.draw();
    else if (vm.weapon == 3) shotgun_mesh_.draw();
    else if (vm.weapon >= 4) {
        static const Vec3 kTints[] = {{0.55f, 0.62f, 0.72f}, {0.80f, 0.62f, 0.40f}, {0.42f, 0.46f, 0.52f}, {0.40f, 0.72f, 0.86f},
                                      {0.60f, 0.60f, 0.66f}, {0.46f, 0.50f, 0.44f}, {0.90f, 0.84f, 0.72f},
                                      {0.52f, 0.58f, 0.48f}, {0.78f, 0.46f, 0.32f}, {0.70f, 0.68f, 0.48f}, {0.44f, 0.54f, 0.68f},
                                      {0.44f, 0.54f, 0.68f}, // the Smart Pistol
                                      {0.62f, 0.64f, 0.58f}, {0.50f, 0.56f, 0.42f}, {0.48f, 0.50f, 0.58f}, {0.86f, 0.70f, 0.40f},
                                      {0.66f, 0.72f, 0.80f}, {0.74f, 0.44f, 0.34f}, {0.84f, 0.76f, 0.52f}, {0.56f, 0.52f, 0.44f},
                                      {0.62f, 0.50f, 0.42f}, {0.50f, 0.44f, 0.40f}, {0.46f, 0.66f, 0.74f}, {0.72f, 0.40f, 0.42f},
                                      {0.44f, 0.62f, 0.78f}, {0.72f, 0.74f, 0.50f}, {0.70f, 0.42f, 0.30f}, {0.40f, 0.60f, 0.54f}, // launchers
                                      {0.52f, 0.54f, 0.42f}, {0.44f, 0.58f, 0.84f}, {0.50f, 0.52f, 0.46f}};
        const float k = std::clamp(vm.glow, 0.0f, 1.0f);
        const Vec3 c = kTints[std::clamp(vm.tint, 0, static_cast<int>(std::size(kTints)) - 1)] * (1.0f - k) + Vec3{1.35f, 0.55f, 0.22f} * k;
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.55f * k);
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), c.x, c.y, c.z);
        pilot_gun_mesh_[std::min(vm.weapon - 4, 7)].draw();
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.0f);
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f, 1.0f, 1.0f);
    }
    else                     weapon_mesh_.draw();

    // Animated shotgun pump fore-end: racks back along the mag tube during Pull and snaps forward with ready glint
    if (vm.weapon == 3) {
        const float travel = std::clamp(vm.bolt_travel, 0.0f, 1.0f);
        const Mat4 pump_model = mat4_mul(model, mat4_translate({0.0f, 0.0f, 0.075f * travel}));
        glUniformMatrix4fv(glGetUniformLocation(scene_prog_, "u_model"), 1, GL_FALSE, pump_model.m);
        const float g = std::clamp(vm.bolt_ready_glint, 0.0f, 1.0f);
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f + 0.18f * g, 1.0f + 0.25f * g, 1.0f + 0.12f * g);
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.35f * g);
        shotgun_pump_mesh_.draw();
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f, 1.0f, 1.0f);
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.0f);
    }

    // Animated sniper bolt: handle rotates up about the bolt axis, then the bolt slides back / forward
    if (turn_bolt) {
        const float lift = std::clamp(vm.bolt_lift, 0.0f, 1.0f);
        const float travel = std::clamp(vm.bolt_travel, 0.0f, 1.0f);
        const Vec3 axis_root{0.0f, 0.010f, -0.135f}; // bolt top peeks above the receiver
        const float handle_deg = -18.0f + kBoltLiftDeg * lift; // rests slightly down, lifts up past horizontal
        const Mat4 bolt_local = mat4_mul(mat4_translate({axis_root.x, axis_root.y, axis_root.z + kBoltTravelM * travel}),
                                         mat4_rot_z(handle_deg * kDegToRad));
        const Mat4 bolt_model = mat4_mul(model, bolt_local);
        glUniformMatrix4fv(glGetUniformLocation(scene_prog_, "u_model"), 1, GL_FALSE, bolt_model.m);
        const float g = std::clamp(vm.bolt_ready_glint, 0.0f, 1.0f);
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f + 0.25f * g, 1.0f + 0.20f * g, 1.0f + 0.05f * g);
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.55f * g);
        sniper_bolt_mesh_.draw();
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f, 1.0f, 1.0f);
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 0.0f);
    }

    // Brief emissive muzzle flash starburst at barrel tip during firing
    if (vm.muzzle_flash > 0.01f) {
        const float sc = 0.55f + 0.65f * vm.muzzle_flash;
        const Mat4 flash_local = mat4_mul(
            mat4_translate({0.0f, 0.010f, vm.muzzle_z}),
            mat4_mul(mat4_rot_z(vm.muzzle_flash_angle), mat4_scale({sc, sc, sc})));
        const Mat4 flash_model = mat4_mul(model, flash_local);
        glUniformMatrix4fv(glGetUniformLocation(scene_prog_, "u_model"), 1, GL_FALSE, flash_model.m);
        glUniform3f(glGetUniformLocation(scene_prog_, "u_tint"), 1.0f, 0.92f, 0.55f);
        glUniform1f(glGetUniformLocation(scene_prog_, "u_emissive"), 1.0f);
        muzzle_flash_mesh_.draw();
    }
}

void Renderer::blit_fbo_to_screen(int fb_w, int fb_h) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fb_w, fb_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(blit_prog_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fbo_tex_);
    glUniform1i(glGetUniformLocation(blit_prog_, "u_tex"), 0);
    glBindVertexArray(empty_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Renderer::render_ascii_to_screen(int fb_w, int fb_h, int cell_px, bool edges) {
    if (!ascii_prog_ && !ascii_init_failed_) {
        ascii_prog_ = link_program(kBlitVsBody, kAsciiFsBody);
        uint8_t atlas[ASC_ATLAS_W * ASC_ATLAS_H];
        if (ascii_prog_ && asc_build_atlas(atlas, sizeof(atlas))) {
            glGenTextures(1, &glyph_tex_);
            glBindTexture(GL_TEXTURE_2D, glyph_tex_);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ASC_ATLAS_W, ASC_ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, atlas);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        if (!ascii_prog_ || !glyph_tex_) {
            std::fprintf(stderr, "[renderer] ASCII mode unavailable (shader/atlas init failed); plain blit\n");
            ascii_init_failed_ = true;
        }
    }
    if (ascii_init_failed_) {
        blit_fbo_to_screen(fb_w, fb_h);
        return;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fb_w, fb_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(ascii_prog_);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, glyph_tex_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fbo_tex_);
    glUniform1i(glGetUniformLocation(ascii_prog_, "u_scene"), 0);
    glUniform1i(glGetUniformLocation(ascii_prog_, "u_glyphs"), 1);
    glUniform2f(glGetUniformLocation(ascii_prog_, "u_fb_size"), static_cast<float>(fbo_w_), static_cast<float>(fbo_h_));
    glUniform1f(glGetUniformLocation(ascii_prog_, "u_cell"), static_cast<float>(std::max(1, cell_px)));
    glUniform1i(glGetUniformLocation(ascii_prog_, "u_edges"), edges ? 1 : 0);
    glBindVertexArray(empty_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// ---------------------------------------------------------------------------
// Minimal self-contained PNG writer (uncompressed DEFLATE stored blocks)
// ---------------------------------------------------------------------------
static uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

static void write_be32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >>  8) & 0xFFu));
    out.push_back(static_cast<uint8_t>( v        & 0xFFu));
}

static void write_png_chunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    write_be32(out, static_cast<uint32_t>(len));
    const size_t type_start = out.size();
    out.insert(out.end(), type, type + 4);
    if (len > 0) out.insert(out.end(), data, data + len);
    const uint32_t crc = crc32_update(0, out.data() + type_start, 4 + len);
    write_be32(out, crc);
}

bool Renderer::save_png_screenshot(const std::string& path, int width, int height) {
    if (width <= 0 || height <= 0) return false;

    // Read GL_RGBA + GL_UNSIGNED_BYTE (guaranteed supported on both Desktop GL 3.3 and OpenGL ES 3.0)
    const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<uint8_t> rgba(pixel_count * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

    std::vector<uint8_t> rgb(pixel_count * 3);
    for (size_t i = 0; i < pixel_count; ++i) {
        rgb[i * 3 + 0] = rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }

    // Build filtered scanlines (top-to-bottom, filter byte 0 = None)
    const size_t row_bytes = static_cast<size_t>(width) * 3;
    std::vector<uint8_t> raw;
    raw.reserve((row_bytes + 1) * static_cast<size_t>(height));
    for (int y = height - 1; y >= 0; --y) {
        raw.push_back(0);
        const uint8_t* row = rgb.data() + static_cast<size_t>(y) * row_bytes;
        raw.insert(raw.end(), row, row + row_bytes);
    }

    // Wrap raw scanlines in zlib stream using DEFLATE stored blocks (max 65535 bytes/block)
    std::vector<uint8_t> zlib_data;
    zlib_data.reserve(raw.size() + (raw.size() / 65535 + 1) * 5 + 6);
    zlib_data.push_back(0x78); // CMF
    zlib_data.push_back(0x01); // FLG (check bits valid, no dict)

    uint32_t s1 = 1, s2 = 0;
    size_t offset = 0;
    while (offset < raw.size()) {
        const size_t chunk = std::min<size_t>(65535, raw.size() - offset);
        const bool last = (offset + chunk == raw.size());
        zlib_data.push_back(last ? 0x01 : 0x00);
        const uint16_t len16 = static_cast<uint16_t>(chunk);
        const uint16_t nlen16 = static_cast<uint16_t>(~len16);
        zlib_data.push_back(static_cast<uint8_t>(len16 & 0xFFu));
        zlib_data.push_back(static_cast<uint8_t>((len16 >> 8) & 0xFFu));
        zlib_data.push_back(static_cast<uint8_t>(nlen16 & 0xFFu));
        zlib_data.push_back(static_cast<uint8_t>((nlen16 >> 8) & 0xFFu));
        zlib_data.insert(zlib_data.end(), raw.begin() + static_cast<ptrdiff_t>(offset),
                         raw.begin() + static_cast<ptrdiff_t>(offset + chunk));
        for (size_t i = 0; i < chunk; ++i) {
            s1 = (s1 + raw[offset + i]) % 65521u;
            s2 = (s2 + s1) % 65521u;
        }
        offset += chunk;
    }
    write_be32(zlib_data, (s2 << 16) | s1);

    std::vector<uint8_t> png;
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), kSig, kSig + 8);

    std::vector<uint8_t> ihdr;
    write_be32(ihdr, static_cast<uint32_t>(width));
    write_be32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(2); // color type: RGB
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    write_png_chunk(png, "IHDR", ihdr.data(), ihdr.size());
    write_png_chunk(png, "IDAT", zlib_data.data(), zlib_data.size());
    write_png_chunk(png, "IEND", nullptr, 0);

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const size_t written = std::fwrite(png.data(), 1, png.size(), f);
    std::fclose(f);
    return written == png.size();
}

} // namespace sb
