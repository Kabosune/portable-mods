#pragma once

#include <string>

namespace sb {

enum class ShaderTarget {
    DesktopGL33 = 0,
    GLES30      = 1,
};

enum class ShaderStage {
    Vertex   = 0,
    Fragment = 1,
};

constexpr ShaderTarget default_shader_target() {
#if defined(__ANDROID__) || defined(SB_USE_GLES3)
    return ShaderTarget::GLES30;
#else
    return ShaderTarget::DesktopGL33;
#endif
}

inline const char* shader_preamble(ShaderTarget target, ShaderStage stage) {
    if (target == ShaderTarget::GLES30) {
        return (stage == ShaderStage::Fragment)
            ? "#version 300 es\nprecision highp float;\nprecision highp int;\n"
            : "#version 300 es\nprecision highp float;\nprecision highp int;\n";
    }
    return "#version 330 core\n";
}

inline const char* imgui_glsl_version_string(ShaderTarget target = default_shader_target()) {
    return (target == ShaderTarget::GLES30) ? "#version 300 es" : "#version 330 core";
}

inline std::string build_shader_source(ShaderTarget target, ShaderStage stage, const char* body) {
    std::string src = shader_preamble(target, stage);
    if (body) {
        src += body;
    }
    return src;
}

// Shared GLSL 330 core / GLSL ES 300 shader bodies (version/precision preamble prepended at compile time)
inline constexpr const char* kSceneVsBody = R"(
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_nrm;
layout(location=2) in vec3 a_col;
layout(location=3) in float a_grid;

uniform mat4 u_viewProj;
uniform mat4 u_model;

out vec3 v_world;
out vec3 v_nrm;
out vec3 v_col;
out float v_grid;

void main() {
    vec4 w = u_model * vec4(a_pos, 1.0);
    v_world = w.xyz;
    v_nrm   = mat3(u_model) * a_nrm;
    v_col   = a_col;
    v_grid  = a_grid;
    gl_Position = u_viewProj * w;
}
)";

inline constexpr const char* kSceneFsBody = R"(
in vec3 v_world;
in vec3 v_nrm;
in vec3 v_col;
in float v_grid;

uniform vec3  u_eye;
uniform vec3  u_tint;
uniform float u_emissive;
uniform float u_fog_scale;

out vec4 o_color;

void main() {
    vec3 n = normalize(v_nrm);
    vec3 sun_dir = normalize(vec3(0.45, 0.35, 0.85));
    float ndl = max(dot(n, sun_dir), 0.0);
    float hemi = 0.5 + 0.5 * n.z;
    vec3 lit = v_col * (0.32 + 0.24 * hemi + 0.58 * ndl);

    // Tri-planar procedural meter checkerboard & grid line shading (Z-up meters)
    if (v_grid > 0.01) {
        vec3 an = abs(n);
        vec2 uv = (an.z >= an.x && an.z >= an.y) ? v_world.xy :
                  (an.x >= an.y)                 ? v_world.yz : v_world.xz;
        vec2 cell = floor(uv * v_grid);
        float chk = mod(cell.x + cell.y, 2.0);
        vec2 f = fract(uv * v_grid);
        float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
        float line = 1.0 - smoothstep(0.015, 0.035, edge);
        lit *= mix(0.88, 1.04, chk);
        lit = mix(lit, lit * 0.68, line * 0.55);
    }

    vec3 col = mix(lit, v_col, u_emissive) * u_tint;
    float dist = length(v_world - u_eye);
    float fog = clamp(dist * u_fog_scale, 0.0, 1.0);
    vec3 sky = vec3(0.56, 0.70, 0.84);
    o_color = vec4(mix(col, sky, fog * fog), 1.0);
}
)";

inline constexpr const char* kLineVsBody = R"(
layout(location=0) in vec3 a_pos;
layout(location=1) in vec4 a_col;
uniform mat4 u_viewProj;
out vec4 v_col;
void main() {
    v_col = a_col;
    gl_Position = u_viewProj * vec4(a_pos, 1.0);
}
)";

inline constexpr const char* kLineFsBody = R"(
in vec4 v_col;
out vec4 o_color;
void main() {
    o_color = v_col;
}
)";

inline constexpr const char* kBlitVsBody = R"(
out vec2 v_uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

inline constexpr const char* kBlitFsBody = R"(
in vec2 v_uv;
uniform sampler2D u_tex;
out vec4 o_color;
void main() {
    o_color = texture(u_tex, v_uv);
}
)";

} // namespace sb
