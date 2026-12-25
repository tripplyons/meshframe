// Writes animated GIFs. A run of frames shares 256 colors, picked from all of them, and a new run starts at
// a cut or when enough frames wait. Colors in between are mixed from two in a fixed pattern, so that what
// holds still does not flicker. A frame holds only what changed since the one before.
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Frames that wait for their colors, in bytes.
enum { MOST_BYTES = 96 << 20 };
// Colors are counted with 6 bits a channel.
enum { BINS = 1 << 18, CLEAR = 256 };

typedef struct {
    uint64_t count, r, g, b;
} Bin;
typedef struct {
    uint32_t color; // with a mark that it is there
    uint8_t first, second, part;
} Mixed;
typedef struct {
    int x0, y0, x1, y1;
} Box;

typedef struct {
    FILE *file;
    int w, h, alpha;
    double fps;
    // Straight RGB with 255 or 0 for alpha.
    uint8_t **waiting;
    int count, room;
    // The last frame that has a place in the file, not written while nothing after it changed.
    uint32_t *shown;   // what the viewer sees with it, in RGBA
    uint32_t *source;  // what it was made of
    uint8_t *indexes;  // its pixels by color; `see_through` for those that stay
    uint8_t palette[768];
    int see_through, held;
    Box box;
    int64_t start, number; // hundredths of a second, and frames so far
    Mixed *mixed;
    uint32_t *next;
    uint8_t *next_indexes;
} Gif;

static void say(char *err, size_t n, const char *what, const char *more) { snprintf(err, n, "%s%s", what, more); }

void mf_gif_close(Gif *g) {
    if (!g) return;
    for (int i = 0; i < g->count; ++i) free(g->waiting[i]);
    free(g->waiting);
    free(g->shown);
    free(g->source);
    free(g->indexes);
    free(g->mixed);
    free(g->next);
    free(g->next_indexes);
    if (g->file) fclose(g->file);
    free(g);
}

static void put16(FILE *f, int v) { fputc(v & 255, f), fputc(v >> 8 & 255, f); }

Gif *mf_gif_open(const char *path, int32_t w, int32_t h, double fps, int32_t alpha, char *err, size_t n) {
    Gif *g = calloc(1, sizeof *g);
    size_t size = (size_t)w * h;
    if (!g) goto memory;
    g->w = w, g->h = h, g->fps = fps, g->alpha = alpha;
    g->shown = calloc(size, 4);
    g->source = calloc(size, 4);
    g->next = calloc(size, 4);
    g->indexes = calloc(size, 1);
    g->next_indexes = calloc(size, 1);
    g->mixed = calloc(1 << 16, sizeof *g->mixed);
    if (!g->shown || !g->source || !g->next || !g->indexes || !g->next_indexes || !g->mixed) goto memory;
    if (!(g->file = fopen(path, "wb"))) {
        snprintf(err, n, "cannot write %s: %s", path, strerror(errno));
        mf_gif_close(g);
        return NULL;
    }
    // No colors for the whole file, then a mark that it plays without end.
    fwrite("GIF89a", 1, 6, g->file);
    put16(g->file, w), put16(g->file, h);
    fwrite("\x70\0\0" "\x21\xff\x0b" "NETSCAPE2.0" "\x03\x01\0\0\0", 1, 22, g->file);
    return g;
memory:
    say(err, n, "there is no memory for the GIF", "");
    mf_gif_close(g);
    return NULL;
}

// ---- Colors ----

typedef struct {
    int from, to; // in the list of bins
    double spread;
    int axis;
} Part;

static double weight(const Bin *b) { return sqrt((double)b->count); }
static double mean(const Bin *b, int axis) { return (double)(axis == 0 ? b->r : axis == 1 ? b->g : b->b) / b->count; }

