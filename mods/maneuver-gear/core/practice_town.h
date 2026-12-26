// SPDX-License-Identifier: MIT
/*
 * practice_town.h - A simple town of tall blocks to fly through, as a list of boxes.
 * Used by the tests and by the sandbox, so numbers measured in one hold in the other.
 * Local frame: Z-up meters, ground at 0, the start roof is at the south end facing +Y.
 */
#ifndef PRACTICE_TOWN_H
#define PRACTICE_TOWN_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum pt_kind { PT_GROUND, PT_START, PT_TOWER, PT_TRIM, PT_BRIDGE, PT_HALL, PT_FRAME, PT_MAST, PT_LAVA, PT_KINDS } pt_kind_t;

typedef struct pt_box {
    float     center[3], half[3];
    pt_kind_t kind;
    int       shade; /* 0..4: pick a wall colour */
} pt_box_t;

#define PT_HALF_X  300.0f /* The ground reaches this far to each side */
#define PT_HALF_Y  340.0f
#define PT_START_X 0.0f
#define PT_START_Y -318.0f
#define PT_START_Z 40.0f
enum { PT_MAX_BOXES = 520 };

/* Repeatable 0..1 value per block. */
static inline float pt_pick(int a, int b, int salt) {
    unsigned h = (unsigned)(a + 40) * 73856093u ^ (unsigned)(b + 40) * 19349663u ^ (unsigned)(salt + 1) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return (float)(h & 0xFFFFu) / 65535.0f;
}

static inline void pt_put(pt_box_t* out, int* n, pt_kind_t kind, int shade, float x, float y, float z0, float hx, float hy, float height) {
    pt_box_t* b;
    if (*n >= PT_MAX_BOXES) return;
    b = &out[(*n)++];
    b->center[0] = x;
    b->center[1] = y;
    b->center[2] = z0 + height * 0.5f;
    b->half[0] = hx;
    b->half[1] = hy;
    b->half[2] = height * 0.5f;
    b->kind = kind;
    b->shade = shade;
}

/* Fills `out` (room for PT_MAX_BOXES) and returns how many there are. */
static inline int pt_build(pt_box_t* out) {
    const float pitch = 56.0f; /* Blocks about 22 m wide, 34 m of air between them */
    int n = 0, row, col;
    pt_put(out, &n, PT_GROUND, 0, 0.0f, 0.0f, -2.0f, PT_HALF_X, PT_HALF_Y, 2.0f);
    pt_put(out, &n, PT_START, 0, PT_START_X, PT_START_Y, 0.0f, 13.0f, 11.0f, PT_START_Z);
    pt_put(out, &n, PT_TRIM, 0, PT_START_X, PT_START_Y + 10.6f, PT_START_Z, 13.0f, 0.4f, 0.06f);
    for (row = 0; row < 10; ++row) {
        for (col = -5; col < 5; ++col) {
            const float x = ((float)col + 0.5f) * pitch;
            const float y = -262.0f + (float)row * pitch + (col % 2 ? 14.0f : 0.0f); /* Neighbours stand staggered */
            const int   avenue = col == -1 || col == 0;
            const int   shade = (int)(pt_pick(row, col, 3) * 4.99f);
            const float roll = pt_pick(row, col, 1);
            const float r2 = pt_pick(row, col, 2);
            if (!avenue && roll < 0.10f) continue; /* An open square */
            if (!avenue && roll < 0.22f) { /* A low hall with a mast on it */
                pt_put(out, &n, PT_HALL, shade, x, y, 0.0f, 15.0f, 13.0f, 14.0f + 6.0f * r2);
                pt_put(out, &n, PT_MAST, shade, x, y, 0.0f, 3.0f, 3.0f, 78.0f + 20.0f * r2);
            } else if (!avenue && roll < 0.36f) { /* An open frame: fly through it */
                const float h = 44.0f + 18.0f * r2;
                int k;
                for (k = 0; k < 4; ++k) {
                    pt_put(out, &n, PT_FRAME, shade, x + (k & 1 ? 13.0f : -13.0f), y + (k & 2 ? 13.0f : -13.0f), 0.0f, 2.2f, 2.2f, h);
                }
                pt_put(out, &n, PT_FRAME, shade, x, y, h, 15.6f, 15.6f, 4.0f);
            } else if (!avenue && roll < 0.52f) { /* Two slim towers with a bridge */
                const float h = 62.0f + 30.0f * r2;
                pt_put(out, &n, PT_TOWER, shade, x - 11.0f, y, 0.0f, 5.0f, 8.0f, h);
                pt_put(out, &n, PT_TOWER, shade, x + 11.0f, y, 0.0f, 5.0f, 8.0f, h + 12.0f);
                pt_put(out, &n, PT_BRIDGE, shade, x, y, h * 0.62f, 6.2f, 2.0f, 1.2f);
            } else { /* A tower, often with a narrower top */
                const float h = 46.0f + 42.0f * r2;
                const float w = 9.5f + 2.5f * pt_pick(row, col, 5);
                pt_put(out, &n, PT_TOWER, shade, x, y, 0.0f, w, w, h);
                pt_put(out, &n, PT_TRIM, shade, x, y, h, w + 0.5f, w + 0.5f, 0.7f);
                if (pt_pick(row, col, 4) > 0.4f) pt_put(out, &n, PT_TOWER, shade, x, y, h + 0.7f, w * 0.6f, w * 0.6f, 10.0f + 18.0f * r2);
            }
        }
        if (row % 3 == 1) { /* A crossing over the avenue: under it, over it or onto it */
            pt_put(out, &n, PT_BRIDGE, 1, 0.0f, -262.0f + (float)row * pitch + (row % 2 ? 7.0f : 7.0f), 34.0f + 4.0f * (float)(row % 2), 20.0f, 2.2f, 1.2f);
        }
    }
    return n;
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_TOWN_H */
