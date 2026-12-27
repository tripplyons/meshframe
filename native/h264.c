// The innermost loops of src/h264: comparing blocks of pixels, moving them, and smoothing the seams between them. They
// are here because Blood checks each address that it reads from for 0, which costs more than all else in loops that take
// 8 bytes at a time. `Encoder` keeps all addresses inside of its own memory. Written with vectors that Clang has for
// every processor.
#include <stdint.h>
#include <string.h>

typedef uint8_t Bytes __attribute__((vector_size(16)));
typedef uint8_t Half __attribute__((vector_size(8)));
typedef uint16_t Sums __attribute__((vector_size(16)));
typedef int16_t Shorts __attribute__((vector_size(16)));
typedef int32_t Words __attribute__((vector_size(16)));
typedef uint32_t Totals __attribute__((vector_size(32)));
typedef int64_t Pairs __attribute__((vector_size(16)));

#define INLINE static inline __attribute__((always_inline))

INLINE Bytes load16(const uint8_t *p) {
    Bytes v;
    memcpy(&v, p, 16);
    return v;
}

INLINE Half load8(const uint8_t *p) {
    Half v;
    memcpy(&v, p, 8);
    return v;
}

INLINE void save8(uint8_t *p, Half v) { memcpy(p, &v, 8); }
INLINE void save4(uint8_t *p, Half v) { memcpy(p, &v, 4); }
INLINE Shorts wide(Half v) { return __builtin_convertvector(v, Shorts); }
INLINE Half low(Bytes v) { return __builtin_shufflevector(v, v, 0, 1, 2, 3, 4, 5, 6, 7); }
INLINE Half high(Bytes v) { return __builtin_shufflevector(v, v, 8, 9, 10, 11, 12, 13, 14, 15); }
INLINE int32_t total(Sums v) { return (int32_t)__builtin_reduce_add(__builtin_convertvector(v, Totals)); }

// Rounded means.
INLINE Bytes mean16(Bytes a, Bytes b) { return (a | b) - ((a ^ b) >> 1); }
INLINE Half mean8(Half a, Half b) { return (a | b) - ((a ^ b) >> 1); }

INLINE Sums apart(Half p, Half q) {
    return __builtin_convertvector(__builtin_elementwise_max(p, q) - __builtin_elementwise_min(p, q), Sums);
}

// The sum of absolute differences of a part 8 or 16 wide. Stops once it is no less than `limit`, and then returns
// some number that is no less either.
INLINE int32_t sad(const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
    int32_t sum = 0;
    if (w == 16) {
        do {
            Sums t = {0}, u = {0};
            for (int y = 0; y < 4; ++y, a += sa, b += sb) {
                Bytes p = load16(a), q = load16(b);
                t += apart(low(p), low(q));
                u += apart(high(p), high(q));
            }
            sum += total(t + u);
            h -= 4;
        } while (h && sum < limit);
        return sum;
    }
    do {
        Sums t = {0};
        for (int y = 0; y < 8; ++y, a += sa, b += sb) t += apart(load8(a), load8(b));
        sum += total(t);
        h -= 8;
    } while (h && sum < limit);
    return sum;
}

int32_t mf_h264_sad(const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
    return sad(a, sa, b, sb, w, h, limit);
}

typedef struct {
    Shorts a, b, c, d;
} Four;

// Hadamard transforms of four values down the rows.
INLINE Four spread(Four r) {
    Shorts s = r.a + r.b, d = r.a - r.b, t = r.c + r.d, e = r.c - r.d;
    return (Four){s + t, d + e, s - t, d - e};
}

// Half the sum of the absolute values after transforms of four along the rows too, as |x + y| + |x - y| is twice the
// larger one.
INLINE Shorts larger_of_pairs(Shorts p, Shorts q) {
    Words x = (Words)p, y = (Words)q;
    Shorts m = (Shorts)__builtin_shufflevector(x, y, 0, 4, 2, 6), n = (Shorts)__builtin_shufflevector(x, y, 1, 5, 3, 7);
    return __builtin_elementwise_max(__builtin_elementwise_abs(m), __builtin_elementwise_abs(n));
}

