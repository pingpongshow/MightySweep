#include "gfx.h"

#include <string.h>

#include "engine.h"

#define TW 160
#define TH 16
#define TX (GFX_W / TW)
#define TY (GFX_H / TH)
#define ITEMS 300
#define CHARS 2200
#define CURVES 10

/* Red and blue rounded, green (which has one bit more) cut off: near black that stays neutral. */
#define RGB(v) (uint16_t)(((((v) >> 16 & 255) * 31 + 127) / 255) << 11 | (((v) >> 8 & 255) * 63 / 255) << 5 | (((v) & 255) * 31 + 127) / 255)

/* The mockup's three themes, in enum color's order. */
static const uint16_t themes[THEMES][C_COUNT] = {
    {RGB(0x0b0d0f), RGB(0x1b1f22), RGB(0x2a2f33), RGB(0xf5f7f8), RGB(0xa8b1b7), RGB(0x2d3338), RGB(0x57d98a), RGB(0xffc53d),
     RGB(0xff6f61), RGB(0xff5a1f), RGB(0x1a0800), RGB(0xffd84a), RGB(0x48ccff), RGB(0x6be38f), RGB(0xff86dc)},
    {RGB(0xffffff), RGB(0xeceeef), RGB(0xd7dbde), RGB(0x000000), RGB(0x40474c), RGB(0xc9ced2), RGB(0x00713a), RGB(0x8a5200),
     RGB(0xbb1605), RGB(0xd94100), RGB(0xffffff), RGB(0x8a6100), RGB(0x0063a6), RGB(0x00743a), RGB(0xa8007b)},
    {RGB(0x0a0000), RGB(0x210504), RGB(0x390b08), RGB(0xff7a6b), RGB(0xc2493d), RGB(0x401310), RGB(0xff9a8c), RGB(0xff9a8c),
     RGB(0xff4330), RGB(0xd62f1c), RGB(0x110000), RGB(0xff8d7e), RGB(0xe5513f), RGB(0xffb3a8), RGB(0xb93a2b)},
};
static const uint16_t *pal = themes[0];

static const struct font *const fonts[] = {&f15, &f15b, &f17, &f18, &f18b, &f20b, &f24b, &f26b, &f34b, &f66b, &f92b};
#define FONTS (int)(sizeof fonts / sizeof *fonts)

enum op { RECT, FRAME, TEXT, DASH, LINE, CIRCLE, FLAG, TRACE, CURVE, AREA };

struct item {
    uint8_t op, col, alpha, k;
    int16_t x, y, w, h;  /* what it covers; LINE and CIRCLE: their geometry, in eighths */
    int16_t a, b;
};
static struct item items[ITEMS];
static int n_items;
static char chars[CHARS];
static int n_chars;
static struct curve {
    const int16_t *p;
    int16_t n, x0, x1;
} curves[CURVES];
static int n_curves;
static struct { int16_t cx, cy, r; } clip;
static uint32_t tile_hash[TX * TY];
static bool all = true, overflow;
static int most_items, most_chars;
static uint32_t tiles_drawn;

static uint16_t px[TW * TH];
static uint8_t mask[TW * TH];

void gfx_theme(int t)
{
    pal = themes[t >= 0 && t < THEMES ? t : 0];
    all = true;
}

void gfx_invalidate(void) { all = true; }
bool gfx_overflowed(void) { return overflow; }
void gfx_usage(int *i, int *c) { *i = most_items; *c = most_chars; }
uint32_t gfx_tiles_drawn(void) { return tiles_drawn; }

void gfx_begin(void)
{
    n_items = n_chars = n_curves = 0;
    overflow = false;
}

static struct item *add(enum op op, int x, int y, int w, int h, enum color c, int alpha)
{
    static struct item spare;
    if (n_items == ITEMS) {
        overflow = true;
        return &spare;
    }
    struct item *i = &items[n_items++];
    *i = (struct item){(uint8_t)op, (uint8_t)c, (uint8_t)alpha, 0, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, 0, 0};
    return i;
}

void gfx_rect(int x, int y, int w, int h, enum color c, int radius, int alpha)
{
    if (w <= 0 || h <= 0) return;
    add(RECT, x, y, w, h, c, alpha)->k = (uint8_t)radius;
}