// How far the colors of a part are from their middle, and in which channel most. Large flat areas count for
// more, but by their root, so that small things keep colors of their own.
static void measure_part(Part *p, Bin **bins) {
    static const double see[3] = {0.7, 1.0, 0.5};
    double all = 0, most = -1;
    p->spread = 0;
    for (int i = p->from; i < p->to; ++i) all += weight(bins[i]);
    for (int c = 0; c < 3; ++c) {
        double sum = 0, square = 0;
        for (int i = p->from; i < p->to; ++i) {
            double v = mean(bins[i], c), k = weight(bins[i]);
            sum += v * k, square += v * v * k;
        }
        double off = fmax(0, square - sum * sum / all) * see[c];
        p->spread += off;
        if (off > most) most = off, p->axis = c;
    }
}

static int by_r(const void *a, const void *b) { double x = mean(*(Bin *const *)a, 0) - mean(*(Bin *const *)b, 0); return x < 0 ? -1 : x > 0 ? 1 : *(Bin *const *)a < *(Bin *const *)b ? -1 : 1; }
static int by_g(const void *a, const void *b) { double x = mean(*(Bin *const *)a, 1) - mean(*(Bin *const *)b, 1); return x < 0 ? -1 : x > 0 ? 1 : *(Bin *const *)a < *(Bin *const *)b ? -1 : 1; }
static int by_b(const void *a, const void *b) { double x = mean(*(Bin *const *)a, 2) - mean(*(Bin *const *)b, 2); return x < 0 ? -1 : x > 0 ? 1 : *(Bin *const *)a < *(Bin *const *)b ? -1 : 1; }

// Picks up to `most` colors for the waiting frames. Returns how many, or -1 without memory.
static int pick_colors(Gif *g, int most, uint8_t *palette) {
    Bin *bins = calloc(BINS, sizeof *bins);
    Bin **list = malloc(BINS * sizeof *list);
    size_t size = (size_t)g->w * g->h;
    int used = 0, parts = 0;
    Part part[256];
    if (!bins || !list) {
        free(bins), free(list);
        return -1;
    }
    for (int k = 0; k < g->count; ++k) {
        const uint8_t *p = g->waiting[k];
        for (size_t i = 0; i < size; ++i, p += 4) {
            if (!p[3]) continue;
            Bin *b = &bins[(p[0] >> 2) << 12 | (p[1] >> 2) << 6 | p[2] >> 2];
            ++b->count, b->r += p[0], b->g += p[1], b->b += p[2];
        }
    }
    for (int i = 0; i < BINS; ++i)
        if (bins[i].count) list[used++] = &bins[i];
    if (used) {
        part[parts++] = (Part){0, used, 0, 0};
        measure_part(&part[0], list);
    }
    while (parts < most) {
        int widest = -1;
        for (int i = 0; i < parts; ++i)
            if (part[i].to - part[i].from > 1 && (widest < 0 || part[i].spread > part[widest].spread)) widest = i;
        if (widest < 0 || part[widest].spread <= 0) break;
        // Cut in two at the middle of the colors, where the two halves are closest to theirs.
        Part *p = &part[widest];
        qsort(list + p->from, (size_t)(p->to - p->from), sizeof *list, p->axis == 0 ? by_r : p->axis == 1 ? by_g : by_b);
        double all = 0, total = 0, sum = 0, before = 0, best = -1;
        for (int i = p->from; i < p->to; ++i) all += weight(list[i]), total += weight(list[i]) * mean(list[i], p->axis);
        int at = p->from + 1;
        for (int i = p->from; i < p->to - 1; ++i) {
            double k = weight(list[i]);
            before += k, sum += k * mean(list[i], p->axis);
            double gain = sum * sum / before + (total - sum) * (total - sum) / (all - before);
            if (gain > best) best = gain, at = i + 1;
        }
        part[parts] = (Part){at, p->to, 0, 0};
        p->to = at;
        measure_part(p, list);
        measure_part(&part[parts++], list);
    }
    for (int i = 0; i < parts; ++i) {
        uint64_t count = 0, r = 0, gr = 0, b = 0;
        const Bin *top = list[part[i].from];
        for (int k = part[i].from; k < part[i].to; ++k) {
            const Bin *x = list[k];
            count += x->count, r += x->r, gr += x->g, b += x->b;
            if (x->count > top->count) top = x;
        }
        // A flat area keeps its exact color.
        if (top->count * 2 > count) count = top->count, r = top->r, gr = top->g, b = top->b;
        palette[i * 3] = (uint8_t)((r + count / 2) / count);
        palette[i * 3 + 1] = (uint8_t)((gr + count / 2) / count);
        palette[i * 3 + 2] = (uint8_t)((b + count / 2) / count);
    }
    free(bins), free(list);
    return parts;
}