INLINE Shorts even(Shorts x, Shorts y) { return __builtin_shufflevector(x, y, 0, 8, 2, 10, 4, 12, 6, 14); }
INLINE Shorts odd(Shorts x, Shorts y) { return __builtin_shufflevector(x, y, 1, 9, 3, 11, 5, 13, 7, 15); }

INLINE Sums sizes(Four r) {
    Shorts p = even(r.a, r.b), q = odd(r.a, r.b), s = even(r.c, r.d), t = odd(r.c, r.d);
    return (Sums)(larger_of_pairs(p + q, s + t) + larger_of_pairs(p - q, s - t));
}

// Four rows of a difference from another block, or with `both` from the mean of two.
INLINE Four less4(const uint8_t *a, uint64_t sa, const uint8_t *b, const uint8_t *c, uint64_t sb, int both) {
    Shorts r[4];
    for (int y = 0; y < 4; ++y, a += sa, b += sb) {
        r[y] = wide(load8(a)) - wide(both ? mean8(load8(b), load8(c)) : load8(b));
        if (both) c += sb;
    }
    return (Four){r[0], r[1], r[2], r[3]};
}

INLINE int32_t satd8(const uint8_t *a, uint64_t sa, const uint8_t *b, const uint8_t *c, uint64_t sb, int both) {
    Sums x = sizes(spread(less4(a, sa, b, c, sb, both)));
    return total(x + sizes(spread(less4(a + sa * 4, sa, b + sb * 4, both ? c + sb * 4 : c, sb, both))));
}

INLINE int32_t satd(const uint8_t *a, uint64_t sa, const uint8_t *b, const uint8_t *c, uint64_t sb, uint64_t w, uint64_t h, int32_t limit, int both) {
    int32_t sum = 0;
    for (uint64_t y = 0; y < h; y += 8) {
        for (uint64_t x = 0; x < w; x += 8) {
            sum += satd8(a + x, sa, b + x, both ? c + x : c, sb, both);
            if (sum >= limit) return sum;
        }
        a += sa * 8;
        b += sb * 8;
        if (both) c += sb * 8;
    }
    return sum;
}

// Half the sum of the absolute values of a part's difference after 4x4 Hadamard transforms, which tells better than
// the plain sum how many bits it takes. Stops like `sad`.
int32_t mf_h264_satd(const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
    return satd(a, sa, b, 0, sb, w, h, limit, 0);
}

// The same against the mean of two parts, whose rows are both `sb` apart.
int32_t mf_h264_satd_mean(const uint8_t *a, uint64_t sa, const uint8_t *b, const uint8_t *c, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
    return satd(a, sa, b, c, sb, w, h, limit, 1);
}

// Copies a part 8 or 16 wide.
void mf_h264_copy(uint8_t *to, uint64_t st, const uint8_t *a, uint64_t s, uint64_t w, uint64_t h) {
    if (w == 16) {
        for (; h; --h, to += st, a += s) memcpy(to, a, 16);
    } else {
        for (; h; --h, to += st, a += s) memcpy(to, a, 8);
    }
}

// Makes the mean of two parts 4, 8 or 16 wide.
void mf_h264_mean(uint8_t *to, uint64_t st, const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h) {
    if (w == 16) {
        for (; h; --h, to += st, a += sa, b += sb) {
            Bytes v = mean16(load16(a), load16(b));
            memcpy(to, &v, 16);
        }
        return;
    }
    if (w == 8) {
        for (; h; --h, to += st, a += sa, b += sb) save8(to, mean8(load8(a), load8(b)));
    } else {
        for (; h; --h, to += st, a += sa, b += sb) save4(to, mean8(load8(a), load8(b)));
    }
}

// As in src/h264/predict.blood: the addresses of the pixel at 0, 0 of a frame, and of what lies half a pixel to the
// right of its pixels, below them, and both.
typedef struct {
    const uint8_t *plane[4], *u, *v;
} Planes;

