#include "parkour_view.h"
#include "shader_preamble.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace sb {

namespace {

// Surface styles in the shader: 0 plain, 1 floor grid, 2 slide chevrons, 3 wall-run lines, 4 glowing, 5 grapple target
const char* const kSkyFn = R"(
vec3 sky(vec3 d) {
    vec3 horizon = vec3(0.70, 0.82, 0.92);
    vec3 up   = mix(horizon, vec3(0.25, 0.47, 0.76), pow(max(d.z, 0.0), 0.55));
    vec3 down = mix(horizon, vec3(0.045, 0.075, 0.15), smoothstep(0.02, 0.62, -d.z));
    return d.z >= 0.0 ? up : down;
}
)";

const char* const kSkyVs = R"(
uniform vec3 u_right;
uniform vec3 u_up;
uniform vec3 u_fwd;
out vec3 v_dir;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;
    v_dir = u_fwd + u_right * p.x + u_up * p.y;
    gl_Position = vec4(p, 0.0, 1.0);
}
)";

const char* const kSkyFs = R"(
in vec3 v_dir;
out vec4 o_color;
void main() { o_color = vec4(sky(normalize(v_dir)), 1.0); }
)";

const char* const kCourseVs = R"(
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_nrm;
layout(location=2) in vec3 a_col;
layout(location=3) in vec4 a_face;
layout(location=4) in vec2 a_style;
uniform mat4 u_viewProj;
uniform vec3 u_eye;
out vec3 v_rel;
out vec3 v_nrm;
out vec3 v_col;
out vec4 v_face;
out vec2 v_style;
void main() {
    v_rel   = a_pos - u_eye; // camera-relative, so long runs do not shimmer
    v_nrm   = a_nrm;
    v_col   = a_col;
    v_face  = a_face;
    v_style = a_style;
    gl_Position = u_viewProj * vec4(v_rel, 1.0);
}
)";

const char* const kCourseFs = R"(
in vec3 v_rel;
in vec3 v_nrm;
in vec3 v_col;
in vec4 v_face;
in vec2 v_style;
uniform float u_clock;
uniform vec2  u_fog;
out vec4 o_color;

float band(float x, float w, float soft) { return 1.0 - smoothstep(w, w + soft, abs(x)); }

void main() {
    vec3 n = normalize(v_nrm);
    float dist = length(v_rel);
    float soft = 0.01 + dist * 0.0025; // lines soften with distance instead of flickering
    float ndl  = max(dot(n, normalize(vec3(0.45, 0.35, 0.85))), 0.0);
    vec3 col = v_col * (0.34 + 0.26 * (0.5 + 0.5 * n.z) + 0.52 * ndl);

    float fine = 1.0 - smoothstep(25.0, 70.0, dist);
    if (v_style.x > 0.5 && v_style.x < 1.5) {
        vec2 g = abs(fract(v_face.xy * 0.5 + 0.5) - 0.5) * 2.0;
        col *= 1.0 - 0.16 * fine * max(band(g.x, 0.02, soft), band(g.y, 0.02, soft));
    } else if (v_style.x > 1.5 && v_style.x < 2.5) {
        float c = fract((v_face.y + abs(v_face.x)) / 2.2); // arrows point down the slope
        col = mix(col, vec3(0.93, 1.0, 0.98), 0.62 * band(c - 0.5, 0.13, 0.03 + soft * 0.4));
    } else if (v_style.x > 2.5 && v_style.x < 3.5) {
        float h = abs(fract(v_face.y / 1.5) - 0.5) * 1.5;
        col = mix(col, v_col * 0.62, 0.55 * fine * band(h, 0.05, soft));
    } else if (v_style.x > 4.5) { // rings to aim at; lit by itself so it reads from any side
        float ring = length(v_face.xy / v_face.zw);
        col = mix(v_col, vec3(1.0, 0.92, 1.0), band(ring - 0.62, 0.09, 0.05) + band(ring, 0.2, 0.05));
    } else if (v_style.x > 3.5) {
        col = v_col;
    }

    // Bright rim on every face: the shape reads before the colour does
    vec2 e = v_face.zw - abs(v_face.xy);
    float rim = 1.0 - smoothstep(0.05 + dist * 0.0012, 0.07 + dist * 0.0036, min(e.x, e.y));
    col = mix(col, mix(v_col, vec3(1.0), 0.72), rim * (v_style.x > 3.5 && v_style.x < 4.5 ? 0.0 : 0.85));

    float fog = smoothstep(u_fog.x, u_fog.y, dist);
    float appear = clamp((u_clock - v_style.y) / 0.7, 0.0, 1.0);
    o_color = vec4(mix(col, sky(v_rel / max(dist, 1e-3)), max(fog, 1.0 - appear)), 1.0);
}
)";