static int distance(const uint8_t *p, int r, int g, int b) {
    int x = p[0] - r, y = p[1] - g, z = p[2] - b;
    return 3 * x * x + 6 * y * y + 2 * z * z;
}

static int nearest(const uint8_t *palette, int colors, int r, int g, int b) {
    int best = 0, least = INT32_MAX;
    for (int i = 0; i < colors; ++i) {
        int d = distance(palette + i * 3, r, g, b);
        if (d < least) least = d, best = i;
    }
    return best;
}

// The two colors that mix to one, and how much of the second in 64ths.
static Mixed mix_for(const uint8_t *palette, int colors, uint32_t color) {
    int c[3] = {(int)(color & 255), (int)(color >> 8 & 255), (int)(color >> 16 & 255)};
    int first = nearest(palette, colors, c[0], c[1], c[2]);
    const uint8_t *p = palette + first * 3;
    Mixed m = {color | 0xff000000u, (uint8_t)first, (uint8_t)first, 0};
    // What nobody sees stays flat.
    if (distance(p, c[0], c[1], c[2]) <= 11) return m;
    // The color as far on the other side.
    int least = INT32_MAX;
    for (int i = 0; i < colors; ++i) {
        const uint8_t *q = palette + i * 3;
        int along = 0, length = 0;
        for (int k = 0; k < 3; ++k) along += (c[k] - p[k]) * (q[k] - p[k]), length += (q[k] - p[k]) * (q[k] - p[k]);
        if (along <= 0 || !length) continue;
        int part = along * 64 / length;
        if (part > 32) part = 32;
        int off = distance((uint8_t[3]){(uint8_t)(p[0] + (q[0] - p[0]) * part / 64), (uint8_t)(p[1] + (q[1] - p[1]) * part / 64), (uint8_t)(p[2] + (q[2] - p[2]) * part / 64)}, c[0], c[1], c[2]);
        // Colors far apart make a pattern that is easy to see.
        off += length / 24;
        if (off < least) least = off, m.second = (uint8_t)i, m.part = (uint8_t)part;
    }
    return m;
}

static int bayer(int x, int y) {
    int v = 0;
    for (int bit = 0; bit < 3; ++bit) {
        int a = x >> bit & 1, b = y >> bit & 1;
        v |= ((a ^ b) << 1 | b) << (4 - 2 * bit);
    }
    return v;
}

// ---- The file ----

typedef struct {
    FILE *file;
    uint32_t bits;
    int held, size;
    uint8_t block[256];
} Codes;

static void put_code(Codes *c, int code, int width) {
    c->bits |= (uint32_t)code << c->held;
    c->held += width;
    while (c->held >= 8) {
        c->block[c->size++] = (uint8_t)c->bits;
        c->bits >>= 8, c->held -= 8;
        if (c->size == 255) fputc(255, c->file), fwrite(c->block, 1, 255, c->file), c->size = 0;
    }
}