// The two planes whose mean is what the quarter pixels of a vector point at, the lower two bits across and the upper
// two down, and how far right and below: many are the plane itself.
static const struct {
    uint8_t one, two, right_one, right_two, below_two;
} BETWEEN[16] = {
    {0, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {1, 1, 0, 0, 0}, {1, 0, 0, 1, 0}, {0, 2, 0, 0, 0}, {1, 2, 0, 0, 0}, {1, 3, 0, 0, 0}, {1, 2, 0, 1, 0},
    {2, 2, 0, 0, 0}, {2, 3, 0, 0, 0}, {3, 3, 0, 0, 0}, {3, 2, 0, 1, 0}, {2, 0, 0, 0, 1}, {2, 1, 0, 0, 1}, {3, 1, 0, 0, 1}, {2, 1, 1, 0, 1},
};

INLINE int find(const Planes *p, int64_t at, uint64_t stride, int32_t x, int32_t y, const uint8_t **one, const uint8_t **two) {
    int k = (y & 3) * 4 + (x & 3);
    at += (y >> 2) * (int64_t)stride + (x >> 2);
    *one = p->plane[BETWEEN[k].one] + at + BETWEEN[k].right_one;
    *two = p->plane[BETWEEN[k].two] + at + BETWEEN[k].right_two + (BETWEEN[k].below_two ? stride : 0);
    // Only at whole and half pixels both ways.
    return k & 5;
}

// Predicts a part 8 or 16 wide: what `x` and `y` quarters of a pixel from `at` point at.
void mf_h264_move(uint8_t *to, uint64_t st, const Planes *p, int64_t at, uint64_t stride, int32_t x, int32_t y, uint64_t w, uint64_t h) {
    const uint8_t *a, *b;
    if (find(p, at, stride, x, y, &a, &b)) mf_h264_mean(to, st, a, stride, b, stride, w, h);
    else mf_h264_copy(to, st, a, stride, w, h);
}

// Also in src/h264/decide.blood, which says what these are.
typedef struct {
    Planes from;
    const uint8_t *source;
    int64_t at;
    uint64_t stride, w, h;
    const uint8_t *bits;
    int32_t lambda, guess_x, guess_y, low_x, low_y, high_x, high_y;
} Hunt;

typedef struct {
    int32_t cost, x, y, step;
} Found;

INLINE int32_t cost_of(const Hunt *h, int32_t x, int32_t y) {
    int32_t dx = x - h->guess_x, dy = y - h->guess_y;
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return h->lambda * (h->bits[dx < 8191 ? dx : 8191] + h->bits[dy < 8191 ? dy : 8191]) >> 4;
}

INLINE int inside(const Hunt *h, int32_t x, int32_t y, int32_t unit) {
    return x >= h->low_x * unit && x <= h->high_x * unit && y >= h->low_y * unit && y <= h->high_y * unit;
}

// Tries vectors in whole pixels, each a step from the best so far, by the plain sum of differences. `skip` has a bit
// for each step to leave out. Returns the best, with the step that led there, or -1.
Found mf_h264_try_whole(const Hunt *h, const int32_t (*steps)[2], uint64_t count, uint64_t skip, const Found *best) {
    Found f = {best->cost, best->x, best->y, -1};
    for (uint64_t k = 0; k < count; ++k) {
        int32_t x = best->x + steps[k][0], y = best->y + steps[k][1];
        if (skip >> k & 1 || !inside(h, x, y, 1)) continue;
        int32_t c = cost_of(h, x * 4, y * 4);
        if (c >= f.cost) continue;
        c += sad(h->source, h->stride, h->from.plane[0] + h->at + y * (int64_t)h->stride + x, h->stride, h->w, h->h, f.cost - c);
        if (c < f.cost) f = (Found){c, x, y, (int32_t)k};
    }
    return f;
}

// The same in quarter pixels, by what the difference takes to code. Steps are `unit` times as long.
Found mf_h264_try_quarter(const Hunt *h, const int32_t (*steps)[2], uint64_t count, uint64_t skip, int32_t unit, const Found *best) {
    Found f = {best->cost, best->x, best->y, -1};
    for (uint64_t k = 0; k < count; ++k) {
        int32_t x = best->x + steps[k][0] * unit, y = best->y + steps[k][1] * unit;
        if (skip >> k & 1 || !inside(h, x, y, 4)) continue;
        int32_t c = cost_of(h, x, y);
        if (c >= f.cost) continue;
        const uint8_t *a, *b;
        if (find(&h->from, h->at, h->stride, x, y, &a, &b)) c += mf_h264_satd_mean(h->source, h->stride, a, b, h->stride, h->w, h->h, f.cost - c);
        else c += mf_h264_satd(h->source, h->stride, a, h->stride, h->w, h->h, f.cost - c);
        if (c < f.cost) f = (Found){c, x, y, (int32_t)k};
    }
    return f;
}

typedef struct {
    Shorts x[4], y[4];
} Split;

// All but the last step of the transforms along the rows: what they leave is x + y and x - y.
INLINE Split split(Four r) {
    Shorts p = even(r.a, r.b), q = odd(r.a, r.b), s = even(r.c, r.d), t = odd(r.c, r.d);
    Words e = (Words)(p + q), f = (Words)(s + t), g = (Words)(p - q), h = (Words)(s - t);
    return (Split){{(Shorts)__builtin_shufflevector(e, f, 0, 4, 2, 6), (Shorts)__builtin_shufflevector(g, h, 0, 4, 2, 6)},
                   {(Shorts)__builtin_shufflevector(e, f, 1, 5, 3, 7), (Shorts)__builtin_shufflevector(g, h, 1, 5, 3, 7)}};
}

INLINE Shorts larger(Shorts x, Shorts y) { return __builtin_elementwise_max(__builtin_elementwise_abs(x), __builtin_elementwise_abs(y)); }

// Of the left and right half of two rows.
INLINE Sums larger_half(Shorts x, Shorts y) {
    return (Sums)larger((Shorts)__builtin_shufflevector((Pairs)x, (Pairs)y, 0, 2), (Shorts)__builtin_shufflevector((Pairs)x, (Pairs)y, 1, 3));
}

// `mf_h264_satd` of an area, and in the upper 32 bits the same with 8x8 transforms, for comparing with it.
uint64_t mf_h264_satd_both(const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h) {
    uint64_t small = 0, large = 0;
    for (uint64_t y = 0; y < h; y += 8, a += sa * 8, b += sb * 8) {
        for (uint64_t x = 0; x < w; x += 8) {
            Split t = split(spread(less4(a + x, sa, b + x, 0, sb, 0))), u = split(spread(less4(a + x + sa * 4, sa, b + x + sb * 4, 0, sb, 0)));
            Sums s = {0}, l = {0};
            for (int i = 0; i < 2; ++i) {
                s += (Sums)larger(t.x[i], t.y[i]) + (Sums)larger(u.x[i], u.y[i]);
                Shorts c = t.x[i] + u.x[i], d = t.x[i] - u.x[i], e = t.y[i] + u.y[i], f = t.y[i] - u.y[i];
                l += larger_half(c + e, c - e) + larger_half(d + f, d - f);
            }
            small += (uint32_t)total(s);
            large += (uint32_t)(total(l) + 1) >> 1;
        }
    }
    return small | large << 32;
}

INLINE void move_color(uint8_t *to, uint64_t st, const uint8_t *a, uint64_t s, uint64_t dx, uint64_t dy, uint64_t h, int four) {
    Sums ka = (Sums){0} + (uint16_t)((8 - dx) * (8 - dy)), kb = (Sums){0} + (uint16_t)(dx * (8 - dy));
    Sums kc = (Sums){0} + (uint16_t)((8 - dx) * dy), kd = (Sums){0} + (uint16_t)(dx * dy);
    Sums i = (Sums)wide(load8(a)), j = (Sums)wide(load8(a + 1));
    for (; h; --h, to += st) {
        a += s;
        Sums k = (Sums)wide(load8(a)), l = (Sums)wide(load8(a + 1));
        Half v = __builtin_convertvector((ka * i + kb * j + kc * k + kd * l + 32) >> 6, Half);
        if (four) save4(to, v);
        else save8(to, v);
        i = k;
        j = l;
    }
}

// Predicts a part of a plane of chroma, 4 or 8 wide, `dx` and `dy` eighths of a pixel right of and below `a`.
void mf_h264_move_color(uint8_t *to, uint64_t st, const uint8_t *a, uint64_t s, uint64_t dx, uint64_t dy, uint64_t w, uint64_t h) {
    if (w == 8) {
        if (dx | dy) move_color(to, st, a, s, dx, dy, h, 0);
        else for (; h; --h, to += st, a += s) save8(to, load8(a));
    } else move_color(to, st, a, s, dx, dy, h, 1);
}

// Rounds a sum of six pixels weighed 1, -5, 20, 20, -5 and 1, which is 32 times too large.
INLINE Half round5(Shorts v) {
    Shorts zero = {0}, most = zero + 255;
    return __builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max((v + 16) >> 5, zero), most), Half);
}