GLuint compile(GLenum type, const std::string& src) {
    const GLuint s = glCreateShader(type);
    const char*  p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[parkour] shader error: %s\n", log);
    }
    return s;
}

GLuint link(const char* vs, const std::string& fs) {
    const ShaderTarget target = default_shader_target();
    const GLuint v = compile(GL_VERTEX_SHADER, build_shader_source(target, ShaderStage::Vertex, vs));
    const GLuint f = compile(GL_FRAGMENT_SHADER, build_shader_source(target, ShaderStage::Fragment, fs.c_str()));
    const GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok) return p;
    glDeleteProgram(p);
    return 0;
}

struct Look {
    Vec3  color;
    float style;
};

Look piece_look(const PkgPiece& p) {
    switch (p.kind) {
    case PKG_START:      return {{0.78f, 0.86f, 0.95f}, 1.0f};
    case PKG_SLIDE_RAMP: return {{0.06f, 0.62f, 0.64f}, 2.0f};
    case PKG_WALL:       return {{1.00f, 0.42f, 0.10f}, 3.0f};
    case PKG_LEDGE:      return {{0.98f, 0.80f, 0.22f}, 1.0f};
    case PKG_FINISH:     return {{0.22f, 0.86f, 0.42f}, 1.0f};
    case PKG_ANCHOR:     return {{0.90f, 0.10f, 0.78f}, 5.0f};
    case PKG_PLATFORM:
    default:             return {p.section % 2u ? Vec3{0.86f, 0.89f, 0.93f} : Vec3{0.95f, 0.95f, 0.93f}, 1.0f};
    }
}

} // namespace

bool ParkourView::init() {
    if (scene_) return true;
    if (failed_) return false;
    scene_ = link(kCourseVs, std::string(kSkyFn) + kCourseFs);
    sky_   = link(kSkyVs, std::string(kSkyFn) + kSkyFs);
    failed_ = !scene_ || !sky_;
    if (failed_) return false;
    glGenVertexArrays(1, &empty_vao_);
    for (Mesh* m : {&course_, &moving_}) {
        glGenVertexArrays(1, &m->vao);
        glGenBuffers(1, &m->vbo);
        glBindVertexArray(m->vao);
        glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
        const int sizes[5] = {3, 3, 3, 4, 2};
        size_t at = 0;
        for (GLuint i = 0; i < 5; ++i) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(at * sizeof(float)));
            at += static_cast<size_t>(sizes[i]);
        }
    }
    glBindVertexArray(0);
    return true;
}

void ParkourView::shutdown() {
    if (!scene_) return;
    glDeleteProgram(scene_);
    glDeleteProgram(sky_);
    glDeleteVertexArrays(1, &empty_vao_);
    for (Mesh* m : {&course_, &moving_}) {
        glDeleteVertexArrays(1, &m->vao);
        glDeleteBuffers(1, &m->vbo);
    }
    scene_ = sky_ = 0;
}

void ParkourView::add_box(std::vector<Vertex>& out, Vec3 c, Vec3 half, Vec3 r, Vec3 f, Vec3 u, Vec3 color, float style, float born) {
    const Vec3  axis[3] = {r, f, u};
    const float h[3]    = {half.x, half.y, half.z};
    for (int k = 0; k < 3; ++k) {
        // The face's own axes: "y" is up on the sides and along the course on top
        const int a = k == 0 ? 1 : 0;
        const int b = k == 2 ? 1 : 2;
        for (int side = -1; side <= 1; side += 2) {
            const Vec3 n   = axis[k] * static_cast<float>(side);
            const Vec3 mid = c + n * h[k];
            const float corner[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
            // Markings belong on the surface the player uses: tops of floors and ramps, sides of walls
            const bool top = k == 2 && side > 0;
            const float st = style == 3.0f ? (k == 0 ? 3.0f : 0.0f) : (style > 3.5f || top ? style : 0.0f);
            for (const auto& q : corner) {
                const Vec3 p = mid + axis[a] * (q[0] * h[a]) + axis[b] * (q[1] * h[b]);
                out.push_back({{p.x, p.y, p.z}, {n.x, n.y, n.z}, {color.x, color.y, color.z},
                               {q[0] * h[a], q[1] * h[b], h[a], h[b]}, {st, born}});
            }
        }
    }
}

void ParkourView::upload(Mesh& mesh, const std::vector<Vertex>& verts) {
    mesh.count = static_cast<int>(verts.size());
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)), verts.data(), GL_DYNAMIC_DRAW);
}

