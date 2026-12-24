// FreeType calls for src/render/font.blood. Faces are opaque handles there.
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H
#include FT_OUTLINE_H
#include <pthread.h>
#include <stdint.h>
#include <string.h>

// Threads share the library, which allows that when only one at a time opens or closes a face.
static pthread_mutex_t opening = PTHREAD_MUTEX_INITIALIZER;

static FT_Library library(void) {
    static FT_Library lib;
    if (!lib) FT_Init_FreeType(&lib);
    return lib;
}

// Opens one face of a file; collections hold several.
void *mf_font_open(const char *path, int64_t index) {
    FT_Face face = NULL;
    pthread_mutex_lock(&opening);
    int failed = FT_New_Face(library(), path, (FT_Long)index, &face);
    pthread_mutex_unlock(&opening);
    return failed ? NULL : face;
}

void mf_font_close(void *face) {
    pthread_mutex_lock(&opening);
    FT_Done_Face(face);
    pthread_mutex_unlock(&opening);
}

// Returns how many faces the file has, the face's weight (100 to 900), and whether it is italic.
// Copies its family name, NUL-terminated.
void mf_font_info(void *face, int64_t *out, uint8_t *family, size_t size) {
    FT_Face f = face;
    const TT_OS2 *os2 = FT_Get_Sfnt_Table(f, FT_SFNT_OS2);
    int64_t weight = os2 ? os2->usWeightClass : 0;
    if (weight < 1) weight = f->style_flags & FT_STYLE_FLAG_BOLD ? 700 : 400;
    out[0] = f->num_faces;
    out[1] = weight;
    out[2] = (f->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    const char *name = f->family_name ? f->family_name : "";
    size_t n = strlen(name);
    if (n >= size) n = size - 1;
    memcpy(family, name, n);
    family[n] = 0;
}

// Sets a variable font's weight axis. Does nothing to other fonts.
void mf_font_weight(void *face, int64_t weight) {
    FT_Face f = face;
    FT_MM_Var *mm = NULL;
    if (!FT_HAS_MULTIPLE_MASTERS(f) || FT_Get_MM_Var(f, &mm)) return;
    FT_Fixed at[16];
    FT_UInt n = mm->num_axis > 16 ? 16 : mm->num_axis;
    for (FT_UInt i = 0; i < n; ++i) {
        const FT_Var_Axis *a = &mm->axis[i];
        at[i] = a->def;
        if (a->tag != FT_MAKE_TAG('w', 'g', 'h', 't')) continue;
        FT_Fixed w = (FT_Fixed)(weight * 65536);
        at[i] = w < a->minimum ? a->minimum : w > a->maximum ? a->maximum : w;
    }
    FT_Set_Var_Design_Coordinates(f, n, at);
    FT_Done_MM_Var(library(), mm);
}

// Height of the capitals in parts of the font's size, or 0 when the font does not tell.
double mf_font_cap(void *face) {
    FT_Face f = face;
    if (!FT_IS_SCALABLE(f) || !f->units_per_EM) return 0;
    FT_UInt index = FT_Get_Char_Index(f, 'H');
    if (index && !FT_Load_Glyph(f, index, FT_LOAD_NO_SCALE) && f->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
        FT_BBox box;
        FT_Outline_Get_CBox(&f->glyph->outline, &box);
        if (box.yMax > 0) return (double)box.yMax / f->units_per_EM;
    }
    const TT_OS2 *os2 = FT_Get_Sfnt_Table(f, FT_SFNT_OS2);
    return os2 && os2->version >= 2 && os2->sCapHeight > 0 ? (double)os2->sCapHeight / f->units_per_EM : 0;
}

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

// Ascender, descender and height of small letters, in parts of the font's size.
void mf_font_extents(void *face, double *out) {
    FT_Face f = face;
    double em = f->units_per_EM ? f->units_per_EM : 1000;
    const TT_OS2 *os2 = FT_Get_Sfnt_Table(f, FT_SFNT_OS2);
    out[0] = f->ascender / em;
    out[1] = f->descender / em;
    out[2] = os2 && os2->version >= 2 && os2->sxHeight > 0 ? os2->sxHeight / em : 0.5;
}

typedef struct {
    double *out, em;
    size_t size, count;
} OutlineOps;

static void outline_num(OutlineOps *o, double v) {
    if (o->count < o->size) o->out[o->count] = v;
    o->count++;
}

static int outline_op(OutlineOps *o, int kind, const FT_Vector *a, const FT_Vector *b, const FT_Vector *c) {
    const FT_Vector *points[3] = {a, b, c};
    outline_num(o, kind);
    for (int i = 0; i < 3; ++i)
        if (points[i]) outline_num(o, points[i]->x / o->em), outline_num(o, points[i]->y / o->em);
    return 0;
}

static int outline_move(const FT_Vector *a, void *o) { return outline_op(o, 0, a, NULL, NULL); }
static int outline_line(const FT_Vector *a, void *o) { return outline_op(o, 1, a, NULL, NULL); }
static int outline_conic(const FT_Vector *a, const FT_Vector *b, void *o) { return outline_op(o, 2, a, b, NULL); }
static int outline_cubic(const FT_Vector *a, const FT_Vector *b, const FT_Vector *c, void *o) { return outline_op(o, 3, a, b, c); }

// Writes a code point's advance and then its outline, in parts of the font's size: 0 to move, 1 for a
// line, 2 and 3 for curves, each followed by its points. Returns how many numbers that takes, which
// may be more than there is room for, or 0 when the glyph has no outline.
int64_t mf_font_outline(void *face, uint32_t codepoint, double *out, size_t size) {
    FT_Face f = face;
    if (!FT_IS_SCALABLE(f) || !f->units_per_EM) return 0;
    FT_UInt index = FT_Get_Char_Index(f, codepoint);
    if (index == 0 && codepoint != ' ') index = FT_Get_Char_Index(f, 0xFFFD);
    if (FT_Load_Glyph(f, index, FT_LOAD_NO_SCALE) || f->glyph->format != FT_GLYPH_FORMAT_OUTLINE) return 0;
    OutlineOps o = {out, f->units_per_EM, size, 0};
    outline_num(&o, f->glyph->advance.x / o.em);
    const FT_Outline_Funcs funcs = {outline_move, outline_line, outline_conic, outline_cubic, 0, 0};
    if (FT_Outline_Decompose(&f->glyph->outline, &funcs, &o)) return 0;
    return (int64_t)o.count;
}