INLINE Shorts six(Shorts a, Shorts b, Shorts c) { return a - 5 * b + 20 * c; }

// The same for sums of such sums, 1024 times too large, in 16 bits without losing any: each shift rounds down, so
// that all of them together do too.
INLINE Half round10(Shorts a, Shorts b, Shorts c) {
    Shorts zero = {0}, most = zero + 255;
    // Half the sum of two numbers, which would not fit.
    Shorts p = (a - b) >> 2, q = c - b, half = (p & q) + ((p ^ q) >> 1);
    Shorts v = ((half >> 1) + c + 32) >> 6;
    return __builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max(v, zero), most), Half);
}

INLINE void save(uint8_t *to, Half a, Half b) {
    save8(to, a);
    save8(to + 8, b);
}

// Fills in what lies between `w` pixels of a row, a multiple of 16: half a pixel to the right, below, and both.
void mf_h264_halve(const uint8_t *at, uint64_t stride, uint8_t *right, uint8_t *below, uint8_t *both, uint64_t w) {
    const int64_t s = (int64_t)stride;
    // The rows around weighed down the columns, 8 at a time from 2 pixels to the left on.
#define COLUMN(x) six(wide(load8(at + (x) - 2 * s)) + wide(load8(at + (x) + 3 * s)), wide(load8(at + (x) - s)) + wide(load8(at + (x) + 2 * s)), \
                      wide(load8(at + (x))) + wide(load8(at + (x) + s)))
    Shorts a = COLUMN(-2), b = COLUMN(6);
