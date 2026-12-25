// FreeType calls for src/render/font.blood. Faces are opaque handles there.
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H
#include FT_OUTLINE_H
#include <pthread.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void mf_shape_forget(void *face);
void mf_shape_size(void *face, int64_t size);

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
    mf_shape_forget(face);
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
    mf_shape_forget(face);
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
    if (FT_IS_SCALABLE(f)) {
        FT_Set_Char_Size(f, 0, (FT_F26Dot6)size, 72, 72);
        out[0] = f->size->metrics.ascender;
        out[1] = f->size->metrics.descender;
        out[2] = f->size->metrics.height;
    } else {
        // A font of pictures: they are scaled from the sizes it has.
        double em = f->units_per_EM ? f->units_per_EM : 1000;
        out[0] = lround(size * (f->ascender / em));
        out[1] = lround(size * (f->descender / em));
        out[2] = f->height ? lround(size * (f->height / em)) : out[0] - out[1];
    }
    mf_shape_size(face, size);
}

// The index of a character's glyph; 0 when the font lacks it.
uint32_t mf_font_index(void *face, uint32_t codepoint) { return FT_Get_Char_Index(face, codepoint); }

int32_t mf_font_color(void *face) { return FT_HAS_COLOR((FT_Face)face) != 0; }

// The last picture that was scaled, in RGBA with the color multiplied by alpha.
typedef struct {
    uint8_t *px;
    int64_t w, h;
} Scaled;
static _Thread_local Scaled scaled;

static double cubic(double x) {
    x = fabs(x);
    return x < 1 ? 1.5 * x * x * x - 2.5 * x * x + 1 : x < 2 ? -0.5 * x * x * x + 2.5 * x * x - 4 * x + 2 : 0;
}

// Scales rows of `w` pixels to `to` by Catmull-Rom, made wider when shrinking so that no pixel is
// skipped, and turns the result on its side.
static float *scale_turned(const float *src, int64_t w, int64_t h, int64_t to) {
    float *out = calloc((size_t)(to * h * 4), sizeof *out);
    double step = (double)w / to, reach = step > 1 ? step : 1;
    for (int64_t x = 0; x < to; ++x) {
        double mid = (x + 0.5) * step, sum = 0;
        int64_t first = (int64_t)floor(mid - 2 * reach), last = (int64_t)ceil(mid + 2 * reach);
        for (int64_t i = first; i <= last; ++i) sum += cubic((i + 0.5 - mid) / reach);
        for (int64_t i = first; i <= last; ++i) {
            // Beyond its edges a picture is clear.
            if (i < 0 || i >= w) continue;
            float k = (float)(cubic((i + 0.5 - mid) / reach) / sum);
            if (k == 0) continue;
            for (int64_t y = 0; y < h; ++y)
                for (int c = 0; c < 4; ++c) out[(x * h + y) * 4 + c] += k * src[(y * w + i) * 4 + c];
        }
    }
    return out;
}

// Apple marks corners of some pictures with a faint red pixel by itself, which shows when it is large.
static void clear_corners(float *px, int64_t w, int64_t h) {
    if (w < 3 || h < 3) return;
    for (int k = 0; k < 4; ++k) {
        int64_t x = k & 1 ? w - 1 : 0, y = k & 2 ? h - 1 : 0, dx = k & 1 ? -1 : 1, dy = k & 2 ? -1 : 1;
        if (px[(y * w + x + dx) * 4 + 3] || px[((y + dy) * w + x) * 4 + 3] || px[((y + dy) * w + x + dx) * 4 + 3]) continue;
        memset(px + (y * w + x) * 4, 0, 4 * sizeof *px);
    }
}

// Keeps a bitmap with colors at another size.
static void keep_scaled(const FT_Bitmap *b, int64_t w, int64_t h) {
    float *src = malloc((size_t)b->width * b->rows * 4 * sizeof *src);
    for (unsigned y = 0; y < b->rows; ++y)
        for (unsigned x = 0; x < b->width; ++x) {
            const uint8_t *p = b->buffer + (ptrdiff_t)y * b->pitch + x * 4;
            float *q = src + ((size_t)y * b->width + x) * 4;
            q[0] = p[2], q[1] = p[1], q[2] = p[0], q[3] = p[3];
        }
    clear_corners(src, b->width, b->rows);
    float *half = scale_turned(src, b->width, b->rows, w), *whole = scale_turned(half, b->rows, w, h);
    free(scaled.px);
    scaled = (Scaled){malloc((size_t)(w * h * 4)), w, h};
    for (int64_t i = 0; i < w * h; ++i) {
        float a = whole[i * 4 + 3];
        a = a < 0 ? 0 : a > 255 ? 255 : a;
        for (int c = 0; c < 3; ++c) {
            float v = whole[i * 4 + c];
            scaled.px[i * 4 + c] = (uint8_t)((v < 0 ? 0 : v > a ? a : v) + 0.5f);
        }
        scaled.px[i * 4 + 3] = (uint8_t)(a + 0.5f);
    }
    free(src);
    free(half);
    free(whole);
}

