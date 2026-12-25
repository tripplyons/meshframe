// Shaping with HarfBuzz for src/render/shape.blood, and which installed font has which characters.
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include <dirent.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

#include "harfbuzz/src/hb.h"
#include "harfbuzz/src/hb-ft.h"
#include "harfbuzz/src/hb-ot.h"

uint32_t mf_char_props(uint32_t cp);
void *mf_font_open(const char *path, int64_t index);
void mf_font_close(void *face);
void mf_font_info(void *face, int64_t *out, uint8_t *family, size_t size);

// ---- Shaping ----

// The shaper's view of a face, made when it is first needed and kept with the face. Its advances are
// not rounded to whole pixels, so a small preview breaks lines where the full size does. Fonts of pictures
// have a few sizes only, and are scaled from those, so their advances come from the font's own table.
static hb_font_t *shaper(FT_Face f) {
    if (!f->generic.data) {
        hb_font_t *font;
        if (FT_IS_SCALABLE(f)) {
            font = hb_ft_font_create(f, NULL);
            hb_ft_font_set_load_flags(font, FT_LOAD_NO_HINTING);
        } else {
            hb_face_t *face = hb_ft_face_create(f, NULL);
            font = hb_font_create(face);
            hb_face_destroy(face);
        }
        f->generic.data = font;
    }
    return f->generic.data;
}

// Called before a face closes, and when its weight changes.
void mf_shape_forget(void *face) {
    FT_Face f = face;
    if (f->generic.data) hb_font_destroy(f->generic.data);
    f->generic.data = NULL;
}

// Tells the shaper of a face's new size, in 1/64 pixels.
void mf_shape_size(void *face, int64_t size) {
    FT_Face f = face;
    if (!f->generic.data) return;
    if (FT_IS_SCALABLE(f)) hb_ft_font_changed(f->generic.data);
    else hb_font_set_scale(f->generic.data, (int)size, (int)size);
}