void gfx_frame(int x, int y, int w, int h, enum color c, int width, int radius)
{
    struct item *i = add(FRAME, x, y, w, h, c, 32);
    i->k = (uint8_t)radius;
    i->a = (int16_t)width;
}

void gfx_dash_h(int x, int y, int w, enum color c, int width, int on, int off)
{
    struct item *i = add(DASH, x, y, w, width, c, 32);
    i->a = (int16_t)on;
    i->b = (int16_t)off;
}

void gfx_dash_v(int x, int y, int h, enum color c, int width, int on, int off)
{
    struct item *i = add(DASH, x, y, width, h, c, 32);
    i->a = (int16_t)on;
    i->b = (int16_t)off;
    i->k = 1;
}

void gfx_line(int x0, int y0, int x1, int y1, int width, enum color c) { add(LINE, x0, y0, x1, y1, c, 32)->a = (int16_t)width; }

void gfx_circle(int cx, int cy, int r, int width, enum color c, bool clipped)
{
    struct item *i = add(CIRCLE, cx, cy, r, width, c, 32);
    i->k = clipped;
}

void gfx_clip_circle(int cx, int cy, int r)
{
    clip.cx = (int16_t)cx;
    clip.cy = (int16_t)cy;
    clip.r = (int16_t)r;
}

void gfx_flag(int x, int y, enum color c) { add(FLAG, x - 10, y - 16, 20, 17, c, 32); }

/* ---- text ---- */

/* The next character of UTF-8 as a glyph number + 1 (0: the end). */
static int next_glyph(const char **s, bool digits)
{
    static const uint16_t extra[] = {0x2212, 0x03A9, 0x00B5, 0x00B0, 0x00B7, 0x2013, 0x2026, 0x25C0, 0x25B6, 0x232B};
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = *p;
    if (!c) return 0;
    if (c < 0x80) {
        p++;
    } else if (c < 0xE0) {
        c = (c & 0x1F) << 6 | (p[1] & 0x3F);
        p += 2;
    } else {
        c = (c & 0x0F) << 12 | (uint32_t)(p[1] & 0x3F) << 6 | (p[2] & 0x3F);
        p += 3;
    }
    *s = (const char *)p;
    if (digits) {
        if (c >= '0' && c <= '9') return (int)c - '0' + 1;
        return c == '.' ? 11 : c == '>' ? 12 : c == 0x2013 ? 13 : c == '~' ? 14 : 15;
    }
    if (c >= 32 && c < 127) return (int)c - 31;
    for (int i = 0; i < 10; i++)
        if (extra[i] == c) return 96 + i;
    return '?' - 31;
}

static int advance(const struct font *f, int g)
{
    return f->g[g - 1].adv - (f->digits ? f->px * 16 / 50 : 0);  /* the big figures sit closer */
}

int gfx_width(const struct font *f, const char *s)
{
    int w = 0;
    for (int g; (g = next_glyph(&s, f->digits));) w += advance(f, g);
    return (w + 8) >> 4;
}

int gfx_text_alpha(const struct font *f, int x, int y, enum align a, enum color c, int alpha, const char *s)
{
    int w = gfx_width(f, s), at = n_chars;
    x -= a == CENTER ? w / 2 : a == RIGHT ? w : 0;
    if (n_chars + (int)strlen(s) + 1 > CHARS) {
        overflow = true;
        return w;
    }
    for (int g; (g = next_glyph(&s, f->digits));) chars[n_chars++] = (char)g;
    chars[n_chars++] = 0;
    struct item *i = add(TEXT, x - 2, y - f->px, w + 6, f->px + f->px / 3 + 1, c, alpha);
    for (int k = 0; k < FONTS; k++)
        if (fonts[k] == f) i->k = (uint8_t)k;
    i->a = (int16_t)at;
    i->b = (int16_t)y;
    return w;
}

int gfx_text(const struct font *f, int x, int y, enum align a, enum color c, const char *s)
{
    return gfx_text_alpha(f, x, y, a, c, 32, s);
}

