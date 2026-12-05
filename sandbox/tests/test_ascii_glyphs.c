/* Unit tests for the "ASCII mode :3" glyph atlas and glyph selection (pure C11). */
#include "ascii_glyphs.h"

#include <stdio.h>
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

int main(void) {
    /* Atlas: right size, space is empty, every other glyph has ink, ramp density rises strictly. */
    static uint8_t atlas[ASC_ATLAS_W * ASC_ATLAS_H];
    CHECK(!asc_build_atlas(atlas, sizeof atlas - 1), "short buffer rejected");
    CHECK(!asc_build_atlas(NULL, sizeof atlas), "null buffer rejected");
    CHECK(asc_build_atlas(atlas, sizeof atlas), "atlas built");
    CHECK(ASC_ATLAS_W == 112 && ASC_ATLAS_H == 8, "atlas %dx%d", ASC_ATLAS_W, ASC_ATLAS_H);
    for (int g = 0; g < ASC_GLYPH_COUNT; ++g) {
        int ink = 0;
        for (int y = 0; y < ASC_ATLAS_H; ++y)
            for (int x = 0; x < ASC_GLYPH_PX; ++x) {
                const uint8_t v = atlas[y * ASC_ATLAS_W + g * ASC_GLYPH_PX + x];
                CHECK(v == 0 || v == 255, "glyph %d pixel value %d", g, v);
                ink += (v == 255);
            }
        CHECK(ink == asc_glyph_coverage(g), "glyph '%c' atlas ink %d vs coverage %d", asc_glyph_char(g), ink,
              asc_glyph_coverage(g));
        CHECK(g == 0 ? ink == 0 : ink > 0, "glyph '%c' ink %d", asc_glyph_char(g), ink);
    }
    for (int g = 1; g < ASC_RAMP_COUNT; ++g)
        CHECK(asc_glyph_coverage(g) > asc_glyph_coverage(g - 1), "ramp '%c' (%d) not denser than '%c' (%d)",
              asc_glyph_char(g), asc_glyph_coverage(g), asc_glyph_char(g - 1), asc_glyph_coverage(g - 1));
    CHECK(asc_glyph_coverage(-1) == -1 && asc_glyph_coverage(ASC_GLYPH_COUNT) == -1, "bad index coverage");
    {
        char ramp[ASC_RAMP_COUNT + 1];
        for (int g = 0; g < ASC_RAMP_COUNT; ++g) ramp[g] = asc_glyph_char(g);
        ramp[ASC_RAMP_COUNT] = '\0';
        CHECK(strcmp(ramp, " .:-=+*#%@") == 0, "ramp is '%s'", ramp);
    }
    CHECK(asc_glyph_char(ASC_GLYPH_SLASH) == '/' && asc_glyph_char(ASC_GLYPH_BACKSLASH) == '\\' &&
          asc_glyph_char(ASC_GLYPH_PIPE) == '|' && asc_glyph_char(ASC_GLYPH_UNDERSCORE) == '_' &&
          asc_glyph_char(ASC_GLYPH_DASH) == '-', "edge glyph chars");

    /* Ramp index: clamped, monotonic, black -> space, white -> '@'. */
    CHECK(asc_ramp_index(0.0f) == 0, "black -> space");
    CHECK(asc_ramp_index(-1.0f) == 0, "negative clamps");
    { volatile float z = 0.0f; CHECK(asc_ramp_index(z / z) == 0, "NaN -> space"); }
    CHECK(asc_ramp_index(1.0f) == ASC_RAMP_COUNT - 1, "white -> @");
    CHECK(asc_ramp_index(5.0f) == ASC_RAMP_COUNT - 1, "over-bright clamps");
    CHECK(asc_ramp_index(0.55f) == 5, "mid grey -> '+'");
    {
        int prev = 0;
        for (int i = 0; i <= 100; ++i) {
            const int r = asc_ramp_index((float)i / 100.0f);
            CHECK(r >= prev, "ramp not monotonic at %d", i);
            prev = r;
        }
    }

    /* Cell size: 8 px on a plain desktop, integer multiples of 8 on high-DPI, capped at 32. */
    CHECK(asc_cell_px(1.0f) == 8, "1x -> 8");
    CHECK(asc_cell_px(0.0f) == 8 && asc_cell_px(-2.0f) == 8, "bad scale -> 8");
    CHECK(asc_cell_px(1.25f) == 8, "1.25x -> 8");
    CHECK(asc_cell_px(1.5f) == 16 && asc_cell_px(2.0f) == 16, "2x -> 16");
    CHECK(asc_cell_px(2.75f) == 24, "phone 2.75x -> 24");
    CHECK(asc_cell_px(9.0f) == 32, "cap 32");

    /* Edges (gx right, gy up): weak gradients stay ramp glyphs; direction picks the stroke. */
    CHECK(asc_edge_glyph(0.1f, 0.1f, ASC_EDGE_THRESHOLD) == -1, "weak gradient");
    CHECK(asc_edge_glyph(1.0f, 0.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_PIPE, "brighter right -> |");
    CHECK(asc_edge_glyph(-1.0f, 0.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_PIPE, "brighter left -> |");
    CHECK(asc_edge_glyph(0.0f, 1.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_DASH, "brighter above -> -");
    CHECK(asc_edge_glyph(0.0f, -1.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_UNDERSCORE, "brighter below -> _");
    CHECK(asc_edge_glyph(1.0f, 1.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_BACKSLASH, "up-right gradient -> \\");
    CHECK(asc_edge_glyph(-1.0f, -1.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_BACKSLASH, "down-left gradient -> \\");
    CHECK(asc_edge_glyph(-1.0f, 1.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_SLASH, "up-left gradient -> /");
    CHECK(asc_edge_glyph(1.0f, -1.0f, ASC_EDGE_THRESHOLD) == ASC_GLYPH_SLASH, "down-right gradient -> /");

    printf("test_ascii_glyphs: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