// Shapes text[from..to) of `n` code points in one direction and script at the face's size, seeing the
// rest of the text around it. Writes 5 numbers for each glyph, from left to right: its index, the code
// point it starts at, and its advance and offsets in 1/64 pixels. Returns how many glyphs there are,
// which may be more than there is room for. `flags`: 1 right to left, 2 no ligatures, 4 no contextual
// alternates, which some fonts of Latin letters use to restyle signs.
int64_t mf_shape(void *face, int64_t size, const uint32_t *text, size_t n, uint64_t from, uint64_t to, uint32_t script, uint32_t flags, int32_t *out, size_t room) {
    FT_Face f = face;
    hb_font_t *font = shaper(f);
    if (!FT_IS_SCALABLE(f)) hb_font_set_scale(font, (int)size, (int)size);
    static _Thread_local hb_buffer_t *b;
    if (!b) b = hb_buffer_create();
    hb_buffer_clear_contents(b);
    hb_buffer_add_codepoints(b, text, (int)n, (unsigned)from, (int)(to - from));
    hb_buffer_set_direction(b, flags & 1 ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_set_script(b, (hb_script_t)script);
    // Not the computer's own language, which would make pictures differ between computers.
    hb_buffer_set_language(b, hb_language_from_string("und", -1));
    hb_buffer_set_cluster_level(b, HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES);
    hb_feature_t features[3];
    unsigned count = 0;
#define OFF(a, b_, c, d) features[count++] = (hb_feature_t){HB_TAG(a, b_, c, d), 0, HB_FEATURE_GLOBAL_START, HB_FEATURE_GLOBAL_END}
    if (flags & 2) { OFF('l', 'i', 'g', 'a'); OFF('c', 'l', 'i', 'g'); }
    if (flags & 4) OFF('c', 'a', 'l', 't');
#undef OFF
    hb_shape(font, b, features, count);
    unsigned len;
    const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(b, &len);
    const hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(b, &len);
    for (unsigned i = 0; i < len && (size_t)(i + 1) * 5 <= room; ++i) {
        out[i * 5] = (int32_t)info[i].codepoint;
        out[i * 5 + 1] = (int32_t)info[i].cluster;
        out[i * 5 + 2] = pos[i].x_advance;
        out[i * 5 + 3] = pos[i].x_offset;
        out[i * 5 + 4] = pos[i].y_offset;
    }
    return len;
}

// The script of a character as its four letters: Zyyy for signs that all share, Zinh for marks.
uint32_t mf_char_script(uint32_t cp) { return hb_unicode_script(hb_unicode_funcs_get_default(), cp); }

// ---- Coverage ----

typedef int (*Has)(void *of, uint32_t cp);

// Whether a font has all characters of a cluster, or the letters they are put together from or make.
static int has_all(Has has, void *of, const uint32_t *text, size_t n) {
    hb_unicode_funcs_t *u = hb_unicode_funcs_get_default();
    for (size_t i = 0; i < n; ++i) {
        uint32_t cp = text[i], a, b, whole;
        if (mf_char_props(cp) >> 17 & 1 || has(of, cp)) {
            // A letter without its mark may still exist as one.
            continue;
        }
        if (i > 0 && hb_unicode_compose(u, text[i - 1], cp, &whole) && has(of, whole)) continue;
        if (hb_unicode_decompose(u, cp, &a, &b) && has(of, a) && (!b || has(of, b))) continue;
        return 0;
    }
    return 1;
}

static int face_has(void *of, uint32_t cp) {
    FT_UInt index = FT_Get_Char_Index(of, cp);
    return index != 0;
}
static int set_has(void *of, uint32_t cp) { return hb_set_has(of, cp); }

int32_t mf_font_has(void *face, const uint32_t *text, size_t n) { return has_all(face_has, face, text, n); }

// ---- Installed fonts ----

typedef struct {
    char *path;
    char family[128];
    int64_t index, weight, italic, color;
    // What it has, read when first asked.
    hb_set_t *has;
} Installed;

static pthread_mutex_t listing = PTHREAD_MUTEX_INITIALIZER;
static Installed *installed;
static size_t installed_count, installed_room;
static int listed;

static char **paths;
static size_t path_count, path_room;

static int is_font(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && dot != name && (!strcasecmp(dot, ".ttf") || !strcasecmp(dot, ".otf") || !strcasecmp(dot, ".ttc"));
}

static void find_paths(const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        char path[4096];
        if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= sizeof path) continue;
        struct stat s;
        if (stat(path, &s)) continue;
        if (S_ISDIR(s.st_mode)) {
            if (depth > 0) find_paths(path, depth - 1);
        } else if (is_font(e->d_name)) {
            if (path_count == path_room) paths = realloc(paths, (path_room = path_room ? path_room * 2 : 256) * sizeof *paths);
            paths[path_count++] = strdup(path);
        }
    }
    closedir(d);
}