int gfx_para(const struct font *f, int x, int y, int w, int step, int max, enum color c, const char *s)
{
    char line[96];
    int lines = 0;
    while (*s && lines < max) {
        size_t n = 0, last = 0;
        for (;;) {
            size_t e = n;
            while (s[e] == ' ') e++;
            while (s[e] && s[e] != ' ') e++;
            if (e == n || e >= sizeof line) break;
            memcpy(line, s, e);
            line[e] = 0;
            if (last && gfx_width(f, line) > w) break;
            last = n = e;
        }
        if (!last) break;
        memcpy(line, s, last);
        line[last] = 0;
        gfx_text(f, x, y + lines * step, LEFT, c, line);
        lines++;
        s += last;
        while (*s == ' ') s++;
    }
    return lines;
}

/* ---- curves ---- */

static struct item *curve(enum op op, const int16_t *p, int n, int x0, int x1, int pad, int top, int bottom, enum color c, int alpha)
{
    if (n_curves == CURVES || n < 2) {
        overflow = overflow || n >= 2;
        return 0;
    }
    curves[n_curves] = (struct curve){p, (int16_t)n, (int16_t)x0, (int16_t)x1};
    struct item *i = add(op, (x0 - pad) / SUB - 1, top, (x1 - x0 + 2 * pad) / SUB + 3, bottom - top, c, alpha);
    i->a = (int16_t)n_curves++;
    return i;
}

void gfx_trace(const int16_t *y, int n, int x0, int x1, int width, enum color c, int alpha, bool dashed)
{
    int lo = INT16_MAX, hi = INT16_MIN;
    for (int i = 0; i < n; i++) {
        if (y[i] == GAP) continue;
        if (y[i] < lo) lo = y[i];
        if (y[i] > hi) hi = y[i];
    }
    if (hi < lo) return;
    struct item *i = curve(TRACE, y, n, x0, x1, width, (lo - width) / SUB - 1, (hi + width) / SUB + 2, c, alpha);
    if (!i) return;
    i->k = (uint8_t)width;
    i->b = dashed;
}

void gfx_curve(const int16_t *xy, int n, int width, enum color c, int alpha)
{
    int x0 = INT16_MAX, x1 = INT16_MIN, y0 = INT16_MAX, y1 = INT16_MIN;
    for (int i = 0; i < n; i++) {
        int x = xy[2 * i], y = xy[2 * i + 1];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    struct item *i = curve(CURVE, xy, n, x0, x1, width, (y0 - width) / SUB - 1, (y1 + width) / SUB + 2, c, alpha);
    if (i) i->k = (uint8_t)width;
}

void gfx_area(const int16_t *y, int n, int x0, int x1, int bottom, enum color c, int alpha)
{
    int lo = INT16_MAX;
    for (int i = 0; i < n; i++)
        if (y[i] != GAP && y[i] < lo) lo = y[i];
    struct item *i = curve(AREA, y, n, x0, x1, 0, lo / SUB, bottom, c, alpha);
    if (i) i->b = (int16_t)bottom;
}

/* ---- drawing a tile ---- */

static int tx, ty, th;  /* the tile's corner and height */

static inline void blend(uint16_t *d, uint32_t fg, int a)  /* a: 0 to 32 */
{
    uint32_t f = (fg | fg << 16) & 0x07E0F81Fu, b = (*d | (uint32_t)*d << 16) & 0x07E0F81Fu;
    b = (b + (((f - b) * (uint32_t)a) >> 5)) & 0x07E0F81Fu;
    *d = (uint16_t)(b | b >> 16);
}

static uint32_t isqrt(uint32_t v)
{
    uint32_t r = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
    }
    return r;
}

/* Intersects a box with the tile, in tile coordinates; false when nothing is left. */
static bool box(int x, int y, int w, int h, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = x - tx > 0 ? x - tx : 0;
    *y0 = y - ty > 0 ? y - ty : 0;
    *x1 = x + w - tx < TW ? x + w - tx : TW;
    *y1 = y + h - ty < th ? y + h - ty : th;
    return *x0 < *x1 && *y0 < *y1;
}

