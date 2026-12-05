/* ascii_glyphs: see ascii_glyphs.h. */
#include "ascii_glyphs.h"

#include <math.h>
#include <string.h>

/* 8 rows of 8 columns each, '#' = ink. Ramp coverage rises strictly from ' ' to '@'. */
static const char* const kGlyphRows[ASC_GLYPH_COUNT][ASC_GLYPH_PX] = {
    {"........", "........", "........", "........", "........", "........", "........", "........"}, /* ' ' */
    {"........", "........", "........", "........", "........", "...##...", "...##...", "........"}, /* '.' */
    {"........", "...##...", "...##...", "........", "........", "...##...", "...##...", "........"}, /* ':' */
    {"........", "........", "........", ".######.", ".######.", "........", "........", "........"}, /* '-' */
    {"........", ".######.", ".######.", "........", "........", ".######.", ".######.", "........"}, /* '=' */
    {"...##...", "...##...", "...##...", "########", "########", "...##...", "...##...", "...##..."}, /* '+' */
    {"...##...", "##.##.##", ".######.", "..####..", ".######.", "##.##.##", "...##...", "........"}, /* '*' */
    {".##..##.", ".##..##.", "########", ".##..##.", ".##..##.", "########", ".##..##.", ".##..##."}, /* '#' */
    {"###...##", "###..###", ".#####..", "..####..", "..####..", ".###.###", "###..###", "##...###"}, /* '%' */
    {".######.", "########", "##....##", "##.#####", "##.#####", "##.####.", "########", ".######."}, /* '@' */
    {"......##", ".....##.", "....##..", "...##...", "..##....", ".##.....", "##......", "#......."}, /* '/' */
    {"##......", ".##.....", "..##....", "...##...", "....##..", ".....##.", "......##", ".......#"}, /* '\' */
    {"...##...", "...##...", "...##...", "...##...", "...##...", "...##...", "...##...", "...##..."}, /* '|' */
    {"........", "........", "........", "........", "........", "........", "########", "########"}, /* '_' */
};

static const char kGlyphChars[ASC_GLYPH_COUNT + 1] = " .:-=+*#%@/\\|_";

char asc_glyph_char(int glyph) {
    return (glyph >= 0 && glyph < ASC_GLYPH_COUNT) ? kGlyphChars[glyph] : '?';
}

int asc_build_atlas(uint8_t* out, size_t out_size) {
    if (!out || out_size < (size_t)ASC_ATLAS_W * ASC_ATLAS_H) return 0;
    memset(out, 0, (size_t)ASC_ATLAS_W * ASC_ATLAS_H);
    for (int g = 0; g < ASC_GLYPH_COUNT; ++g)
        for (int y = 0; y < ASC_GLYPH_PX; ++y)
            for (int x = 0; x < ASC_GLYPH_PX; ++x)
                if (kGlyphRows[g][y][x] == '#') out[y * ASC_ATLAS_W + g * ASC_GLYPH_PX + x] = 255;
    return 1;
}

int asc_glyph_coverage(int glyph) {
    if (glyph < 0 || glyph >= ASC_GLYPH_COUNT) return -1;
    int n = 0;
    for (int y = 0; y < ASC_GLYPH_PX; ++y)
        for (int x = 0; x < ASC_GLYPH_PX; ++x) n += (kGlyphRows[glyph][y][x] == '#');
    return n;
}

int asc_ramp_index(float luminance) {
    if (!(luminance > 0.0f)) return 0; /* also catches NaN */
    const int i = (int)(luminance * (float)ASC_RAMP_COUNT);
    return i >= ASC_RAMP_COUNT ? ASC_RAMP_COUNT - 1 : i;
}

int asc_cell_px(float display_scale) {
    if (!(display_scale > 1.0f)) display_scale = 1.0f;
    int steps = (int)floorf(display_scale + 0.5f);
    if (steps > 4) steps = 4;
    return ASC_GLYPH_PX * steps;
}

int asc_edge_glyph(float gx, float gy, float threshold) {
    if (!(gx * gx + gy * gy > threshold * threshold)) return -1;
    /* Gradient direction folded into [0, pi); the edge runs perpendicular to it. */
    float a = atan2f(gy, gx);
    if (a < 0.0f) a += 3.14159265f;
    const float s = a * (8.0f / 3.14159265f); /* sectors of pi/8 */
    if (s < 1.0f || s >= 7.0f) return ASC_GLYPH_PIPE;    /* horizontal gradient -> vertical edge */
    if (s < 3.0f) return ASC_GLYPH_BACKSLASH;            /* gradient up-right   -> edge up-left   */
    if (s < 5.0f) return gy > 0.0f ? ASC_GLYPH_DASH : ASC_GLYPH_UNDERSCORE; /* horizontal edge */
    return ASC_GLYPH_SLASH;                              /* gradient up-left    -> edge up-right  */
}