static void put_pixels(Gif *g, Box b, int bits) {
    // Codes by the code before and the pixel after it.
    static _Thread_local uint16_t table[4096][256];
    static _Thread_local uint16_t stamp[4096];
    Codes c = {.file = g->file};
    int clear = 1 << bits, width = bits + 1, next = clear + 2, last = -1;
    fputc(bits, g->file);
    memset(stamp, 0, sizeof stamp);
    put_code(&c, clear, width);
    for (int y = b.y0; y < b.y1; ++y) {
        for (int x = b.x0; x < b.x1; ++x) {
            int p = g->indexes[(size_t)y * g->w + x];
            if (last < 0) {
                last = p;
                continue;
            }
            if (!stamp[last]) memset(table[last], 0, sizeof table[last]), stamp[last] = 1;
            if (table[last][p]) {
                last = table[last][p];
                continue;
            }
            put_code(&c, last, width);
            if (next < 4096) {
                if (next == 1 << width) ++width;
                table[last][p] = (uint16_t)next++;
            } else {
                put_code(&c, clear, width);
                memset(stamp, 0, sizeof stamp);
                width = bits + 1, next = clear + 2;
            }
            last = p;
        }
    }
    put_code(&c, last, width);
    // A reader has added a code by now, which may make the next one longer.
    if (next == 1 << width && width < 12) ++width;
    put_code(&c, clear + 1, width);
    if (c.held) put_code(&c, 0, 8 - c.held);
    if (c.size) fputc(c.size, g->file), fwrite(c.block, 1, (size_t)c.size, g->file);
    fputc(0, g->file);
}

static int64_t moment(const Gif *g, int64_t frame) { return llround(100.0 * frame / g->fps); }

// Writes the frame that waits, which shows until `until`. With `wipe` its box is clear after that.
static void write_held(Gif *g, int64_t until, int wipe) {
    FILE *f = g->file;
    int64_t left = until - g->start;
    int delay = left < 1 ? 1 : left > 65535 ? 65535 : (int)left;
    Box b = g->box;
    if (b.x0 >= b.x1) b = (Box){0, 0, 1, 1};
    fwrite("\x21\xf9\x04", 1, 3, f);
    fputc((wipe ? 2 : 1) << 2 | 1, f);
    put16(f, delay);
    fputc(g->see_through, f), fputc(0, f);
    int bits = 2;
    while (1 << bits <= g->see_through) ++bits;
    fputc(0x2c, f);
    put16(f, b.x0), put16(f, b.y0), put16(f, b.x1 - b.x0), put16(f, b.y1 - b.y0);
    fputc(0x80 | (bits - 1), f);
    fwrite(g->palette, 1, (size_t)3 << bits, f);
    put_pixels(g, b, bits);
    g->start = until;
}

static void add_to(Box *b, int x, int y) {
    if (b->x0 >= b->x1) {
        *b = (Box){x, y, x + 1, y + 1};
        return;
    }
    if (x < b->x0) b->x0 = x;
    if (y < b->y0) b->y0 = y;
    if (x >= b->x1) b->x1 = x + 1;
    if (y >= b->y1) b->y1 = y + 1;
}

// Gives the waiting frames their colors and writes all but the last one.
static int flush(Gif *g, char *err, size_t n) {
    uint8_t palette[768] = {0};
    // The last place is for pixels that stay.
    int colors = pick_colors(g, 255, palette);
    if (colors < 0) {
        say(err, n, "there is no memory for the GIF", "");
        return 0;
    }
    memset(g->mixed, 0, (1 << 16) * sizeof *g->mixed);
    for (int k = 0; k < g->count; ++k) {
        const uint8_t *px = g->waiting[k];
        int64_t at = moment(g, g->number++);
        // What must become clear again. Only the end of the frame before can do that, for all of its box.
        Box gone = {0};
        for (int y = 0; g->held && g->alpha && y < g->h; ++y)
            for (int x = 0; x < g->w; ++x) {
                size_t i = (size_t)y * g->w + x;
                if (!px[i * 4 + 3] && g->shown[i]) add_to(&gone, x, y);
            }
        int wipe = gone.x0 < gone.x1;
        if (wipe) {
            add_to(&g->box, gone.x0, gone.y0);
            add_to(&g->box, gone.x1 - 1, gone.y1 - 1);
            write_held(g, at, 1);
            g->held = 0;
            for (int y = g->box.y0; y < g->box.y1; ++y) memset(g->shown + (size_t)y * g->w + g->box.x0, 0, (size_t)(g->box.x1 - g->box.x0) * 4);
        }
        Box changed = {0};
        for (int y = 0; y < g->h; ++y) {
            for (int x = 0; x < g->w; ++x) {
                size_t i = (size_t)y * g->w + x;
                uint32_t color;
                memcpy(&color, px + i * 4, 4);
                g->next_indexes[i] = (uint8_t)colors;
                g->next[i] = g->shown[i];
                if (!px[i * 4 + 3]) continue;
                // What did not change stays, also when the colors to choose from are others now.
                if (g->shown[i] && g->source[i] == color) continue;
                Mixed *m = &g->mixed[(color * 2654435761u) >> 16];
                if (m->color != color) *m = mix_for(palette, colors, color & 0xffffff);
                int index = bayer(x, y) < m->part ? m->second : m->first;
                const uint8_t *c = palette + index * 3;
                uint32_t to = c[0] | (uint32_t)c[1] << 8 | (uint32_t)c[2] << 16 | 0xff000000u;
                if (to == g->shown[i]) continue;
                g->next_indexes[i] = (uint8_t)index;
                g->next[i] = to;
                add_to(&changed, x, y);
            }
        }
        memcpy(g->source, px, (size_t)g->w * g->h * 4);
        // A frame that changes nothing makes the one before last longer.
        if (g->held && changed.x0 >= changed.x1) continue;
        if (g->held) write_held(g, at, 0);
        uint32_t *shown = g->shown;
        uint8_t *indexes = g->indexes;
        g->shown = g->next, g->next = shown;
        g->indexes = g->next_indexes, g->next_indexes = indexes;
        memcpy(g->palette, palette, sizeof palette);
        g->see_through = colors;
        g->box = changed;
        g->held = 1;
    }
    for (int i = 0; i < g->count; ++i) free(g->waiting[i]);
    g->count = 0;
    if (!ferror(g->file)) return 1;
    say(err, n, "cannot write the GIF: ", strerror(errno));
    return 0;
}