/* How much of the pixel at (cx, cy) from a corner's centre lies inside radius r: 0 to 8. */
static int corner(int dx, int dy, int r)
{
    int x = dx * 8 + 4, y = dy * 8 + 4;
    int d = r * 8 + 4 - (int)isqrt((uint32_t)(x * x + y * y));
    return d < 0 ? 0 : d > 8 ? 8 : d;
}

static int round_cover(const struct item *i, int x, int y, int in, int r)
{
    /* x, y on the screen; the rectangle drawn in by `in` pixels on every side. */
    int l = x - i->x - in, t = y - i->y - in, w = i->w - 2 * in, h = i->h - 2 * in;
    if (l < 0 || t < 0 || l >= w || t >= h) return 0;
    if (l >= w - r) l = w - 1 - l;
    if (t >= h - r) t = h - 1 - t;
    return l < r && t < r ? corner(r - 1 - l, r - 1 - t, r) : 8;
}

static void draw_rect(const struct item *i, uint16_t c)
{
    int x0, y0, x1, y1;
    if (!box(i->x, i->y, i->w, i->h, &x0, &y0, &x1, &y1)) return;
    for (int y = y0; y < y1; y++) {
        uint16_t *d = px + y * TW;
        int t = y + ty - i->y, edge = t < i->k || t >= i->h - i->k;
        for (int x = x0; x < x1; x++) {
            int a = i->alpha;
            int l = x + tx - i->x;
            if (edge && (l < i->k || l >= i->w - i->k)) a = a * round_cover(i, x + tx, y + ty, 0, i->k) / 8;
            if (a == 32) d[x] = c;
            else if (a) blend(&d[x], c, a);
        }
    }
}

static void draw_frame(const struct item *i, uint16_t c)
{
    int x0, y0, x1, y1;
    if (!box(i->x, i->y, i->w, i->h, &x0, &y0, &x1, &y1)) return;
    int in = i->k > i->a ? i->k - i->a : 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int a = round_cover(i, x + tx, y + ty, 0, i->k) - round_cover(i, x + tx, y + ty, i->a, in);
            if (a > 0) blend(&px[y * TW + x], c, a * 4);
        }
}

static void draw_dash(const struct item *i, uint16_t c)
{
    int x0, y0, x1, y1;
    if (!box(i->x, i->y, i->w, i->h, &x0, &y0, &x1, &y1)) return;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int at = i->k ? y + ty - i->y : x + tx - i->x;
            if (at % (i->a + i->b) < i->a) px[y * TW + x] = c;
        }
}

static void draw_text(const struct item *i, uint16_t c)
{
    const struct font *f = fonts[i->k];
    int pen = (i->x + 2) * 16, base = i->b;
    for (const char *s = chars + i->a; *s; s++) {
        int id = (uint8_t)*s;
        const struct glyph *g = &f->g[id - 1];
        int w = g->w & 127, h = g->h, gx = ((pen + 8) >> 4) + g->x - tx, gy = base + g->y - ty;
        pen += advance(f, id);
        if (gx >= TW || gx + w <= 0 || gy >= th || gy + h <= 0 || !w) continue;
        const uint8_t *p = f->bits + g->off;
        int run = 0, v = 0;
        for (int k = 0, y = gy, end = h; end; end--, y++) {
            if (y >= th) break;
            uint16_t *row = y >= 0 ? px + y * TW : 0;
            for (int q = 0; q < w; q++, k++) {
                if (g->w & 128) {
                    if (!run) {
                        v = *p >> 4;
                        run = (*p++ & 15) + 1;
                    }
                    run--;
                } else {
                    v = k & 1 ? p[k >> 1] & 15 : p[k >> 1] >> 4;
                }
                int x = gx + q;
                if (!v || !row || x < 0 || x >= TW) continue;
                int a = (v * i->alpha + 7) / 15;
                if (a >= 32) row[x] = c;
                else blend(&row[x], c, a);
            }
        }
    }
}

