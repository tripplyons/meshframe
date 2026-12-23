// FreeType calls for src/render/font.blood. Faces are opaque handles there.
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdint.h>
#include <string.h>

static FT_Library library(void) {
    static FT_Library lib;
    if (!lib) FT_Init_FreeType(&lib);
    return lib;
}

void *mf_font_open(const char *path) {
    FT_Face face = NULL;
    return FT_New_Face(library(), path, 0, &face) == 0 ? face : NULL;
}

void mf_font_close(void *face) { FT_Done_Face(face); }

// Sets the size in 1/64 pixels and returns ascender, descender and line height, also in 1/64.
void mf_font_size(void *face, int64_t size, int64_t *out) {
    FT_Face f = face;
    FT_Set_Char_Size(f, 0, (FT_F26Dot6)size, 72, 72);
    out[0] = f->size->metrics.ascender;
    out[1] = f->size->metrics.descender;
    out[2] = f->size->metrics.height;
}

// Renders a code point at the current size: width, height, left, top, advance in 1/64 pixels.
// Returns 0 when the glyph cannot be drawn.
int32_t mf_font_glyph(void *face, uint32_t codepoint, int64_t *out) {
    FT_Face f = face;
    FT_UInt index = FT_Get_Char_Index(f, codepoint);
    if (index == 0 && codepoint != ' ') index = FT_Get_Char_Index(f, 0xFFFD);
    if (FT_Load_Glyph(f, index, FT_LOAD_DEFAULT) || FT_Render_Glyph(f->glyph, FT_RENDER_MODE_NORMAL)) return 0;
    out[0] = f->glyph->bitmap.width;
    out[1] = f->glyph->bitmap.rows;
    out[2] = f->glyph->bitmap_left;
    out[3] = f->glyph->bitmap_top;
    out[4] = f->glyph->advance.x;
    return 1;
}

// Copies the coverage of the glyph just rendered, rows packed tightly.
void mf_font_bitmap(void *face, uint8_t *dst, size_t size) {
    const FT_Bitmap *b = &((FT_Face)face)->glyph->bitmap;
    if (size < (size_t)b->width * b->rows) return;
    for (unsigned y = 0; y < b->rows; ++y) memcpy(dst + (size_t)y * b->width, b->buffer + (ptrdiff_t)y * b->pitch, b->width);
}