static int by_text(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

// Opens every installed font once in the life of the program, which takes some 30 ms for 800 faces.
static void list_fonts(void) {
    if (listed) return;
    listed = 1;
    const char *home = getenv("HOME");
    if (!home || !*home) home = "/";
    const char *dirs[] = {"/System/Library/Fonts", "/Library/Fonts", "~/Library/Fonts", "/usr/share/fonts", "/usr/local/share/fonts", "~/.fonts", "~/.local/share/fonts"};
    for (size_t i = 0; i < sizeof dirs / sizeof *dirs; ++i) {
        char path[4096];
        if (dirs[i][0] == '~') snprintf(path, sizeof path, "%s%s", home, dirs[i] + 1);
        else snprintf(path, sizeof path, "%s", dirs[i]);
        find_paths(path, 3);
    }
    if (path_count) qsort(paths, path_count, sizeof *paths, by_text);
    for (size_t p = 0; p < path_count; ++p) {
        for (int64_t i = 0, faces = 1; i < faces; ++i) {
            FT_Face f = mf_font_open(paths[p], i);
            if (!f) break;
            if (installed_count == installed_room) installed = realloc(installed, (installed_room = installed_room ? installed_room * 2 : 512) * sizeof *installed);
            Installed *x = &installed[installed_count++];
            int64_t info[3];
            memset(x, 0, sizeof *x);
            x->path = paths[p];
            x->index = i;
            mf_font_info(f, info, (uint8_t *)x->family, sizeof x->family);
            faces = info[0];
            x->weight = info[1];
            x->italic = info[2];
            x->color = FT_HAS_COLOR(f) != 0;
            mf_font_close(f);
        }
    }
}

int64_t mf_installed_count(void) {
    pthread_mutex_lock(&listing);
    list_fonts();
    int64_t n = (int64_t)installed_count;
    pthread_mutex_unlock(&listing);
    return n;
}

// The place in its file, weight, slant and whether it has colors, then family name and path, each
// NUL-terminated. Call mf_installed_count first; the list does not change after that.
void mf_installed_info(int64_t at, int64_t *out, uint8_t *family, size_t family_size, uint8_t *path, size_t path_size) {
    const Installed *x = &installed[at];
    out[0] = x->index;
    out[1] = x->weight;
    out[2] = x->italic;
    out[3] = x->color;
    snprintf((char *)family, family_size, "%s", x->family);
    snprintf((char *)path, path_size, "%s", x->path);
}

int32_t mf_installed_has(int64_t at, const uint32_t *text, size_t n) {
    pthread_mutex_lock(&listing);
    Installed *x = &installed[at];
    if (!x->has) {
        hb_blob_t *blob = hb_blob_create_from_file(x->path);
        hb_face_t *face = hb_face_create(blob, (unsigned)x->index);
        x->has = hb_set_create();
        hb_face_collect_unicodes(face, x->has);
        hb_face_destroy(face);
        hb_blob_destroy(blob);
    }
    int32_t yes = has_all(set_has, x->has, text, n);
    pthread_mutex_unlock(&listing);
    return yes;
}

// ---- Words without spaces ----

// Thai, Lao, Khmer and Burmese write no spaces between words. Marks in `out` each code point of the
// text, all of it such letters, that starts a word. macOS has dictionaries for these. Elsewhere Thai
// and Lao break before a vowel that is written ahead of its syllable, and the others nowhere.
void mf_word_starts(const uint32_t *text, size_t n, uint8_t *out, size_t room) {
    if (room < n) return;
    memset(out, 0, n);
#ifdef __APPLE__
    UniChar *units = malloc(n * 2 * sizeof *units);
    size_t *from = malloc((n * 2 + 1) * sizeof *from);
    CFIndex count = 0;
    for (size_t i = 0; i < n; ++i) {
        from[count] = i;
        if (text[i] >= 0x10000) {
            units[count++] = (UniChar)(0xD7C0 + (text[i] >> 10));
            from[count] = i;
            units[count++] = (UniChar)(0xDC00 + (text[i] & 0x3FF));
        } else {
            units[count++] = (UniChar)text[i];
        }
    }
    CFStringRef s = CFStringCreateWithCharacters(NULL, units, count);
    CFLocaleRef locale = CFLocaleCreate(NULL, CFSTR("th"));
    CFStringTokenizerRef words = CFStringTokenizerCreate(NULL, s, CFRangeMake(0, count), kCFStringTokenizerUnitWord, locale);
    while (CFStringTokenizerAdvanceToNextToken(words) != kCFStringTokenizerTokenNone) {
        CFRange r = CFStringTokenizerGetCurrentTokenRange(words);
        if (r.location >= 0 && r.location < count) out[from[r.location]] = 1;
    }
    CFRelease(words);
    CFRelease(locale);
    CFRelease(s);
    free(from);
    free(units);
#else
    for (size_t i = 1; i < n; ++i) out[i] = (text[i] >= 0xE40 && text[i] <= 0xE44) || (text[i] >= 0xEC0 && text[i] <= 0xEC4);
#endif
}