/* Covers the mask with a line of round ends from a to b (eighths, tile coordinates). */
static void segment(int ax, int ay, int bx, int by, int width)
{
    int reach = width / 2 + 4;  /* half the width and half a pixel */
    int x0 = (ax < bx ? ax : bx) - reach, x1 = (ax > bx ? ax : bx) + reach;
    int y0 = (ay < by ? ay : by) - reach, y1 = (ay > by ? ay : by) + reach;
    if (x1 < 0 || y1 < 0 || x0 >= TW * SUB || y0 >= th * SUB) return;
    x0 = x0 < 0 ? 0 : x0 / SUB;
    y0 = y0 < 0 ? 0 : y0 / SUB;
    x1 = x1 / SUB < TW - 1 ? x1 / SUB : TW - 1;
    y1 = y1 / SUB < th - 1 ? y1 / SUB : th - 1;
    int dx = bx - ax, dy = by - ay;
    uint32_t len2 = (uint32_t)(dx * dx) + (uint32_t)(dy * dy);
    uint32_t inv = len2 ? (1u << 20) / (isqrt(len2 << 4) | 1) : 0;
    /* inv = 2^18 / length (the root was taken of 16 x the square, 4 x the length) */
    for (int y = y0; y <= y1; y++) {
        int vy = y * SUB + 4 - ay;
        uint8_t *m = mask + y * TW;
        for (int x = x0; x <= x1; x++) {
            int vx = x * SUB + 4 - ax;
            int dot = vx * dx + vy * dy, d;
            if (dot > 0 && (uint32_t)dot < len2) {
                int cross = vx * dy - vy * dx;
                if (cross < 0) cross = -cross;
                d = (int)(((uint64_t)(uint32_t)cross * inv) >> 18);
                if (d >= reach) continue;
            } else {
                int ex = dot > 0 ? vx - dx : vx, ey = dot > 0 ? vy - dy : vy;
                int d2 = ex * ex + ey * ey;
                if (d2 >= reach * reach) continue;
                d = (int)isqrt((uint32_t)d2);
            }
            int a = reach - d;
            if (a > 8) a = 8;
            if (a > m[x]) m[x] = (uint8_t)a;
        }
    }
}

static void paint_mask(uint16_t c, int alpha, bool dashed)
{
    for (int k = 0; k < TW * th; k++) {
        if (!mask[k]) continue;
        if (dashed && ((k % TW + tx) & 7) > 4) continue;
        blend(&px[k], c, mask[k] * alpha / 8);
    }
}

static int curve_x(const struct curve *q, int i) { return q->x0 + (int)((int32_t)i * (q->x1 - q->x0) / (q->n - 1)); }

/* The points of an evenly spread curve that can touch the tile. */
static void span(const struct curve *q, int pad, int *from, int *to)
{
    int w = q->x1 - q->x0 > 0 ? q->x1 - q->x0 : 1;
    int a = (int)((int32_t)(tx * SUB - pad - q->x0) * (q->n - 1) / w) - 1;
    int b = (int)((int32_t)((tx + TW) * SUB + pad - q->x0) * (q->n - 1) / w) + 2;
    *from = a < 0 ? 0 : a;
    *to = b > q->n - 1 ? q->n - 1 : b;
}

static void draw_curve(const struct item *i, uint16_t c)
{
    const struct curve *q = &curves[i->a];
    memset(mask, 0, (size_t)(TW * th));
    int ox = tx * SUB, oy = ty * SUB;
    if (i->op == TRACE) {
        int a, b;
        span(q, i->k, &a, &b);
        for (int k = a; k < b; k++) {
            if (q->p[k] == GAP || q->p[k + 1] == GAP) continue;
            segment(curve_x(q, k) - ox, q->p[k] - oy, curve_x(q, k + 1) - ox, q->p[k + 1] - oy, i->k);
        }
    } else {
        for (int k = 0; k + 1 < q->n; k++)
            segment(q->p[2 * k] - ox, q->p[2 * k + 1] - oy, q->p[2 * k + 2] - ox, q->p[2 * k + 3] - oy, i->k);
    }
    paint_mask(c, i->alpha, i->op == TRACE && i->b);
}

