/* Static player model loader (pure C11, cgltf). See player_model.h. */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf/cgltf.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "player_model.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static float pm_to_display(float linear) {
    if (linear <= 0.0f) return 0.0f;
    if (linear >= 1.0f) return 1.0f;
    return linear <= 0.0031308f ? linear * 12.92f : 1.055f * powf(linear, 1.0f / 2.4f) - 0.055f;
}

static int pm_is_needle(const cgltf_node* n) {
    return n->name && strncmp(n->name, "Needle", 6) == 0;
}

static int pm_is_shin(const cgltf_node* n) {
    return n->name && strncmp(n->name, "Shin", 4) == 0;
}

/* Column-major 4x4 transform of a point / direction. */
static void pm_xform(const float m[16], const float v[3], float w, float o[3]) {
    for (int i = 0; i < 3; ++i) o[i] = m[i] * v[0] + m[4 + i] * v[1] + m[8 + i] * v[2] + m[12 + i] * w;
}

void pm_free(pm_mesh* m) {
    if (!m) return;
    free(m->verts);
    memset(m, 0, sizeof(*m));
}

int pm_load_glb(const void* data, size_t size, float target_height, pm_mesh* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!data || size < 20 || !(target_height > 0.0f)) return 0;

    cgltf_options opt;
    memset(&opt, 0, sizeof(opt));
    opt.type = cgltf_file_type_glb;
    cgltf_data* g = NULL;
    if (cgltf_parse(&opt, data, size, &g) != cgltf_result_success) return 0;
    if (cgltf_load_buffers(&opt, g, NULL) != cgltf_result_success || cgltf_validate(g) != cgltf_result_success) {
        cgltf_free(g);
        return 0;
    }

    /* Pass 1: count triangle corners. */
    size_t corners = 0;
    for (cgltf_size n = 0; n < g->nodes_count; ++n) {
        const cgltf_mesh* mesh = g->nodes[n].mesh;
        if (!mesh) continue;
        for (cgltf_size p = 0; p < mesh->primitives_count; ++p) {
            const cgltf_primitive* pr = &mesh->primitives[p];
            if (pr->type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor* pos = NULL;
            for (cgltf_size a = 0; a < pr->attributes_count; ++a)
                if (pr->attributes[a].type == cgltf_attribute_type_position) pos = pr->attributes[a].data;
            if (!pos) continue;
            corners += (pr->indices ? pr->indices->count : pos->count) / 3 * 3;
        }
    }
    if (corners == 0 || corners > 3u * 200000u) {
        cgltf_free(g);
        return 0;
    }
    pm_vertex* v = (pm_vertex*)calloc(corners, sizeof(pm_vertex));
    unsigned char* needle = (unsigned char*)calloc(corners, 1);
    unsigned char* shin = (unsigned char*)calloc(corners, 1);
    if (!v || !needle || !shin) {
        free(v); free(needle); free(shin);
        cgltf_free(g);
        return 0;
    }

    /* Pass 2: bake world transforms, glTF (x, y, z) -> contract (-x, z, y). */
    size_t k = 0;
    int nodes = 0;
    for (cgltf_size n = 0; n < g->nodes_count; ++n) {
        const cgltf_node* node = &g->nodes[n];
        const cgltf_mesh* mesh = node->mesh;
        if (!mesh) continue;
        float world[16];
        cgltf_node_transform_world(node, world);
        ++nodes;
        for (cgltf_size p = 0; p < mesh->primitives_count; ++p) {
            const cgltf_primitive* pr = &mesh->primitives[p];
            if (pr->type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = NULL, *nrm = NULL;
            for (cgltf_size a = 0; a < pr->attributes_count; ++a) {
                if (pr->attributes[a].type == cgltf_attribute_type_position) pos = pr->attributes[a].data;
                if (pr->attributes[a].type == cgltf_attribute_type_normal) nrm = pr->attributes[a].data;
            }
            if (!pos) continue;
            float col[3] = {0.8f, 0.8f, 0.8f};
            if (pr->material && pr->material->has_pbr_metallic_roughness) {
                const cgltf_float* f = pr->material->pbr_metallic_roughness.base_color_factor;
                for (int i = 0; i < 3; ++i) col[i] = pm_to_display(f[i]);
            }
            const cgltf_size count = (pr->indices ? pr->indices->count : pos->count) / 3 * 3;
            for (cgltf_size c = 0; c < count; ++c) {
                const cgltf_size idx = pr->indices ? cgltf_accessor_read_index(pr->indices, c) : c;
                float lp[3] = {0, 0, 0}, ln[3] = {0, 0, 1}, wp[3], wn[3];
                cgltf_accessor_read_float(pos, idx, lp, 3);
                if (nrm) cgltf_accessor_read_float(nrm, idx, ln, 3);
                pm_xform(world, lp, 1.0f, wp);
                pm_xform(world, ln, 0.0f, wn);
                const float len = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
                const float inv = len > 1e-12f ? 1.0f / len : 0.0f;
                pm_vertex* d = &v[k];
                d->pos[0] = -wp[0]; d->pos[1] = wp[2]; d->pos[2] = wp[1];
                d->nrm[0] = -wn[0] * inv; d->nrm[1] = wn[2] * inv; d->nrm[2] = wn[1] * inv;
                memcpy(d->col, col, sizeof(col));
                needle[k] = (unsigned char)pm_is_needle(node);
                shin[k] = (unsigned char)pm_is_shin(node);
                ++k;
            }
        }
    }
    cgltf_free(g);

    /* Body height (needle excluded) and sole midpoint (shins, else whole body). */
    float bmin[3] = {1e30f, 1e30f, 1e30f}, bmax[3] = {-1e30f, -1e30f, -1e30f};
    float smin[3] = {1e30f, 1e30f, 1e30f}, smax[3] = {-1e30f, -1e30f, -1e30f};
    int have_shin = 0;
    for (size_t i = 0; i < k; ++i) {
        if (needle[i]) continue;
        for (int a = 0; a < 3; ++a) {
            bmin[a] = fminf(bmin[a], v[i].pos[a]);
            bmax[a] = fmaxf(bmax[a], v[i].pos[a]);
            if (shin[i]) {
                smin[a] = fminf(smin[a], v[i].pos[a]);
                smax[a] = fmaxf(smax[a], v[i].pos[a]);
            }
        }
        have_shin |= shin[i];
    }
    free(needle);
    free(shin);
    const float h = bmax[2] - bmin[2];
    if (!(h > 1e-6f)) {
        free(v);
        return 0;
    }
    const float s = target_height / h;
    const float* fmin = have_shin ? smin : bmin;
    const float* fmax = have_shin ? smax : bmax;
    const float ox = 0.5f * (fmin[0] + fmax[0]), oy = 0.5f * (fmin[1] + fmax[1]), oz = bmin[2];
    for (int a = 0; a < 3; ++a) {
        out->min[a] = 1e30f;
        out->max[a] = -1e30f;
    }
    for (size_t i = 0; i < k; ++i) {
        v[i].pos[0] = (v[i].pos[0] - ox) * s;
        v[i].pos[1] = (v[i].pos[1] - oy) * s;
        v[i].pos[2] = (v[i].pos[2] - oz) * s;
        for (int a = 0; a < 3; ++a) {
            out->min[a] = fminf(out->min[a], v[i].pos[a]);
            out->max[a] = fmaxf(out->max[a], v[i].pos[a]);
        }
    }
    out->verts = v;
    out->vert_count = (uint32_t)k;
    out->tri_count = (uint32_t)(k / 3);
    out->node_count = nodes;
    return 1;
}