#define NEXT(a, b, n) __builtin_shufflevector(a, b, n, n + 1, n + 2, n + 3, n + 4, n + 5, n + 6, n + 7)
    for (uint64_t x = 0; x < w; x += 16, at += 16, right += 16, below += 16, both += 16) {
        Half r[2], v[2], m[2];
        for (int i = 0; i < 2; ++i) {
            const uint8_t *p = at + i * 8;
            r[i] = round5(six(wide(load8(p - 2)) + wide(load8(p + 3)), wide(load8(p - 1)) + wide(load8(p + 2)), wide(load8(p)) + wide(load8(p + 1))));
            v[i] = round5(NEXT(a, b, 2));
            m[i] = round10(a + NEXT(a, b, 5), NEXT(a, b, 1) + NEXT(a, b, 4), NEXT(a, b, 2) + NEXT(a, b, 3));
            a = b;
            b = COLUMN(14 + i * 8);
        }
        save(right, r[0], r[1]);
        save(below, v[0], v[1]);
        save(both, m[0], m[1]);
    }
#undef COLUMN
#undef NEXT
}

// Makes `w` pixels, and up to a multiple of 16, of a row half as large: each the rounded mean of four from two rows.
void mf_h264_shrink(uint8_t *to, const uint8_t *a, uint64_t stride, uint64_t w) {
    for (uint64_t x = 0; x < w; x += 16, a += 32) {
        Half r[2];
        for (int i = 0; i < 2; ++i) {
            Sums p = (Sums)load16(a + i * 16), q = (Sums)load16(a + i * 16 + stride);
            r[i] = __builtin_convertvector(((p & 255) + (p >> 8) + (q & 255) + (q >> 8) + 2) >> 2, Half);
        }
        save(to + x, r[0], r[1]);
    }
}

INLINE Bytes all(int32_t v) { return (Bytes){0} + (uint8_t)v; }
INLINE Bytes join(Half a, Half b) { return __builtin_shufflevector(a, b, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15); }
INLINE Bytes away(Bytes a, Bytes b) { return __builtin_elementwise_max(a, b) - __builtin_elementwise_min(a, b); }
INLINE Bytes choose(Bytes mask, Bytes a, Bytes b) { return (a & mask) | (b & ~mask); }
INLINE Bytes clip(Bytes v, Bytes lo, Bytes hi) { return __builtin_elementwise_min(__builtin_elementwise_max(v, lo), hi); }
INLINE Bytes more(Bytes a, Bytes b) { return __builtin_elementwise_add_sat(a, b); }
INLINE Bytes fewer(Bytes a, Bytes b) { return __builtin_elementwise_sub_sat(a, b); }