static void draw_area(const struct item *i, uint16_t c)
{
    const struct curve *q = &curves[i->a];
    int k = 0;
    for (int x = 0; x < TW; x++) {
        int at = (x + tx) * SUB + 4;
        if (at < q->x0 || at > q->x1) continue;
        if (!k) {
            int b;
            span(q, 0, &k, &b);
        }
        while (k < q->n - 2 && curve_x(q, k + 1) < at) k++;
        int xa = curve_x(q, k), xb = curve_x(q, k + 1), ya = q->p[k], yb = q->p[k + 1];
        if (ya == GAP || yb == GAP) continue;
        int y = (ya + (xb > xa ? (yb - ya) * (at - xa) / (xb - xa) : 0)) / SUB - ty;
        for (y = y < 0 ? 0 : y; y < th && y + ty < i->b; y++) blend(&px[y * TW + x], c, i->alpha);
    }
}

static void draw_line(const struct item *i, uint16_t c)
{
    memset(mask, 0, (size_t)(TW * th));
    segment(i->x - tx * SUB, i->y - ty * SUB, i->w - tx * SUB, i->h - ty * SUB, i->a);
    paint_mask(c, 32, false);
}

static void draw_circle(const struct item *i, uint16_t c)
{
    int cx = i->x - tx * SUB, cy = i->y - ty * SUB, r = i->w, hw = i->h / 2;
    for (int y = 0; y < th; y++) {
        int dy = y * SUB + 4 - cy, out = r + hw + 8;
        if (dy > out || dy < -out) continue;
        int reach = (int)isqrt((uint32_t)(out * out - dy * dy));
        int a0 = (cx - reach) / SUB, a1 = (cx + reach) / SUB, hole = 0;
        int in = i->h ? r - hw - 8 : 0;
        if (in > 0 && dy < in && dy > -in) hole = (int)isqrt((uint32_t)(in * in - dy * dy));
        if (a0 < 0) a0 = 0;
        if (a1 > TW - 1) a1 = TW - 1;
        for (int x = a0; x <= a1; x++) {
            int dx = x * SUB + 4 - cx;
            if (hole && dx < hole && dx > -hole) {  /* jump over the empty middle */
                x = (cx + hole) / SUB;
                if (x > a1) break;
                dx = x * SUB + 4 - cx;
            }
            int d = (int)isqrt((uint32_t)(dx * dx + dy * dy)) - r, a;
            if (i->h) a = hw + 4 - (d < 0 ? -d : d);
            else a = 4 - d;
            if (a <= 0) continue;
            if (a > 8) a = 8;
            if (i->k) {
                int ex = (x + tx) * SUB + 4 - clip.cx, ey = (y + ty) * SUB + 4 - clip.cy;
                if (ex * ex + ey * ey > clip.r * clip.r) continue;
            }
            blend(&px[y * TW + x], c, a * 4);
        }
    }
}

static void draw_flag(const struct item *i, uint16_t c)
{
    int tip = i->y + 16, mid = i->x + 10;  /* 18 wide at the top, 15 high */
    for (int y = 0; y < th; y++) {
        int up = tip - (y + ty);
        if (up <= 0 || up > 15) continue;
        int half = up * 8 * 9 / 15 - 2;
        for (int x = 0; x < TW; x++) {
            int d = (x + tx - mid) * 8 + 4;
            if (d < 0) d = -d;
            int a = half + 4 - d;
            if (a > 0) blend(&px[y * TW + x], c, a > 8 ? 32 : a * 4);
        }
    }
}

/* ---- tiles ---- */

static bool touches(const struct item *i)
{
    int x = i->x, y = i->y, w = i->w, h = i->h;
    if (i->op == LINE) {
        int p = i->a / SUB + 2, x0 = x < w ? x : w, x1 = x < w ? w : x, y0 = y < h ? y : h, y1 = y < h ? h : y;
        x = x0 / SUB - p;
        w = (x1 - x0) / SUB + 2 * p;
        y = y0 / SUB - p;
        h = (y1 - y0) / SUB + 2 * p;
    } else if (i->op == CIRCLE) {
        int r = (i->w + i->h) / SUB + 2;
        x = x / SUB - r;
        y = y / SUB - r;
        w = h = 2 * r + 1;
    }
    return x < tx + TW && x + w > tx && y < ty + th && y + h > ty;
}

