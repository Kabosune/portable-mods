/* ascii_glyphs: built-in 8x8 glyph atlas and the CPU reference of the "ASCII mode :3" post-process
 * (sandbox easter egg). The GPU shader kAsciiFsBody in shader_preamble.h mirrors asc_ramp_index and
 * asc_edge_glyph; keep the glyph indices below in sync with it. Pure C11, no GL, unit-tested. */
#ifndef ASCII_GLYPHS_H
#define ASCII_GLYPHS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASC_GLYPH_PX 8           /* each glyph is 8x8 px */
#define ASC_RAMP_COUNT 10        /* " .:-=+*#%@", darkest first */
#define ASC_GLYPH_SLASH 10       /* '/'  */
#define ASC_GLYPH_BACKSLASH 11   /* '\\' */
#define ASC_GLYPH_PIPE 12        /* '|'  */
#define ASC_GLYPH_UNDERSCORE 13  /* '_'  */
#define ASC_GLYPH_DASH 3         /* '-' (shared with the ramp) */
#define ASC_GLYPH_COUNT 14
#define ASC_ATLAS_W (ASC_GLYPH_COUNT * ASC_GLYPH_PX)
#define ASC_ATLAS_H ASC_GLYPH_PX
#define ASC_EDGE_THRESHOLD 0.45f /* Sobel magnitude (luminance units) that turns a cell into an edge glyph */

/* Character each glyph index draws (for tests / debugging). */
char asc_glyph_char(int glyph);

/* Fill an ASC_ATLAS_W x ASC_ATLAS_H single-channel atlas (row 0 = top), 255 = ink, 0 = empty.
 * Returns 0 if out is NULL or smaller than ASC_ATLAS_W * ASC_ATLAS_H bytes. */
int asc_build_atlas(uint8_t* out, size_t out_size);

/* Ink pixel count of one glyph (0..64), -1 for a bad index. */
int asc_glyph_coverage(int glyph);

/* Ramp glyph for a cell luminance in [0, 1] (clamped). */
int asc_ramp_index(float luminance);

/* Cell size in framebuffer pixels: 8 px per display-scale step (integer so glyph pixels stay crisp),
 * 8..32 px. display_scale = OS/browser content scale (1 on a plain desktop, ~2-3 on phones). */
int asc_cell_px(float display_scale);

/* Edge glyph from a cell-level Sobel gradient (gx right, gy up, luminance units), or -1 when the
 * gradient magnitude is below threshold. */
int asc_edge_glyph(float gx, float gy, float threshold);

#ifdef __cplusplus
}
#endif

#endif /* ASCII_GLYPHS_H */