// Turns rows into columns, separately in both halves of the vectors. Doing it again undoes it.
INLINE void turn(Bytes r[8]) {
    Bytes a[8];
    for (int i = 0; i < 8; i += 2) {
        a[i] = __builtin_shufflevector(r[i], r[i + 1], 0, 16, 2, 18, 4, 20, 6, 22, 8, 24, 10, 26, 12, 28, 14, 30);
        a[i + 1] = __builtin_shufflevector(r[i], r[i + 1], 1, 17, 3, 19, 5, 21, 7, 23, 9, 25, 11, 27, 13, 29, 15, 31);
    }
    Shorts b[8];
    for (int i = 0; i < 8; ++i) {
        if (i & 2) continue;
        b[i] = even((Shorts)a[i], (Shorts)a[i + 2]);
        b[i + 2] = odd((Shorts)a[i], (Shorts)a[i + 2]);
    }
    for (int i = 0; i < 4; ++i) {
        r[i] = (Bytes)__builtin_shufflevector((Words)b[i], (Words)b[i + 4], 0, 4, 2, 6);
        r[i + 4] = (Bytes)__builtin_shufflevector((Words)b[i], (Words)b[i + 4], 1, 5, 3, 7);
    }
}

// Where a seam is to be filtered: where the pixels at both sides are near enough to each other.
INLINE Bytes seam(Bytes p1, Bytes p0, Bytes q0, Bytes q1, Bytes soft, int32_t alpha, int32_t beta) {
    return (Bytes)(away(p0, q0) < all(alpha)) & (Bytes)(away(p1, p0) < all(beta)) & (Bytes)(away(q1, q0) < all(beta)) & (Bytes)(soft < 128);
}

INLINE int none(Bytes v) { return __builtin_reduce_or(v) == 0; }

// Moves the pixels at a seam toward each other by `most` at most.
INLINE void nearer(Bytes p1, Bytes *p0, Bytes *q0, Bytes q1, Bytes most, Bytes on) {
    Half up[2], down[2];
    for (int i = 0; i < 2; ++i) {
#define SIDE(v) wide(i ? high(v) : low(v))
        Shorts d = ((SIDE(*q0) - SIDE(*p0)) * 4 + (SIDE(p1) - SIDE(q1)) + 4) >> 3, zero = {0};
        up[i] = __builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max(d, zero), zero + 255), Half);
        down[i] = __builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max(-d, zero), zero + 255), Half);
    }
    Bytes u = __builtin_elementwise_min(join(up[0], up[1]), most) & on, d = __builtin_elementwise_min(join(down[0], down[1]), most) & on;
    *p0 = fewer(more(*p0, u), d);
    *q0 = more(fewer(*q0, u), d);
}

// One side of a strong seam, from the pixel at it outward: `a` to `d`, with `e` and `f` on the other side.
INLINE void flatten(Bytes *a, Bytes *b, Bytes *c, Bytes d, Bytes e, Bytes f, Bytes on, Bytes deep) {
    Half x[2], y[2], z[2], w[2];
    for (int i = 0; i < 2; ++i) {
        Shorts a_ = SIDE(*a), b_ = SIDE(*b), c_ = SIDE(*c), d_ = SIDE(d), e_ = SIDE(e), f_ = SIDE(f), s = a_ + b_ + e_;
        x[i] = __builtin_convertvector((c_ + 2 * s + f_ + 4) >> 3, Half);
        y[i] = __builtin_convertvector((c_ + s + 2) >> 2, Half);
        z[i] = __builtin_convertvector((2 * d_ + 3 * c_ + s + 4) >> 3, Half);
        w[i] = __builtin_convertvector((2 * b_ + a_ + f_ + 2) >> 2, Half);
#undef SIDE
    }
    deep &= on;
    *a = choose(deep, join(x[0], x[1]), choose(on, join(w[0], w[1]), *a));
    *b = choose(deep, join(y[0], y[1]), *b);
    *c = choose(deep, join(z[0], z[1]), *c);
}

