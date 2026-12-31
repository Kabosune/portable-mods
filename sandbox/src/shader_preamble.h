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
uniform bool u_tower;
uniform float u_clear; // 0 = solid (also when never set), 1 = invisible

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
    if (u_tower) {
        vec3 ray = normalize(v_world-u_eye);
        float dusk = smoothstep(-0.68,0.32,ray.z);
        sky = mix(vec3(.065,.045,.18),vec3(.46,.32,.66),dusk);
        sky = mix(sky,vec3(.035,.06,.21),smoothstep(.0,.55,ray.z));
        sky += vec3(.42,.33,.24)*exp(-6.0*abs(ray.z+.08));
        float moon = length(ray-normalize(vec3(.34,1.,.18)));
        sky += vec3(1.,.85,.54)*(.43*exp(-6.*moon)+1.-smoothstep(.08,.084,moon));
        fog = smoothstep(8.,80.,dist);
        col += max(0.,u_emissive-.8)*u_tint*1.5;
    }
    o_color = vec4(mix(col, sky, fog * fog), 1.0 - u_clear);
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

// Soft round clouds: a_uv is -1..1 over the square, a_mix.x = how much light it adds instead of covering
inline constexpr const char* kPuffVsBody = R"(
layout(location=0) in vec3 a_pos;
layout(location=1) in vec2 a_uv;
layout(location=2) in vec4 a_col;
layout(location=3) in float a_glow;
uniform mat4 u_viewProj;
out vec2 v_uv;
out vec4 v_col;
out float v_glow;
void main() {
    v_uv = a_uv;
    v_col = a_col;
    v_glow = a_glow;
    gl_Position = u_viewProj * vec4(a_pos, 1.0);
}
)";

inline constexpr const char* kPuffFsBody = R"(
in vec2 v_uv;
in vec4 v_col;
in float v_glow;
out vec4 o_color;
void main() {
    float k = max(0.0, 1.0 - dot(v_uv, v_uv));
    float a = v_col.a * k * k * (3.0 - 2.0 * k);
    o_color = vec4(v_col.rgb * a, a * (1.0 - v_glow));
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

// "ASCII mode :3" easter egg post-process (full-screen triangle with kBlitVsBody). Splits the frame into
// u_cell-px cells, picks a glyph from the R8 atlas built by asc_build_atlas() (ascii_glyphs.h; glyph
// indices and the ramp / edge rules below mirror asc_ramp_index / asc_edge_glyph) and tints it with the
// cell's scene color on black. u_edges adds a cell-level luminance Sobel for / \ | - _ strokes.
inline constexpr const char* kAsciiFsBody = R"(
uniform sampler2D u_scene;
uniform sampler2D u_glyphs;
uniform vec2  u_fb_size;
uniform float u_cell;
uniform int   u_edges;
out vec4 o_color;

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// Average of 4 bilinear taps (~16 px) around the cell center
vec3 cell_color(vec2 cell) {
    vec2 c = (cell + 0.5) * u_cell / u_fb_size;
    vec2 q = (0.25 * u_cell) / u_fb_size;
    return 0.25 * (texture(u_scene, c + vec2(-q.x, -q.y)).rgb + texture(u_scene, c + vec2(q.x, -q.y)).rgb +
                   texture(u_scene, c + vec2(-q.x,  q.y)).rgb + texture(u_scene, c + vec2(q.x,  q.y)).rgb);
}

void main() {
    vec2 px = gl_FragCoord.xy;
    vec2 cell = floor(px / u_cell);
    vec3 col = cell_color(cell);
    float lum = luma(col);
    int glyph = clamp(int(lum * 10.0), 0, 9);

    if (u_edges != 0) {
        float tl = luma(cell_color(cell + vec2(-1.0,  1.0)));
        float t  = luma(cell_color(cell + vec2( 0.0,  1.0)));
        float tr = luma(cell_color(cell + vec2( 1.0,  1.0)));
        float l  = luma(cell_color(cell + vec2(-1.0,  0.0)));
        float r  = luma(cell_color(cell + vec2( 1.0,  0.0)));
        float bl = luma(cell_color(cell + vec2(-1.0, -1.0)));
        float b  = luma(cell_color(cell + vec2( 0.0, -1.0)));
        float br = luma(cell_color(cell + vec2( 1.0, -1.0)));
        float gx = (tr + 2.0 * r + br) - (tl + 2.0 * l + bl);
        float gy = (tl + 2.0 * t + tr) - (bl + 2.0 * b + br);
        if (gx * gx + gy * gy > 0.45 * 0.45) {
            float a = atan(gy, gx);
            if (a < 0.0) a += 3.14159265;
            float s = a * (8.0 / 3.14159265);
            if (s < 1.0 || s >= 7.0) glyph = 12;        // '|'
            else if (s < 3.0)        glyph = 11;        // '\'
            else if (s < 5.0)        glyph = (gy > 0.0) ? 3 : 13; // '-' / '_'
            else                     glyph = 10;        // '/'
        }
    }

    // Nearest-filtered atlas lookup (atlas row 0 = glyph top, so flip the cell-local y)
    vec2 g = clamp(floor(fract(px / u_cell) * 8.0), vec2(0.0), vec2(7.0));
    vec2 atlas_px = vec2(float(glyph) * 8.0 + g.x, 7.0 - g.y) + 0.5;
    float ink = texture(u_glyphs, atlas_px / vec2(112.0, 8.0)).r;
    float peak = max(max(col.r, col.g), max(col.b, 1e-3));
    vec3 tint = mix(col, col / peak, 0.5); // brighten dim cells so sparse glyphs stay visible
    o_color = vec4(tint * ink, 1.0);
}
)";

} // namespace sb