void ParkourView::draw(const ParkourMode& mode, Vec3 eye, const CameraBasis& basis, float fovy_deg, float aspect,
                       const std::vector<RenderBox>& marks, const std::vector<OrientedBeam>& beams, int vp_w, int vp_h) {
    glViewport(0, 0, vp_w, vp_h);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glClearColor(0.70f, 0.82f, 0.92f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!init()) return;

    glDisable(GL_DEPTH_TEST);
    glUseProgram(sky_);
    const float th = std::tan(0.5f * fovy_deg * kDegToRad);
    const Vec3 r = basis.right * (th * aspect), u = basis.up * th;
    glUniform3f(glGetUniformLocation(sky_, "u_right"), r.x, r.y, r.z);
    glUniform3f(glGetUniformLocation(sky_, "u_up"), u.x, u.y, u.z);
    glUniform3f(glGetUniformLocation(sky_, "u_fwd"), basis.forward.x, basis.forward.y, basis.forward.z);
    glBindVertexArray(empty_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    if (version_ != mode.pieces_version) {
        version_ = mode.pieces_version;
        scratch_.clear();
        for (const ParkourMode::Piece& item : mode.pieces) {
            const PkgPiece& p = item.piece;
            float ax[3], ay[3], az[3];
            pkg_piece_axes(&p, ax, ay, az);
            const Vec3 pr{ax[0], ax[1], ax[2]}, pf{ay[0], ay[1], ay[2]}, pu{az[0], az[1], az[2]};
            const Vec3 c{p.center[0], p.center[1], p.center[2]}, half{p.half[0], p.half[1], p.half[2]};
            const Look  look  = piece_look(p);
            const float born  = static_cast<float>(item.born);
            add_box(scratch_, c, half, pr, pf, pu, look.color * (p.optional ? 0.82f : 1.0f), look.style, born);
            if (p.kind == PKG_FINISH) { // the gate, for looks only
                const Vec3 glow{0.45f, 1.00f, 0.62f};
                const Vec3 base = c + pu * half.z;
                for (const float s : {-1.0f, 1.0f}) {
                    add_box(scratch_, base + pr * (s * (half.x - 0.15f)) + pu * 2.4f, {0.15f, 0.15f, 2.4f}, pr, pf, pu, glow, 4.0f, born);
                }
                add_box(scratch_, base + pu * 4.95f, {half.x, 0.15f, 0.15f}, pr, pf, pu, glow, 4.0f, born);
            }
        }
        upload(course_, scratch_);
    }

    scratch_.clear();
    const float old = -10.0f;
    for (const RenderBox& b : marks) {
        const float s = std::sin(b.yaw_rad), k = std::cos(b.yaw_rad);
        add_box(scratch_, b.center, b.half, {k, s, 0.0f}, {-s, k, 0.0f}, {0.0f, 0.0f, 1.0f}, b.color, 4.0f, old);
    }
    for (const OrientedBeam& b : beams) {
        const Vec3  d   = b.end - b.start;
        const float len = length(d);
        if (len < 1e-4f) continue;
        const Vec3 fwd   = d / len;
        const Vec3 right = normalize(cross(fwd, std::fabs(fwd.z) < 0.95f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f}));
        add_box(scratch_, (b.start + b.end) * 0.5f, {b.radius, len * 0.5f, b.radius}, right, fwd, cross(right, fwd), b.color, 4.0f, old);
    }
    if (!scratch_.empty()) upload(moving_, scratch_);
    else moving_.count = 0;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glUseProgram(scene_);
    const Mat4 vp = mat4_mul(mat4_perspective(fovy_deg, aspect, 0.08f, 450.0f),
                             mat4_view_from_basis({0.0f, 0.0f, 0.0f}, basis.right, basis.up, basis.forward));
    glUniformMatrix4fv(glGetUniformLocation(scene_, "u_viewProj"), 1, GL_FALSE, vp.m);
    glUniform3f(glGetUniformLocation(scene_, "u_eye"), eye.x, eye.y, eye.z);
    glUniform1f(glGetUniformLocation(scene_, "u_clock"), static_cast<float>(mode.clock));
    glUniform2f(glGetUniformLocation(scene_, "u_fog"), kParkourFogStart, kParkourFogEnd);
    for (const Mesh* m : {&course_, &moving_}) {
        if (m->count == 0) continue;
        glBindVertexArray(m->vao);
        glDrawArrays(GL_TRIANGLES, 0, m->count);
    }
    glBindVertexArray(0);
}

} // namespace sb