// Filters 16 places along a seam of luma: with `down` left of the column at `at`, else above the row there. `soft` has
// a limit for each quarter in one byte, 255 where nothing is to be done.
void mf_h264_smooth_luma(uint8_t *at, uint64_t stride, uint64_t down, int32_t alpha, int32_t beta, uint32_t soft, uint64_t strong) {
    Bytes r[8];
    const int64_t s = (int64_t)stride;
    if (down) {
        for (int i = 0; i < 8; ++i) r[i] = join(load8(at + s * i - 4), load8(at + s * (i + 8) - 4));
        turn(r);
    } else {
        for (int i = 0; i < 8; ++i) r[i] = load16(at + s * (i - 4));
    }
    Bytes four = (Bytes)(Words){(int32_t)soft}, t = __builtin_shufflevector(four, four, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3);
    Bytes p2 = r[1], p1 = r[2], p0 = r[3], q0 = r[4], q1 = r[5], q2 = r[6], on = seam(p1, p0, q0, q1, t, alpha, beta);
    if (none(on)) return;
    Bytes ap = (Bytes)(away(p2, p0) < all(beta)), aq = (Bytes)(away(q2, q0) < all(beta));
    if (strong) {
        Bytes near = (Bytes)(away(p0, q0) < all((alpha >> 2) + 2));
        flatten(&r[3], &r[2], &r[1], r[0], q0, q1, on, near & ap);
        flatten(&r[4], &r[5], &r[6], r[7], p0, p1, on, near & aq);
    } else {
        Bytes half = mean16(p0, q0);
#define BESIDE(p1, p2) clip((p2 & half) + ((p2 ^ half) >> 1), fewer(p1, t), more(p1, t))
        r[2] = choose(on & ap, BESIDE(p1, p2), p1);
        r[5] = choose(on & aq, BESIDE(q1, q2), q1);
#undef BESIDE
        nearer(p1, &r[3], &r[4], q1, t - ap - aq, on);
    }
    if (down) {
        turn(r);
        for (int i = 0; i < 8; ++i) save8(at + s * i - 4, low(r[i])), save8(at + s * (i + 8) - 4, high(r[i]));
    } else {
        for (int i = strong ? 1 : 2; i < (strong ? 7 : 6); ++i) memcpy(at + s * (i - 4), &r[i], 16);
    }
}

// The same for 8 places of both planes of chroma.
void mf_h264_smooth_color(uint8_t *u, uint8_t *v, uint64_t stride, uint64_t down, int32_t alpha, int32_t beta, uint32_t soft, uint64_t strong) {
    Bytes r[8];
    const int64_t s = (int64_t)stride;
    if (down) {
        for (int i = 0; i < 8; ++i) r[i] = join(load8(u + s * i - 4), load8(v + s * i - 4));
        turn(r);
    } else {
        for (int i = 2; i < 6; ++i) r[i] = join(load8(u + s * (i - 4)), load8(v + s * (i - 4)));
    }
    Bytes four = (Bytes)(Words){(int32_t)soft}, t = __builtin_shufflevector(four, four, 0, 0, 1, 1, 2, 2, 3, 3, 0, 0, 1, 1, 2, 2, 3, 3);
    Bytes p1 = r[2], p0 = r[3], q0 = r[4], q1 = r[5], on = seam(p1, p0, q0, q1, t, alpha, beta);
    if (none(on)) return;
    if (strong) {
        Bytes none_ = {0};
        flatten(&r[3], &p1, &p1, p1, q0, q1, on, none_);
        flatten(&r[4], &q1, &q1, q1, p0, p1, on, none_);
    } else nearer(p1, &r[3], &r[4], q1, t + 1, on);
    if (down) {
        turn(r);
        for (int i = 0; i < 8; ++i) save8(u + s * i - 4, low(r[i])), save8(v + s * i - 4, high(r[i]));
    } else {
        for (int i = 3; i < 5; ++i) save8(u + s * (i - 4), low(r[i])), save8(v + s * (i - 4), high(r[i]));
    }
}
