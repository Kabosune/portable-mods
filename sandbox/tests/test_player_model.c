/* Unit tests for the static player model loader (pure C11). Loads sandbox/assets/hornet/Hornet-V3.glb. */
#include "player_model.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);                  \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

static unsigned char* read_all(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* buf = n > 0 ? (unsigned char*)malloc((size_t)n) : NULL;
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *size = buf ? (size_t)n : 0;
    return buf;
}

int main(int argc, char** argv) {
    char path[1024];
    if (argc > 1) {
        snprintf(path, sizeof(path), "%s", argv[1]);
    } else {
        /* <repo>/sandbox/tests/test_player_model.c -> <repo>/sandbox/assets/hornet/Hornet-V3.glb */
        snprintf(path, sizeof(path), "%s", __FILE__);
        char* cut = strrchr(path, '/');
        char* cut2 = strrchr(path, '\\');
        if (!cut || (cut2 && cut2 > cut)) cut = cut2;
        if (cut) *cut = '\0'; else snprintf(path, sizeof(path), ".");
        strncat(path, "/../assets/hornet/Hornet-V3.glb", sizeof(path) - strlen(path) - 1);
    }

    size_t size = 0;
    unsigned char* glb = read_all(path, &size);
    CHECK(glb != NULL, "could not read %s", path);
    if (!glb) {
        printf("test_player_model: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    CHECK(size < 1024u * 1024u, "GLB stays under 1 MiB for the browser build (%u bytes)", (unsigned)size);

    pm_mesh m;
    CHECK(pm_load_glb(glb, size, 1.8f, &m) == 1, "Hornet V3 loads");
    CHECK(m.node_count == 17, "17 mesh nodes baked (got %d)", m.node_count);
    CHECK(m.tri_count > 20000 && m.tri_count < 40000, "about 28k triangles (got %u)", m.tri_count);
    CHECK(m.vert_count == m.tri_count * 3, "flat triangle list");

    /* Feet on the origin, body up to 1.8 m; the needle may reach a little below the soles. */
    float body_top = -1e9f, sole = 1e9f;
    double cx = 0, cy = 0;
    int legs = 0, bad_normals = 0, white_high = 0, white = 0;
    for (uint32_t i = 0; i < m.vert_count; ++i) {
        const pm_vertex* v = &m.verts[i];
        const float nl = sqrtf(v->nrm[0] * v->nrm[0] + v->nrm[1] * v->nrm[1] + v->nrm[2] * v->nrm[2]);
        if (fabsf(nl - 1.0f) > 1e-3f) bad_normals++;
        const int is_mask = v->col[0] > 0.9f && v->col[1] > 0.9f && v->col[2] > 0.9f;
        if (is_mask) {
            white++;
            if (v->pos[2] > 1.0f) white_high++;
            body_top = fmaxf(body_top, v->pos[2]);
        }
        if (v->pos[2] < 0.15f && v->col[0] < 0.12f && v->col[2] < 0.12f) { /* dark shins near the floor */
            sole = fminf(sole, v->pos[2]);
            cx += v->pos[0];
            cy += v->pos[1];
            legs++;
        }
    }
    CHECK(bad_normals == 0, "unit normals (%d bad)", bad_normals);
    CHECK(fabsf(m.max[2] - 1.8f) < 0.02f, "top of the mask at 1.8 m (%.3f)", m.max[2]);
    CHECK(fabsf(body_top - 1.8f) < 0.02f, "porcelain mask is the highest part (%.3f)", body_top);
    CHECK(white > 0 && white_high * 4 > white * 3, "mask sits on top (%d of %d above 1 m)", white_high, white);
    CHECK(legs > 0 && fabsf(sole) < 0.01f, "soles on z = 0 (%.4f)", sole);
    if (legs > 0) {
        CHECK(fabs(cx / legs) < 0.1 && fabs(cy / legs) < 0.1, "feet centred on the origin (%.3f, %.3f)",
              cx / legs, cy / legs);
    }
    CHECK(m.max[0] - m.min[0] < 2.0f && m.max[1] - m.min[1] < 2.0f, "footprint stays near the capsule");

    /* Eyes (obsidian) face +Y: the mean of the eye vertices sits in front of the mask centre. */
    double eye_y = 0, mask_y = 0;
    int eyes = 0, masks = 0;
    for (uint32_t i = 0; i < m.vert_count; ++i) {
        const pm_vertex* v = &m.verts[i];
        if (v->pos[2] < 1.0f) continue;
        if (v->col[0] < 0.05f && v->col[1] < 0.05f) { eye_y += v->pos[1]; eyes++; }
        if (v->col[0] > 0.9f) { mask_y += v->pos[1]; masks++; }
    }
    CHECK(eyes > 0 && masks > 0 && eye_y / eyes > mask_y / masks + 0.05, "eyes face local +Y (%.3f vs %.3f)",
          eyes ? eye_y / eyes : 0.0, masks ? mask_y / masks : 0.0);
    pm_free(&m);
    CHECK(m.verts == NULL && m.vert_count == 0, "pm_free clears the mesh");

    /* Fallback path: corrupt or truncated data fails cleanly. */
    CHECK(pm_load_glb(glb, 64, 1.8f, &m) == 0 && m.verts == NULL, "truncated GLB is rejected");
    unsigned char junk[256];
    memset(junk, 0x5a, sizeof(junk));
    CHECK(pm_load_glb(junk, sizeof(junk), 1.8f, &m) == 0, "garbage is rejected");
    CHECK(pm_load_glb(NULL, 0, 1.8f, &m) == 0, "null data is rejected");
    CHECK(pm_load_glb(glb, size, 0.0f, &m) == 0, "zero height is rejected");
    free(glb);

    printf("test_player_model: %d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
