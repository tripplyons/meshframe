// Straight alpha for encoders. meshframe draws with premultiplied alpha, and editors and browsers read
// ProRes 4444, VP9 and PNG as straight: a pixel's color says nothing of how clear it is.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// What light adds, such as a glow, can be more than its alpha, which straight colors cannot hold. More
// alpha keeps the light and its hue.
static inline int whole_alpha(const uint8_t *p) {
    int a = p[3];
    for (int c = 0; c < 3; ++c)
        if (p[c] > a) a = p[c];
    return a;
}

void mf_whole_alpha(uint8_t *px, size_t size) {
    for (size_t i = 0; i + 3 < size; i += 4) px[i + 3] = (uint8_t)whole_alpha(px + i);
}

// A half-size level: colors with weights up to FULL.
enum { FULL = 16320 };
typedef struct {
    int w, h;
    uint16_t *px;
} Level;

static inline void put_sum(uint16_t *to, const uint32_t *sum) {
    if (sum[3] > FULL)
        for (int c = 0; c < 4; ++c) to[c] = (uint16_t)(((uint64_t)sum[c] * FULL + sum[3] / 2) / sum[3]);
    else
        for (int c = 0; c < 4; ++c) to[c] = (uint16_t)sum[c];
}

static void shrink_first(const uint8_t *src, int w, int h, Level l) {
    for (int y = 0; y < l.h; ++y) {
        for (int x = 0; x < l.w; ++x) {
            uint32_t sum[4] = {0};
            for (int i = 0; i < 4; ++i) {
                int sx = x * 2 + (i & 1), sy = y * 2 + (i >> 1);
                if (sx >= w || sy >= h) continue;
                const uint8_t *p = src + ((size_t)sy * w + sx) * 4;
                for (int c = 0; c < 3; ++c) sum[c] += p[c] * 64u;
                sum[3] += (uint32_t)whole_alpha(p) * 64u;
            }
            put_sum(l.px + ((size_t)y * l.w + x) * 4, sum);
        }
    }
}

static void shrink(Level from, Level l) {
    for (int y = 0; y < l.h; ++y) {
        for (int x = 0; x < l.w; ++x) {
            uint32_t sum[4] = {0};
            for (int i = 0; i < 4; ++i) {
                int sx = x * 2 + (i & 1), sy = y * 2 + (i >> 1);
                if (sx >= from.w || sy >= from.h) continue;
                const uint16_t *p = from.px + ((size_t)sy * from.w + sx) * 4;
                for (int c = 0; c < 4; ++c) sum[c] += p[c];
            }
            put_sum(l.px + ((size_t)y * l.w + x) * 4, sum);
        }
    }
}

// The color of a level that is full everywhere, between its pixels, for pixel x, y of the one below.
static inline void between(Level l, int x, int y, uint32_t *out) {
    int x0 = x >> 1, y0 = y >> 1, x1 = x & 1 ? x0 + 1 : x0 - 1, y1 = y & 1 ? y0 + 1 : y0 - 1;
    x1 = x1 < 0 ? 0 : x1 >= l.w ? l.w - 1 : x1;
    y1 = y1 < 0 ? 0 : y1 >= l.h ? l.h - 1 : y1;
    const uint16_t *a = l.px + (size_t)y0 * l.w * 4, *b = l.px + (size_t)y1 * l.w * 4;
    for (int c = 0; c < 3; ++c) out[c] = (9u * a[x0 * 4 + c] + 3u * a[x1 * 4 + c] + 3u * b[x0 * 4 + c] + b[x1 * 4 + c] + 8) >> 4;
}

// Straight RGBA from premultiplied. Clear pixels take the colors around them, and nearly clear ones,
// whose own color is rounded away, a part of those: an encoder mixes neighbors, and black there would
// show as a dark fringe. Returns 0 without memory.
int32_t mf_straight(const uint8_t *src, size_t size, uint8_t *dst, size_t room, int32_t w, int32_t h) {
    if (size < (size_t)w * h * 4 || room < size) return 0;
    size_t n = (size_t)w * h, i = 0;
    while (i < n && src[i * 4 + 3] == 255) ++i;
    if (i == n) {
        memcpy(dst, src, n * 4);
        return 1;
    }
    Level levels[16];
    int count = 0;
    for (int lw = w, lh = h; count < 16 && (lw > 1 || lh > 1 || !count); ++count) {
        lw = (lw + 1) / 2, lh = (lh + 1) / 2;
        levels[count] = (Level){lw, lh, malloc((size_t)lw * lh * 8)};
        if (!levels[count].px) {
            while (count--) free(levels[count].px);
            return 0;
        }
        if (count) shrink(levels[count - 1], levels[count]);
        else shrink_first(src, w, h, levels[0]);
    }
    // The last level is one pixel: the mean color. Each one below is filled from the one above.
    uint16_t *top = levels[count - 1].px;
    for (int c = 0; c < 3; ++c) top[c] = top[3] ? (uint16_t)((uint32_t)top[c] * FULL / top[3]) : 0;
    for (int k = count - 2; k >= 0; --k) {
        Level l = levels[k];
        for (int y = 0; y < l.h; ++y) {
            for (int x = 0; x < l.w; ++x) {
                uint16_t *p = l.px + ((size_t)y * l.w + x) * 4;
                if (p[3] >= FULL) continue;
                uint32_t near[3];
                between(levels[k + 1], x, y, near);
                for (int c = 0; c < 3; ++c) p[c] = (uint16_t)(p[c] + near[c] * (uint32_t)(FULL - p[3]) / FULL);
            }
        }
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t *p = src + ((size_t)y * w + x) * 4;
            uint8_t *q = dst + ((size_t)y * w + x) * 4;
            int a = whole_alpha(p);
            q[3] = (uint8_t)a;
            if (a == 255) {
                memcpy(q, p, 3);
                continue;
            }
            uint32_t near[3] = {0};
            int own = a >= 16 ? 16 : a;
            if (own < 16) between(levels[0], x, y, near);
            for (int c = 0; c < 3; ++c) {
                int v = a ? (p[c] * 255 + a / 2) / a : 0;
                int around = (int)((near[c] + 32) / 64);
                q[c] = (uint8_t)((v * own + around * (16 - own) + 8) / 16);
            }
        }
    }
    while (count--) free(levels[count].px);
    return 1;
}