// Whether a frame is another picture than the one before it.
static int is_cut(const Gif *g, const uint8_t *a, const uint8_t *b) {
    size_t size = (size_t)g->w * g->h;
    uint64_t sum = 0, count = 0;
    for (size_t i = 0; i < size; i += 7, ++count)
        for (int c = 0; c < 3; ++c) sum += (uint64_t)abs(a[i * 4 + c] - b[i * 4 + c]);
    return sum > count * 3 * 32;
}

// `px` is premultiplied RGBA. Without alpha, what is clear is black.
int32_t mf_gif_frame(Gif *g, const uint8_t *px, size_t size, char *err, size_t n) {
    size_t all = (size_t)g->w * g->h;
    if (size < all * 4) {
        say(err, n, "the frame is too small", "");
        return 0;
    }
    uint8_t *to = malloc(all * 4);
    if (to && g->count == g->room) {
        int room = g->room ? g->room * 2 : 16;
        uint8_t **more = realloc(g->waiting, (size_t)room * sizeof *more);
        if (more) g->waiting = more, g->room = room;
        else free(to), to = NULL;
    }
    if (!to) {
        say(err, n, "there is no memory for the GIF", "");
        return 0;
    }
    for (size_t i = 0; i < all * 4; i += 4) {
        int a = px[i + 3];
        for (int c = 0; c < 3; ++c)
            if (px[i + c] > a) a = px[i + c];
        int there = !g->alpha || a >= 128;
        for (int c = 0; c < 3; ++c) to[i + c] = (uint8_t)(!there ? 0 : g->alpha ? (px[i + c] * 255 + a / 2) / a : px[i + c]);
        to[i + 3] = there ? 255 : 0;
    }
    if (g->count && (((size_t)g->count + 1) * all * 4 > MOST_BYTES || is_cut(g, g->waiting[g->count - 1], to)) && !flush(g, err, n)) {
        free(to);
        return 0;
    }
    g->waiting[g->count++] = to;
    return 1;
}

int32_t mf_gif_finish(Gif *g, char *err, size_t n) {
    if (g->count && !flush(g, err, n)) return 0;
    if (g->held) write_held(g, moment(g, g->number), 0);
    fputc(0x3b, g->file);
    int failed = ferror(g->file);
    failed |= fclose(g->file) != 0;
    g->file = NULL;
    if (failed) say(err, n, "cannot write the GIF: ", strerror(errno));
    return !failed;
}