static uint32_t mix(uint32_t h, const void *p, int n)  /* n bytes */
{
    const uint8_t *b = p;
    for (; n >= 2; n -= 2, b += 2) h = (h ^ (uint32_t)(b[0] | b[1] << 8)) * 16777619u;
    if (n) h = (h ^ *b) * 16777619u;
    return h;
}

static uint32_t hash_tile(void)
{
    uint32_t h = 2166136261u;
    for (int k = 0; k < n_items; k++) {
        const struct item *i = &items[k];
        if (!touches(i)) continue;
        if (i->op == TEXT) {
            struct item t = *i;
            t.a = 0;  /* where the string is kept doesn't matter, what it says does */
            h = mix(h, &t, sizeof t);
            h = mix(h, chars + i->a, (int)strlen(chars + i->a));
        } else if (i->op >= TRACE) {
            const struct curve *q = &curves[i->a];
            struct item t = *i;
            t.a = t.y = t.h = 0;
            h = mix(h, &t, sizeof t);
            h = mix(h, &q->n, 6);
            if (i->op == CURVE) {
                h = mix(h, q->p, q->n * 4);
            } else {
                int a, b;
                span(q, i->op == TRACE ? i->k : 0, &a, &b);
                if (b >= a) h = mix(h, q->p + a, (b - a + 1) * 2);
            }
        } else {
            h = mix(h, i, sizeof *i);
            if (i->op == CIRCLE && i->k) h = mix(h, &clip, sizeof clip);
        }
    }
    return h ? h : 1;
}

static void render_tile(void)
{
    uint16_t bg = pal[C_B];
    for (int k = 0; k < TW * th; k++) px[k] = bg;
    for (int k = 0; k < n_items; k++) {
        const struct item *i = &items[k];
        if (!touches(i)) continue;
        uint16_t c = pal[i->col];
        switch (i->op) {
        case RECT: draw_rect(i, c); break;
        case FRAME: draw_frame(i, c); break;
        case TEXT: draw_text(i, c); break;
        case DASH: draw_dash(i, c); break;
        case LINE: draw_line(i, c); break;
        case CIRCLE: draw_circle(i, c); break;
        case FLAG: draw_flag(i, c); break;
        case AREA: draw_area(i, c); break;
        default: draw_curve(i, c); break;
        }
    }
}

void gfx_end(void)
{
    if (n_items > most_items) most_items = n_items;
    if (n_chars > most_chars) most_chars = n_chars;
    th = TH;
    for (int r = 0; r < TY; r++)
        for (int q = 0; q < TX; q++) {
            tx = q * TW;
            ty = r * TH;
            uint32_t h = hash_tile();
            if (!all && tile_hash[r * TX + q] == h) continue;
            tile_hash[r * TX + q] = h;
            render_tile();
            engine_screen_blit((uint16_t)tx, (uint16_t)ty, TW, TH, px);
            tiles_drawn++;
        }
    all = false;
}

void gfx_row(int y, uint16_t out[GFX_W])
{
    th = 1;
    ty = y;
    for (int q = 0; q < TX; q++) {
        tx = q * TW;
        render_tile();
        memcpy(out + tx, px, TW * 2);
    }
}

#ifdef SIM
/* For the simulator's `find`: item i's string and its middle. 0 when it isn't text, -1 past the end. */
int gfx_string(int i, char *out, int size, int *x, int *y);
int gfx_string(int i, char *out, int size, int *x, int *y)
{
    static const char *const extra[] = {"−", "Ω", "µ", "°", "·", "–", "…", "◀", "▶", "⌫"};
    if (i >= n_items) return -1;
    if (items[i].op != TEXT) return 0;
    const bool big = fonts[items[i].k]->digits;
    int n = 0;
    for (const char *s = chars + items[i].a; *s && n + 4 < size; s++) {
        int g = (uint8_t)*s;
        if (big) out[n++] = "?0123456789.>-~ "[g];
        else if (g < 96) out[n++] = (char)(g + 31);
        else n += (int)strlen(strcpy(out + n, extra[g - 96]));
    }
    out[n] = 0;
    *x = items[i].x + items[i].w / 2;
    *y = items[i].b - 4;
    return 1;
}
#endif