// A glyph of a font that only has pictures, from the smallest that is large enough.
static int picture_glyph(FT_Face f, uint32_t index, int64_t size, int64_t *out) {
    int best = -1;
    for (int i = 0; i < f->num_fixed_sizes; ++i) {
        FT_Pos at = f->available_sizes[i].y_ppem, had = best < 0 ? 0 : f->available_sizes[best].y_ppem;
        if (best < 0 || (had < size ? at > had : at >= size && at < had)) best = i;
    }
    if (best < 0 || FT_Select_Size(f, best) || FT_Load_Glyph(f, index, FT_LOAD_COLOR)) return 0;
    const FT_Bitmap *b = &f->glyph->bitmap;
    if (!b->width || !b->rows) {
        out[0] = out[1] = out[2] = out[3] = 0;
        return 1;
    }
    if (b->pixel_mode != FT_PIXEL_MODE_BGRA) return 0;
    double k = (double)size / f->available_sizes[best].y_ppem, px = size / 64.0;
    double top = f->glyph->bitmap_top * k;
    // Apple's pictures stand an eighth below the baseline, which FreeType does not tell.
    if (f->family_name && strstr(f->family_name, "Apple Color Emoji")) top -= px / 8;
    int64_t w = lround(b->width * k), h = lround(b->rows * k);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    keep_scaled(b, w, h);
    out[0] = w;
    out[1] = h;
    out[2] = lround(f->glyph->bitmap_left * k);
    out[3] = lround(top);
    return 2;
}

// Draws a glyph at the current size, which is `size` in 1/64 pixels: width, height, left, top.
// Returns 1 for coverage, 2 for colors, and 0 when the glyph cannot be drawn.
int32_t mf_font_glyph(void *face, uint32_t index, int64_t size, int64_t *out) {
    FT_Face f = face;
    if (!FT_IS_SCALABLE(f)) return picture_glyph(f, index, size, out);
    if (FT_Load_Glyph(f, index, FT_HAS_COLOR(f) ? FT_LOAD_COLOR : FT_LOAD_DEFAULT) || FT_Render_Glyph(f->glyph, FT_RENDER_MODE_NORMAL)) return 0;
    const FT_Bitmap *b = &f->glyph->bitmap;
    out[0] = b->width;
    out[1] = b->rows;
    out[2] = f->glyph->bitmap_left;
    out[3] = f->glyph->bitmap_top;
    if (b->pixel_mode == FT_PIXEL_MODE_BGRA) {
        // Pictures inside a scalable font come at their own size.
        double k = f->size->metrics.y_ppem ? size / 64.0 / f->size->metrics.y_ppem : 1;
        if (f->glyph->format == FT_GLYPH_FORMAT_BITMAP && b->width && b->rows) {
            out[0] = lround(b->width * k) > 0 ? lround(b->width * k) : 1;
            out[1] = lround(b->rows * k) > 0 ? lround(b->rows * k) : 1;
            keep_scaled(b, out[0], out[1]);
        }
        return 2;
    }
    return b->pixel_mode == FT_PIXEL_MODE_GRAY || b->pixel_mode == FT_PIXEL_MODE_MONO;
}

// Copies the coverage or the colors of the glyph just drawn, rows packed tightly.
void mf_font_bitmap(void *face, uint8_t *dst, size_t size) {
    const FT_Bitmap *b = &((FT_Face)face)->glyph->bitmap;
    if (b->pixel_mode == FT_PIXEL_MODE_BGRA) {
        if (scaled.px && size == (size_t)(scaled.w * scaled.h * 4)) memcpy(dst, scaled.px, size);
        return;
    }
    if (size < (size_t)b->width * b->rows) return;
    for (unsigned y = 0; y < b->rows; ++y) {
        const uint8_t *row = b->buffer + (ptrdiff_t)y * b->pitch;
        if (b->pixel_mode == FT_PIXEL_MODE_GRAY) memcpy(dst + (size_t)y * b->width, row, b->width);
        else for (unsigned x = 0; x < b->width; ++x) dst[(size_t)y * b->width + x] = row[x / 8] >> (7 - x % 8) & 1 ? 255 : 0;
    }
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

// Writes a glyph's advance and then its outline, in parts of the font's size: 0 to move, 1 for a
// line, 2 and 3 for curves, each followed by its points. Returns how many numbers that takes, which
// may be more than there is room for, or 0 when the glyph has no outline.
int64_t mf_font_outline(void *face, uint32_t index, double *out, size_t size) {
    FT_Face f = face;
    if (!FT_IS_SCALABLE(f) || !f->units_per_EM) return 0;
    if (FT_Load_Glyph(f, index, FT_LOAD_NO_SCALE) || f->glyph->format != FT_GLYPH_FORMAT_OUTLINE) return 0;
    OutlineOps o = {out, f->units_per_EM, size, 0};
    outline_num(&o, f->glyph->advance.x / o.em);
    const FT_Outline_Funcs funcs = {outline_move, outline_line, outline_conic, outline_cubic, 0, 0};
    if (FT_Outline_Decompose(&f->glyph->outline, &funcs, &o)) return 0;
    return (int64_t)o.count;
}
