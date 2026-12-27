// The innermost loops of src/h264: comparing blocks of pixels, and moving them. They are here because Blood checks
// each address that it reads from for 0, which costs more than all else in loops that take 8 bytes at a time.
// `Encoder` keeps all addresses inside of its own memory. Written with vectors that Clang has for every processor.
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
int32_t mf_h264_sad(const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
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
// the plain sum how many bits it takes. Stops like `mf_h264_sad`.
int32_t mf_h264_satd(const uint8_t *a, uint64_t sa, const uint8_t *b, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
    return satd(a, sa, b, 0, sb, w, h, limit, 0);
}

// The same against the mean of two parts, whose rows are both `sb` apart.
int32_t mf_h264_satd_mean(const uint8_t *a, uint64_t sa, const uint8_t *b, const uint8_t *c, uint64_t sb, uint64_t w, uint64_t h, int32_t limit) {
    return satd(a, sa, b, c, sb, w, h, limit, 1);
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
    for (; h; --h, to += st, a += sa, b += sb) {
        Half v = mean8(load8(a), load8(b));
        if (w == 8) memcpy(to, &v, 8);
        else memcpy(to, &v, 4);
    }
}

// Predicts a part of a plane of chroma, 4 or 8 wide, `dx` and `dy` eighths of a pixel right of and below `a`.
void mf_h264_move_color(uint8_t *to, uint64_t st, const uint8_t *a, uint64_t s, uint64_t dx, uint64_t dy, uint64_t w, uint64_t h) {
    if (!(dx | dy)) {
        if (w == 8) for (; h; --h, to += st, a += s) memcpy(to, a, 8);
        else for (; h; --h, to += st, a += s) memcpy(to, a, 4);
        return;
    }
    Sums ka = (Sums){0} + (uint16_t)((8 - dx) * (8 - dy)), kb = (Sums){0} + (uint16_t)(dx * (8 - dy));
    Sums kc = (Sums){0} + (uint16_t)((8 - dx) * dy), kd = (Sums){0} + (uint16_t)(dx * dy);
    Sums i = (Sums)wide(load8(a)), j = (Sums)wide(load8(a + 1));
    for (; h; --h, to += st) {
        a += s;
        Sums k = (Sums)wide(load8(a)), l = (Sums)wide(load8(a + 1));
        Half v = __builtin_convertvector((ka * i + kb * j + kc * k + kd * l + 32) >> 6, Half);
        if (w == 8) memcpy(to, &v, 8);
        else memcpy(to, &v, 4);
        i = k;
        j = l;
    }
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
    memcpy(to, &a, 8);
    memcpy(to + 8, &b, 8);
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
