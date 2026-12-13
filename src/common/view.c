/* The screens, laid out as the mockup: 58 pixels of top bar, 358 of content, 64 of buttons. */
#include <math.h>
#include <string.h>

#include "app.h"
#include "engine.h"
#include "gfx.h"
#include "saved.h"
#include "tools.h"
#include "version.h"
#include "work.h"

#define TOP 58
#define BOTTOM 416
#if MODEL_SMALL_SCREEN
#define SMALL_LINE 19
#define FLAG_TEXT 21
#define FIGURE 199
#define HEADLINE 235
#define HEADLINE_STEP 25
#define CARD_NAME 82
#else
#define SMALL_LINE 17     /* from one line of small text in a button to the next */
#define FLAG_TEXT 18      /* a marker's number over its tip */
#define FIGURE 201        /* the big figure's foot, the line below it, its lines' distance */
#define HEADLINE 230
#define HEADLINE_STEP 23
#define CARD_NAME 84      /* a trace's name on its card */
#endif
#define S(x) ((int)((x) * SUB))

struct button buttons[MAX_BUTTONS];
int button_count, focus_count;
static int plot_l, plot_r, plot_t, plot_b;  /* the chart that takes a finger, 0 when none */

float app_zo_z0(void);
int app_cross(void);

/* ---- pieces ---- */

static int base(const struct font *f, int middle) { return middle + (gfx_font(f) * 2 + 2) / 5; }

/* A height at y where the display has its own measure for the bars (gfx.h). */
static int fit(int y, int v)
{
#if MODEL_SMALL_SCREEN
    return y >= BOTTOM ? (v * 16 + 12) / 25 : y < TOP ? (v * 17 + 11) / 22 : v;
#else
    return v;
#endif
}

static bool hot(int i) { return app.pressed == i; }

static struct button *area(int x, int y, int w, int h, enum action act, int arg, int flags)
{
    static struct button spare;
    if (button_count == MAX_BUTTONS) return &spare;
    struct button *b = &buttons[button_count++];
    *b = (struct button){(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint8_t)act, (int16_t)arg, (uint8_t)flags};
    return b;
}

/* Colours for button i's own texts, after its background is drawn. */
static enum color ink(int i, enum color usual) { return hot(i) || (buttons[i].flags & B_HI) ? C_ON : usual; }

static int plate(int x, int y, int w, int h, enum action act, int arg, int flags, enum color back)
{
    int i = button_count;
    area(x, y, w, h, act, arg, flags);
    if (i == MAX_BUTTONS) return i - 1;
    bool off = flags & B_OFF;
    gfx_rect(x, y, w, h, hot(i) || (flags & B_HI) ? C_AC : back, 6, off ? 14 : 32);
    return i;
}

static void centered(const struct font *f, int x, int y, enum color c, bool off, const char *s)
{
    gfx_text_alpha(f, x, y, CENTER, c, off ? 14 : 32, s);
}

/* A button with one to three lines in its middle: big, then small ones. */
static int btn(int x, int y, int w, int h, enum action act, int arg, int flags, const struct font *f, const char *a, const char *b,
               enum color bc, const char *c, enum color cc)
{
    int i = plate(x, y, w, h, act, arg, flags, C_P);
    bool off = flags & B_OFF;
    int lh = gfx_font(f) * 23 / 20, small = c && h < 80 ? 17 : SMALL_LINE, total = lh + (b ? small : 0) + (c ? small : 0);
    int top = y + (h - fit(y, total)) / 2, cx = x + w / 2;
    centered(f, cx, top + fit(y, base(f, lh / 2)), off ? C_M : ink(i, C_T), off, a);
    if (b) centered(&f15, cx, top + fit(y, base(&f15, lh + small / 2)), ink(i, bc), off, b);
    if (c) centered(&f15, cx, top + fit(y, base(&f15, lh + small + small / 2)), ink(i, cc), off, c);
    return i;
}

static struct { int x, left, flex; } bar_;
static void bar(int flex)  /* of this many parts in all */
{
    bar_.x = 0;
    bar_.left = 800;
    bar_.flex = flex;
}
static int bb(int parts, enum action act, int arg, int flags, const char *a, const char *b)
{
    int w = (bar_.left - 4 * (bar_.flex - 1)) * parts / bar_.flex + 4 * (parts - 1);
    int i = btn(bar_.x, 420, w, 60, act, arg, flags | B_BAR, &f18, a, b, C_M, 0, C_M);
    bar_.x += w + 4;
    bar_.left -= w + 4;
    bar_.flex -= parts;
    return i;
}

static void home_icon(int x, int y, enum color c)
{
    static const int8_t p[] = {4, 14, 15, 4, 26, 14, 26, 26, 18, 26, 18, 18, 12, 18, 12, 26, 4, 26, 4, 14};
    for (int i = 0; i < 18; i += 2)
        gfx_line(S(x + p[i]), S(y + p[i + 1]), S(x + p[i + 2]), S(y + p[i + 3]), 24, c);
}

/* How much of the part at hand is measured, over all its ranges, in percent. */
static int cal_part(void) { return ((app.c.all ? 100 * app.c.range : 0) + cal_progress()) / app_cal_ranges(); }

static void top(const char *title, int segment /* 0 none, 1 simple, 2 expert */)
{
    char b[48];
    int x = 10, right = 800, p;
    gfx_rect(0, 56, 800, 2, C_G, 0, 32);
    if (app_progress(&p) || app.c.busy) gfx_rect(0, 56, 8 * (app.c.busy ? cal_part() : p), 2, C_M, 0, 32);
    if (app.view != V_HOME) {
        int i = button_count;
        area(0, 0, 64, 54, A_HOME, 0, 0);
        home_icon(17, 12, hot(i) ? C_AC : C_T);
        x = 68;
    }
#if MODEL_BATTERY
    fmt(b, "%d", app_battery());
    strcat(b, "%");
    gfx_text(&f17, right - 12, 33, RIGHT, C_M, b);
    right -= 56;
#else
    right -= 8;
#endif
    if (segment) {
        gfx_rect(right - 156, 3, 156, 48, C_P, 6, 32);
        for (int k = 0; k < 2; k++) {
            int i = plate(right - 156 + 78 * k, 3, 78, 48, k ? A_EXPERT : A_SIMPLE, 0, segment == k + 1 ? B_HI : 0, C_P);
            centered(&f18, right - 117 + 78 * k, 34, ink(i, C_T), false, k ? "Expert" : "Simple");
        }
        right -= 160;
    }
    if (app.view != V_CAL) {
        bool any = false;
        for (int r = 0; r < CAL_RANGES; r++) any |= cal_taken(r) != 0;
        bool home = app.view == V_HOME, ok = home ? any : app.cal >= 0;
        if (home) strcpy(b, any ? "Cal ready" : "Not calibrated");
        else if (ok) fmt(b, "Cal: %s", cal_range(app.cal).name);
        else strcpy(b, !cal_enabled() ? "Cal off" : any ? "Outside cal" : "No calibration");
        int w = gfx_width(&f18b, b) + 16;
        if (w < 132) w = 132;
        int i = button_count;
        area(right - w, 0, w, 54, A_CAL, 0, 0);
        gfx_text(&f18b, right - w / 2, 34, CENTER, hot(i) ? C_AC : ok ? C_OK : C_WA, b);
        right -= w + 4;
    }
    if (app.toast) {
        int w = right - x, lines = gfx_width(&f18, app.toast) > w ? 2 : 1;
        gfx_para(&f18, x, lines == 2 ? 25 : 34, w, 20, 2, C_AC, app.toast);
    } else {
        gfx_text(&f24b, x, 36, LEFT, C_T, title);
    }
}

/* Curves: room in the shared memory, and whether what is there is still right. */
static int curve_used;
static bool curve_kept;
static int16_t *room(int n)
{
    if (curve_used + n > WORK_POINTS) return 0;
    int16_t *p = work.curves + curve_used;
    curve_used += n;
    return p;
}

static void curves_for(uint32_t a, uint32_t b)  /* what they depend on, besides the sweep and the view */
{
    static uint32_t was[8];
    uint32_t now[8] = {app.data_gen, (uint32_t)app.view << 8 | app.tool, a, b, cur()->a, cur()->b, cur()->n, cur()->compare};
    curve_used = 0;
    curve_kept = memcmp(was, now, sizeof was) == 0;
    memcpy(was, now, sizeof was);
}

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* y pixels for v on a scale from lo at bottom to hi at top, in eighths. */
static int16_t ypos(float v, float lo, float hi, int t, int b) { return (int16_t)(S(b) - (clampf(v, lo, hi) - lo) / (hi - lo) * S(b - t)); }

static int xpos(uint32_t f, int l, int r)  /* pixels */
{
    const struct setup *s = cur();
    double q = ((double)f - s->a) / (double)(s->b - s->a);
    return l + (int)(q * (r - l) + (q < 0 ? -.5 : .5));
}

static void ticks(int l, int r, int y)
{
    const struct setup *s = cur();
    int n = r - l > 420 ? 5 : 4;
    for (int i = 0; i < n; i++) {
        char b[16];
        uint32_t f = s->a + (uint32_t)((uint64_t)(s->b - s->a) * (uint32_t)i / (uint32_t)(n - 1));
        mhz(b, f, s->b - s->a < 20000000 ? 3 : 1);
        gfx_text(&f15, l + (r - l) * i / (n - 1), y, i ? i == n - 1 ? RIGHT : CENTER : LEFT, C_M, b);
    }
}

static void grid_line(int y, int l, int r, const char *label)
{
    gfx_rect(l, y, r - l, 1, C_G, 0, 32);
    gfx_text(&f15, l - 6, y + 5, RIGHT, C_M, label);
}

static void plot_area(int l, int r, int t, int b)
{
    plot_l = l;
    plot_r = r;
    plot_t = t;
    plot_b = b;
}

bool view_plot(int x, int y, float *at)
{
    if (plot_r <= plot_l || y < plot_t || y > plot_b || x < plot_l - 20 || x > plot_r + 20) return false;
    *at = (float)(x - plot_l) / (float)(plot_r - plot_l);
    return true;
}

/* ---- the left column of the four simple tools ---- */

static void target(const char *muted, const char *bold, const char *muted2, const char *bold2, enum action act, int arg)
{
    int i = plate(12, 66, 266, 52, act, arg, 0, C_P), x = 22;
    if (muted) x += gfx_text(&f18, x, 99, LEFT, ink(i, C_M), muted);
    x += gfx_text(&f18b, x, 99, LEFT, ink(i, C_T), bold);
    if (muted2) x += gfx_text(&f18, x, 99, LEFT, ink(i, C_M), muted2);
    if (bold2) gfx_text(&f18b, x, 99, LEFT, ink(i, C_T), bold2);
}

static void big(const char *v, const char *unit, const char *word, enum color c)
{
    int x = 10 + gfx_text(&f92b, 10, FIGURE, LEFT, C_T, v) + 10;
    if (unit && *unit) x += gfx_text(&f34b, x - 2, FIGURE, LEFT, C_T, unit) + 10;
    gfx_text(&f26b, x, FIGURE, LEFT, c, word);
}

static void hint_text(const char *head, const char *text, enum color c)
{
    int lines = gfx_para(&f20b, 12, HEADLINE, 266, HEADLINE_STEP, 2, c, head);
    gfx_para(&f17, 12, HEADLINE + 1 + lines * HEADLINE_STEP, 266, 20, lines > 1 ? 2 : 3, C_M, text);
}

static void facts(const char *const row[3][2])
{
    for (int i = 0; i < 3; i++) {
        int y = 308 + i * 345 / 10;
        gfx_rect(12, y, 266, 1, C_G, 0, 32);
        gfx_text(&f18, 12, y + 25, LEFT, C_M, row[i][0]);
        gfx_text(&f18b, 278, y + 25, RIGHT, C_T, row[i][1]);
    }
}

static const enum color levels[] = {C_T, C_OK, C_WA, C_NO};

static void save_compare(void)
{
    bb(1, A_SAVE, 0, 0, "Save", 0);
    bb(1, A_COMPARE, 0, cur()->compare ? B_HI : 0, cur()->compare ? "Stop compare" : "Compare", 0);
}

static void band_buttons(void)
{
    bb(1, A_SHEET, SH_BAND, 0, bands[app.k.band].name, "Change band");
    bb(1, A_BAND_STEP, -1, 0, "◀", "Band");
    bb(1, A_BAND_STEP, 1, 0, "▶", "Band");
}

/* ---- Antenna ---- */

static void antenna_chart(void)
{
    const int l = 284 + 40, r = 284 + 500, t = TOP + 14, b = TOP + 322;
    static const float tops[3] = {3, 5, 10}, steps[3] = {.5f, 1, 2};
    float hi = tops[app.k.smax];
    const struct band *q = &bands[app.k.band];
    const struct setup *s = cur();
    char n[24];
    int ba = xpos(q->a, l, r), be = xpos(q->b, l, r);
    ba = ba < l ? l : ba > r ? r : ba;
    be = be < l ? l : be > r ? r : be;
    gfx_rect(ba, t, be - ba, b - t, C_P, 0, 32);
    if (be - ba > 60) {
        fmt(n, "%s band", q->name);
        gfx_text(&f15, ba + 7, t + 18, LEFT, C_M, n);
    }
    for (float v = 1; v <= hi + .01f; v += steps[app.k.smax]) {
        fmt(n, app.k.smax ? "%.0f" : v == (int)v ? "%.0f" : "%.1f", (double)v);
        grid_line(ypos(v, 1, hi, t, b) / SUB, l, r, n);
    }
    int two = ypos(2, 1, hi, t, b) / SUB;
    gfx_dash_h(l, two - 1, r - l, C_WA, 2, 7, 5);
    gfx_text(&f15, r - 4, two - 6, RIGHT, C_WA, "2 : 1");
    curves_for(app.k.smax, 0);
    if (ref_shown()) {
        int16_t *y = room(ref.n);
        for (int i = 0; y && !curve_kept && i < ref.n; i++) y[i] = ypos(g_swr(ref_g(i)), 1, hi, t, b);
        if (y) gfx_trace(y, ref.n, S(l), S(r), 24, C_M, 32, true);
    }
    int m = app_near(s->mk[0].f), mx = xpos(s->mk[0].f, l, r);
    if (app.have) {
        int16_t *y = room(s->n);
        for (int i = 0; !curve_kept && i < s->n; i++) y[i] = ypos(g_swr(s11[i]), 1, hi, t, b);
        gfx_trace(y, s->n, S(l), S(r), 32, C_T1, 32, false);
    }
    gfx_rect(mx - 1, t, 2, b - t, C_AC, 0, 32);
    if (app.have) {
        gfx_circle(S(mx), ypos(g_swr(s11[m]), 1, hi, t, b), S(7), 0, C_AC, false);
        if (!ant.none && !ant.flat) gfx_circle(S(xpos(ant.f, l, r)), ypos(ant.best, 1, hi, t, b), S(8), 24, C_T, false);
    }
    ticks(l, r, b + 20);
    area(284, TOP, 40, 320, A_SMAX, 0, 0);
    plot_area(l, r, t, b);
}

static void v_antenna(void)
{
    char a[32], b[48], z[40], rl[16], w[16];
    struct hint h;
    top("Antenna", 1);
    uint32_t t = cur()->mk[0].f;
    struct fcplx g = s11[app_near(t)];
    float s = g_swr(g);
    fq(a, t);
    target("SWR at ", a, 0, 0, A_KEYPAD, K_M1);
    if (app.have) {
        b[0] = app.cal < 0 ? '~' : 0;
        swr_text(b + (app.cal < 0), s);
        big(b, 0, s <= 1.5f ? "Good" : s <= 2 ? "Usable" : s <= 3 ? "Poor" : "High", s <= 2 ? C_OK : s <= 3 ? C_WA : C_NO);
        z_text(z, g_z(g));
        fmt(rl, "%.1f dB", (double)-g_db(g));
        if (ant.best > 2) {
            strcpy(b, "none");
        } else {
            char lo[16];
            mhz(lo, ant.l, ant.l > 100000000 ? 1 : -1);
            mhz(w, ant.r, ant.r > 100000000 ? 1 : -1);
            fmt(b, "%s%s – %s%s", ant.below ? "<" : "", lo, ant.above ? ">" : "", w);
        }
    } else {
        big("––", 0, "", C_M);
        strcpy(z, "–");
        strcpy(rl, "–");
        strcpy(b, "–");
    }
    antenna_hint(&h);
    hint_text(h.head, h.text, levels[h.level]);
    facts((const char *const[3][2]){{"Impedance", z}, {"Return loss", rl}, {"Under 2 : 1", b}});
    antenna_chart();
    bar(6);
    band_buttons();
    bb(1, A_SCAN, 0, 0, "All bands", 0);
    save_compare();
}

/* ---- Full VNA ---- */

static void smith(int x, int w, int trace)
{
    const struct setup *s = cur();
    int h = 264, r = (w < h ? w : h) / 2 - 16, cx = x + w / 2, cy = 118 + h / 2;
    gfx_clip_circle(S(cx), S(cy), S(r));
    gfx_rect(cx - r, cy, 2 * r, 1, C_G, 0, 32);
    static const float k[5] = {.2f, .5f, 1, 2, 5};
    for (int i = 0; i < 5; i++) {
        gfx_circle(S(cx + r * k[i] / (k[i] + 1)), S(cy), S(r / (k[i] + 1)), 10, C_G, false);
        gfx_circle(S(cx + r), S(cy - r / k[i]), S(r / k[i]), 10, C_G, true);
        gfx_circle(S(cx + r), S(cy + r / k[i]), S(r / k[i]), 10, C_G, true);
    }
    gfx_circle(S(cx), S(cy), S(r), 8, C_M, false);
    /* SWR 2 : 1, dashed. */
    float q = S(r) / 3.0f;
    for (int i = 0; i < 20; i++) {
        float a = i * .31416f, e = a + .17f;
        gfx_line(S(cx) + (int)(q * cosf(a)), S(cy) + (int)(q * sinf(a)), S(cx) + (int)(q * cosf(e)), S(cy) + (int)(q * sinf(e)), 16, C_WA);
    }
    gfx_text(&f15, cx, cy + r / 3 + 17, CENTER, C_WA, "2 : 1");
    if (!app.have) return;
    float lim = 1.1f;
    int16_t *p = room(2 * s->n);
    if (!p) return;
    for (int i = 0; !curve_kept && i < s->n; i++) {
        p[2 * i] = (int16_t)(S(cx) + clampf(s11[i].re, -lim, lim) * S(r));
        p[2 * i + 1] = (int16_t)(S(cy) - clampf(s11[i].im, -lim, lim) * S(r));
    }
    gfx_curve(p, s->n, 28, (enum color)(C_T0 + trace), 32);
    for (int i = 0; i < 4; i++) {
        if (!s->mk[i].on) continue;
        struct fcplx g = s11[app_near(s->mk[i].f)];
        int mx = S(cx) + (int)(clampf(g.re, -lim, lim) * S(r)), my = S(cy) - (int)(clampf(g.im, -lim, lim) * S(r));
        bool on = i == s->active;
        char n[2] = {(char)('1' + i), 0};
        gfx_circle(mx, my, S(on ? 7 : 5), 0, on ? C_AC : C_T, false);
        gfx_text(&f15b, mx / SUB + 10, my / SUB - 8, LEFT, C_T, n);
    }
}

static void vna_chart(void)
{
    const struct setup *s = cur();
    int sm = -1, at = s->selected, any = 0;
    uint32_t key = 0;
    for (int i = 0; i < 4; i++) {
        key = key << 8 | (uint32_t)(s->tr[i].on << 7 | s->tr[i].format << 2 | s->tr[i].scale);
        if (!s->tr[i].on) continue;
        any = 1;
        if (s->tr[i].format == F_SMITH) sm = i;
    }
    if (!any) {
        gfx_text(&f20b, 400, 250, CENTER, C_M, "All traces are off. Tap a trace above to turn one on.");
        return;
    }
    if (!s->tr[at].on || s->tr[at].format == F_SMITH) {
        at = -1;
        for (int i = 3; i >= 0; i--)
            if (s->tr[i].on && s->tr[i].format != F_SMITH) at = i;
    }
    curves_for(key, (uint32_t)(at + 1));
    if (at < 0) {
        smith(0, 800, sm);
        return;
    }
    int w = sm >= 0 ? 530 : 800, l = 52, r = w - 12, t = 118 + 26, b = 118 + 242;
    const float *sc = formats[s->tr[at].format].scale[s->tr[at].scale];
    char n[24];
    for (int i = 0; i < 5; i++) {
        int y = b - (b - t) * i / 4;
        float v = sc[0] + (sc[1] - sc[0]) * i / 4;
        gfx_rect(l, y, r - l, 1, C_G, 0, 32);
        gfx_rect(l + (r - l) * i / 4, t, 1, b - t, C_G, 0, 32);
        fmt(n, v == (int)v ? "%.0f" : fabsf(v * 10 - roundf(v * 10)) < .01f ? "%.1f" : "%.2f", (double)v);
        gfx_text(&f15, l - 5, y + 5, RIGHT, (enum color)(C_T0 + at), n);
    }
    ticks(l, r, 118 + 259);
    if (app.have) {
        if (ref_shown() && s->tr[at].format == F_SWR) {
            int16_t *y = room(ref.n);
            for (int i = 0; y && !curve_kept && i < ref.n; i++) y[i] = ypos(g_swr(ref_g(i)), sc[0], sc[1], t, b);
            if (y) gfx_trace(y, ref.n, S(l), S(r), 20, C_M, 32, true);
        }
        for (int k = 0; k < 5; k++) {  /* the selected one last, on top */
            int i = k < 4 ? k : at;
            if ((k < 4 && i == at) || !s->tr[i].on || s->tr[i].format == F_SMITH) continue;
            const float *c = formats[s->tr[i].format].scale[s->tr[i].scale];
            int16_t *y = room(s->n);
            for (int p = 0; y && !curve_kept && p < s->n; p++) y[p] = ypos(value((enum format)s->tr[i].format, p), c[0], c[1], t, b);
            if (y) gfx_trace(y, s->n, S(l), S(r), i == at ? 28 : 18, (enum color)(C_T0 + i), 32, false);
        }
        for (int i = 0; i < 4; i++) {
            if (!s->mk[i].on || s->mk[i].f < s->a || s->mk[i].f > s->b) continue;
            int p = app_near(s->mk[i].f), x = xpos(app_f(p), l, r), y = ypos(value((enum format)s->tr[at].format, p), sc[0], sc[1], t, b) / SUB;
            bool on = i == s->active;
            if (on) gfx_rect(x - 1, t, 2, b - t, C_AC, 0, 28);
            if (y < t + 2) y = t + 2;
            gfx_flag(x, y, on ? C_AC : C_M);
            char d[2] = {(char)('1' + i), 0};
            gfx_text(&f15b, x, y - FLAG_TEXT, CENTER, C_T, d);
        }
    }
    if (sm >= 0) smith(530, 270, sm);
    area(0, 118, 50, 240, A_SCALE, 0, 0);
    plot_area(l, r, t, b);
}

static void v_vna(void)
{
    const struct setup *s = cur();
    bool expert = app.tool == T_ANT;
    char a[40], b[48];
    fmt(a, "%s%s", expert ? "Antenna" : "Full VNA", app.running ? "" : ", held");
    top(a, expert ? 2 : 0);
    uint8_t taken = cal_taken(app.cal);
    for (int i = 0; i < 4; i++) {
        int x = i * 201, w = 197;
        const struct trace_set *t = &s->tr[i];
        int alpha = t->on ? 32 : 16;
        int k = button_count;
        area(x, 62, w, 56, A_CHIP, i, 0);
        gfx_rect(x, 62, w, 56, hot(k) ? C_AC : s->selected == i ? C_P2 : C_P, 6, alpha);
        gfx_rect(x + 2, 114, w - 4, 4, (enum color)(C_T0 + i), 2, alpha);
        bool port2 = t->format == F_S21 || t->format == F_P21 || t->format == F_D21;
        bool raw = port2 ? !(app.cal >= 0 && (taken & (1u << CAL_THRU))) : app.cal < 0;
        if (t->on) strcpy(a, formats[t->format].name);
        else fmt(a, "Trace %d", i + 1);
        int at = x + 8 + gfx_text_alpha(&f18b, x + 8, CARD_NAME, LEFT, hot(k) ? C_ON : (enum color)(C_T0 + i), alpha, a);
        if (t->on && raw) gfx_text(&f15, at + 5, 84, LEFT, hot(k) ? C_ON : C_WA, "raw");
        if (!t->on) {
            strcpy(b, "Off");
        } else if (!app.have) {
            strcpy(b, "…");
        } else {
            int p = app_near(s->mk[s->active].f);
            if (t->format == F_SMITH) z_text(b, g_z(s11[p]));
            else show(b, (enum format)t->format, value((enum format)t->format, p));
        }
        gfx_text_alpha(&f17, x + 8, 104, LEFT, hot(k) ? C_ON : C_T, alpha, b);
    }
    vna_chart();
    gfx_rect(0, 382, 800, 1, C_G, 0, 32);
    const struct marker *m = &s->mk[s->active];
    int x = 10, p = app_near(m->f);
    fmt(a, "Marker %d", s->active + 1);
    x += gfx_text(&f18b, x, 406, LEFT, C_AC, a) + 18;
    fq(a, app_f(p));
    x += gfx_text(&f17, x, 406, LEFT, C_T, a) + 18;
    if (app.have) {
        x += gfx_text(&f17, x, 406, LEFT, C_M, "SWR ");
        swr_text(a, g_swr(s11[p]));
        x += gfx_text(&f17, x, 406, LEFT, C_T, a) + 18;
        x += gfx_text(&f17, x, 406, LEFT, C_M, "Z ");
        z_text(b, g_z(s11[p]));
        x += gfx_text(&f17, x, 406, LEFT, C_T, b) + 18;
        for (int i = 0; i < 4; i++) {
            if (i == s->active || !s->mk[i].on) continue;
            fmt(a, "to marker %d ", i + 1);
            x += gfx_text(&f17, x, 406, LEFT, C_M, a);
            double d = (double)s->mk[i].f - app_f(p);
            char v[24];
            df(v, d);
            fmt(a, "%s%s", d < 0 ? "−" : "+", v);
            gfx_text(&f17, x, 406, LEFT, C_T, a);
            break;
        }
    }
    bar(6);
    if (expert) {
        band_buttons();
    } else {
        char f[24];
        for (int k = 0; k < 2; k++) {
            fs(f, k ? s->b : s->a);
            int i = plate(bar_.x, 420, 130, 60, A_KEYPAD, k ? K_STOP : K_START, B_BAR, C_P);
            centered(&f15, bar_.x + 65, 444, ink(i, C_M), false, k ? "Stop" : "Start");
            centered(&f18, bar_.x + 65, 464, ink(i, C_T), false, f);
            bar_.x += 134;
            bar_.left -= 134;
            bar_.flex--;
        }
        bb(1, A_SHEET, SH_RANGE, 0, "Range", 0);
    }
    bb(1, A_SHEET, SH_MARKERS, 0, "Markers", 0);
    bb(1, A_SAVE, 0, 0, "Save", 0);
    bb(1, A_SHEET, SH_MORE, 0, "More", 0);
}

/* ---- All bands ---- */

static void v_scan(void)
{
    top("All bands", 0);
    for (int i = 0; i < 10; i++) {
        int x = 8 + i * 79, w = 73, k = plate(x, 66, w, 342, A_OPEN_BAND, i, i < app.scan.band ? 0 : B_OFF, C_P);
        gfx_text(&f18, x + w / 2, 91, CENTER, ink(k, C_T), bands[i].name);
        if (i >= app.scan.band) continue;
        float s = app.scan.best[i], part = 1 - (s - 1) / (s + 1);
        enum color c = s <= 2 ? C_OK : s <= 3 ? C_WA : C_NO;
        int h = (int)(276 * clampf(part, .03f, 1));
        char b[12];
        gfx_rect(x + 18, 376 - h, w - 36, h, hot(k) ? C_ON : c, 3, 32);
        swr_text(b, s);
        gfx_text(&f18b, x + w / 2, 396, CENTER, ink(k, c), b);
    }
    bar(4);
    bb(1, A_TOOL, T_ANT, 0, "Back", 0);
    bb(1, A_SCAN, 0, 0, "Scan again", 0);
    bb(2, A_NONE, 0, B_OFF, app.scan.done ? "Best SWR per band. Taller is better. Tap to open." : "Measuring…", 0);
}

/* ---- Cable ---- */

static void cable_chart(void)
{
    const int l = 284 + 46, r = 284 + 500, t = TOP + 14, b = TOP + 322;
    const float mx = app.k.cable_range;
    char n[40];
    for (int i = 0; i < 5; i++) {
        fmt(n, "%d", i * 25);
        strcat(n, "%");
        grid_line(b - (b - t) * i / 4, l, r, n);
        float v = mx * i / 4;
        if (app.k.feet) fmt(n, "%.0f%s", (double)(v * 3.28084f), i == 4 ? " ft" : "");
        else fmt(n, v == (int)v ? "%.0f%s" : "%.1f%s", (double)v, i == 4 ? " m" : "");
        gfx_text(&f15, l + (r - l) * i / 4, b + 20, i ? i == 4 ? RIGHT : CENTER : LEFT, C_M, n);
    }
    curves_for((uint32_t)mx, app.k.coax);
    int np = cable_points(), x1 = S(l) + (int)(cable_x(np - 1) / mx * S(r - l));
    if (ref_shown()) {
        int16_t *y = room(TD);
        if (y && !curve_kept) {
            cable_compare(y);
            for (int i = 0; i < TD; i++) y[i] = ypos(y[i] / 16384.0f, 0, 1, t, b);
        }
        if (y) gfx_trace(y, np, S(l), x1, 24, C_M, 32, true);
    }
    if (app.have) {
        int16_t *y = room(np);
        for (int i = 0; !curve_kept && i < np; i++) y[i] = ypos(cab.td[i] / 16384.0f, 0, 1, t, b);
        gfx_area(y, np, S(l), x1, b, C_T1, 5);
        gfx_trace(y, np, S(l), x1, 32, C_T1, 32, false);
    }
    int cx = l + (int)(app.k.cursor / mx * (r - l));
    gfx_rect(cx - 1, t, 2, b - t, C_AC, 0, 32);
    for (int i = 0; app.have && i < cab.tops; i++) {
        if (cab.top[i].x > mx) continue;
        int x = l + (int)(cab.top[i].x / mx * (r - l)), y = ypos(cab.top[i].m, 0, 1, t, b) / SUB, tx = x < l + 60 ? l + 60 : x > r - 60 ? r - 60 : x;
        bool bad = i == cab.fault;
        char d[16];
        gfx_circle(S(x), S(y), S(7), 24, C_T, false);
        length_text(d, cab.top[i].x);
        fmt(n, "%s %s", bad ? "Fault" : cab.top[i].open ? "Open" : "Short", d);
        gfx_text(&f18b, tx, y - 14 < t + 16 ? t + 16 : y - 14, CENTER, bad ? C_NO : C_T, n);
    }
    plot_area(l, r, t, b);
}

static void v_cable(void)
{
    char vf[16], v[16], l1[16], l2[16], cu[16], cl[32], head[40], text[90];
    bool end = app.have && cab.end >= 0, good = end && cab.fault < 0 && !cab.far;
    top("Cable", 0);
    fmt(vf, "%.2f", (double)cable_vf());
    target("Type ", coaxes[app.k.coax].name, ", VF ", vf, A_SHEET, SH_COAX);
    if (end && !cab.far) fmt(v, app.k.feet ? "%.0f" : "%.1f", (double)(cab.top[cab.end].x * (app.k.feet ? 3.28084f : 1)));
    else strcpy(v, "––");
    big(v, app.k.feet ? "ft" : "m", !end || cab.far ? "" : cab.top[cab.end].open ? "Open" : "Short", C_OK);
    enum color c = C_WA;
    if (!app.have) {
        strcpy(head, "Measuring…");
        text[0] = 0;
        c = C_T;
    } else if (app.cal < 0) {
        strcpy(head, "Not calibrated here");
        strcpy(text, "Calibrate Cable tests first: the distances read long without it.");
    } else if (!end) {
        strcpy(head, "No reflection found");
        strcpy(text, "The cable is terminated, or nothing is connected. Leave the far end open.");
    } else if (cab.far) {
        strcpy(head, "The end is beyond this range");
        strcpy(text, "Choose a longer range below.");
    } else if (cab.fault >= 0) {
        char d[16];
        length_text(d, cab.top[cab.fault].x);
        fmt(head, "Fault at %s", d);
        fmt(text, "About %.0f", (double)(cab.top[cab.fault].m * 100));
        strcat(text, "% reflected before the end. Check for a bad joint or damage.");
        c = C_NO;
    } else {
        strcpy(head, "No faults before the end");
        fmt(text, "Length uses a velocity factor of %.2f.", (double)cable_vf());
        c = C_OK;
    }
    hint_text(head, text, c);
    for (int i = 0; i < 2; i++) {
        float q = app.loss[i ? 11 : 5];
        if (!good) strcpy(i ? l2 : l1, "–");
        else if (q < 0) strcpy(i ? l2 : l1, "…");
        else fmt(i ? l2 : l1, "%.2f dB", (double)q);
    }
    length_text(cu, app.k.cursor);
    fmt(cl, "Cursor %s", cu);
    int at = (int)(app.k.cursor / cable_x(1) + .5f);
    fmt(cu, "%.0f", app.have ? (double)(cab.td[at < TD ? at : TD - 1] / 163.84f) : 0);
    strcat(cu, "% back");
    facts((const char *const[3][2]){{"Loss at 14 MHz", l1}, {"Loss at 146 MHz", l2}, {cl, cu}});
    cable_chart();
    bar(6);
    if (app.k.feet) fmt(v, "%d ft", (int)(app.k.cable_range * 3.28084f / 5 + .5f) * 5);
    else fmt(v, "%d m", app.k.cable_range);
    bb(1, A_CABLE_RANGE, 0, 0, v, "Range");
    bb(1, A_CABLE_UNIT, 0, 0, app.k.feet ? "Feet" : "Metres", 0);
    bb(1, A_LOSS, 0, 0, "Loss table", 0);
    bb(1, A_ZO, 0, 0, "Z0 and VF", 0);
    save_compare();
}

static void empty(const char *s)
{
    const char *cut = s;
    if (gfx_width(&f20b, s) > 720) {
        gfx_para(&f20b, 60, 220, 680, 26, 3, C_M, cut);
        return;
    }
    gfx_text(&f20b, 400, 130, CENTER, C_M, s);
}

static void v_loss(void)
{
    bool good = app.have && cab.end >= 0 && cab.fault < 0 && !cab.far;
    char b[64], d[16];
    float len = good ? cab.top[cab.end].x * (app.k.feet ? 3.28084f : 1) : 1;
    top("Cable loss", 0);
    if (good) {
        for (int h = 0; h < 2; h++) {
            int x = 16 + h * 398, right[3] = {x + 72 + 99, x + 72 + 199, x + 370};
            gfx_text(&f17, x, 87, LEFT, C_M, "Band");
            gfx_text(&f17, right[0], 87, RIGHT, C_M, "This cable");
            fmt(b, "Per 100 %s", app.k.feet ? "ft" : "m");
            gfx_text(&f17, right[1], 87, RIGHT, C_M, b);
            gfx_text(&f17, right[2], 87, RIGHT, C_M, "Power out");
            for (int i = 0; i < 7; i++) {
                int k = h * 7 + i, y = 98 + i * 42;
                gfx_rect(x, y - 1, 370, 1, C_G, 0, 32);
                gfx_text(&f18b, x, y + 27, LEFT, C_T, bands[k].name);
                float q = app.loss[k];
                if (q < 0) {
                    gfx_text(&f18, right[0], y + 27, RIGHT, C_M, "…");
                    continue;
                }
                fmt(b, "%.2f dB", (double)q);
                gfx_text(&f18, right[0], y + 27, RIGHT, C_T, b);
                fmt(b, "%.1f", (double)(q / len * 100));
                gfx_text(&f18, right[1], y + 27, RIGHT, C_T, b);
                fmt(b, "%.0f", (double)(100 * powf(10, -q / 10)));
                strcat(b, "%");
                gfx_text(&f18, right[2], y + 27, RIGHT, C_T, b);
            }
        }
    } else {
        empty("Loss needs an undamaged cable with the far end open or shorted. Go back and check the graph.");
    }
    bar(4);
    bb(1, A_CABLE_BACK, 0, 0, "Back", 0);
    if (good) {
        length_text(d, cab.top[cab.end].x);
        fmt(b, "Measured on %s of cable, far end %s.", d, cab.top[cab.end].open ? "open" : "shorted");
    } else {
        strcpy(b, "No loss reading");
    }
    bb(3, A_NONE, 0, B_OFF, b, 0);
}

static void step_box(int i, int rows, const char *name, const char *sub, const char *state, bool now, bool done)
{
    int y = 66 + i * 65;
    (void)rows;
    gfx_rect(8, y, 254, 60, C_P, 6, 32);
    if (now) gfx_frame(8, y, 254, 60, C_AC, 3, 6);
    gfx_text(now ? &f20b : &f18, 20, sub ? y + 27 : y + 37, LEFT, C_T, name);
    if (sub) gfx_text(&f17, 20, y + 47, LEFT, C_M, sub);
    if (state) gfx_text(&f17, 250, y + 36, RIGHT, done ? C_OK : C_M, state);
}

static void v_zo(void)
{
    char b[110], d[16];
    bool o = app.zo.open_done, s = app.zo.short_done, both = o && s;
    top("Z0 and velocity factor", 0);
    step_box(0, 3, "Far end open", 0, o ? "Done" : "Now", !o, o);
    step_box(1, 3, "Far end shorted", 0, s ? "Done" : o ? "Now" : 0, o && !s, s);
    if (app.zo.length > 0) length_text(d, app.zo.length);
    step_box(2, 3, "Real length", 0, app.zo.length > 0 ? d : "optional", both && app.zo.length <= 0, false);
    float vf = app.zo.x > 0 ? app.zo.length / app.zo.x : 0;
    if (both) {
        fmt(b, "Z0 is %.1f Ω", (double)app_zo_z0());
        gfx_text(&f34b, 288, 102, LEFT, C_OK, b);
        if (app.zo.length > 0) fmt(b, "Velocity factor is %.3f, from a real length of %s.", (double)vf, d);
        else strcpy(b, "Measure the cable with a tape and enter its length to get the velocity factor too.");
    } else {
        gfx_text(&f34b, 288, 102, LEFT, C_T, app.zo.wait ? "Measuring…" : app.zo.error ? "Check the far end" : o ? "Now short the far end" : "Leave the far end open");
        strcpy(b, app.zo.error ? app.zo.error : o ? "Join the centre to the shield at the far end, then measure."
                                                  : "Connect the cable to Port 1 with nothing on the other end.");
    }
    gfx_para(&f20b, 288, 134, 490, 25, 4, app.zo.error && !both ? C_WA : C_M, b);
    bar(4);
    bb(1, A_CABLE_BACK, 0, 0, "Back", 0);
    bb(1, A_ZO_RESET, 0, 0, "Start again", 0);
    if (!both) {
        bb(2, A_ZO_MEASURE, 0, B_HI | (app.zo.wait ? B_OFF : 0), app.zo.wait ? "Measuring…" : "Measure", 0);
    } else {
        bb(app.zo.length > 0 ? 1 : 2, A_KEYPAD, K_LENGTH, app.zo.length > 0 ? 0 : B_HI, "Enter real length", 0);
        if (app.zo.length > 0) bb(1, A_ZO_USE, 0, B_HI, "Use this VF", 0);
    }
}

/* ---- Filter / Amp ---- */

static void filter_chart(bool limits)
{
    const int l = 284 + 46, r = 284 + 500, t = TOP + 14, b = TOP + 322;
    const struct setup *s = cur();
    bool up = app.have && fil.peak > 1;
    float lo = up ? -30 : -80, hi = up ? 30 : 5;
    char n[16];
    for (int i = 0; i < 5; i++) {
        float v = up ? -30 + 15 * i : -80 + 20 * i;
        fmt(n, "%.0f", (double)v);
        grid_line(ypos(v, lo, hi, t, b) / SUB, l, r, n);
    }
    if (limits) {
        enum color c = fil.ok ? C_OK : C_NO;
        int yl = ypos(-app.k.loss_half_db / 2.0f, lo, hi, t, b) / SUB, yr = ypos(-(float)app.k.rejection, lo, hi, t, b) / SUB, x[4];
        uint32_t f[4] = {app.k.pass_a, app.k.pass_b, (uint32_t)(app.k.pass_a * .8), app.k.pass_b > ENGINE_MAX_HZ / 5 * 4 ? ENGINE_MAX_HZ : (uint32_t)(app.k.pass_b * 1.25)};
        for (int i = 0; i < 4; i++) {
            x[i] = xpos(f[i], l, r);
            x[i] = x[i] < l ? l : x[i] > r ? r : x[i];
        }
        gfx_rect(x[0], yl, x[1] - x[0], b - yl, c, 0, 7);
        gfx_rect(l, t, x[2] - l, yr - t, c, 0, 7);
        gfx_rect(x[3], t, r - x[3], yr - t, c, 0, 7);
        gfx_rect(x[0], yl - 1, x[1] - x[0], 3, c, 0, 32);
        gfx_rect(l, yr - 1, x[2] - l, 3, c, 0, 32);
        gfx_rect(x[3], yr - 1, r - x[3], 3, c, 0, 32);
    }
    curves_for(up, (uint32_t)app.k.pad << 1 | zero_on());
    if (app.have) {
        int16_t *g = room(s->n), *q = ref_shown() ? room(ref.n) : 0, *y = room(s->n);
        for (int i = 0; !curve_kept && i < s->n; i++) {
            g[i] = ypos(g_db(s11[i]), lo, hi, t, b);
            y[i] = ypos(filter_y(i), lo, hi, t, b);
        }
        for (int i = 0; q && !curve_kept && i < ref.n; i++) q[i] = ypos(ref.t[i][0] / 100.0f + app.k.pad, lo, hi, t, b);
        gfx_trace(g, s->n, S(l), S(r), 16, C_T0, 24, false);
        if (q) gfx_trace(q, ref.n, S(l), S(r), 24, C_M, 32, true);
        gfx_trace(y, s->n, S(l), S(r), 32, C_T3, 32, false);
    }
    gfx_rect(xpos(s->mk[0].f, l, r) - 1, t, 2, b - t, C_AC, 0, 32);
    for (int i = 0; app.have && fil.kind != K_NONE && fil.kind != K_OVER && i < 2; i++) {
        if (i ? fil.re : fil.le) continue;
        int x = S(xpos(i ? fil.fh : fil.fl, l, r)), y = ypos(fil.peak - 3, lo, hi, t, b);
        gfx_circle(x, y, S(6), 0, C_B, false);
        gfx_circle(x, y, S(6), 24, C_T, false);
    }
    gfx_text(&f15b, r - 4, b - 26, RIGHT, C_T3, "S21 through");
    gfx_text(&f15b, r - 4, b - 8, RIGHT, C_T0, "S11 reflected");
    ticks(l, r, b + 20);
    plot_area(l, r, t, b);
}

static void range_button(void)
{
    char a[16], b[16], c[40];
    mhz(a, cur()->a, 1);
    mhz(b, cur()->b, 1);
    fmt(c, "%s–%s", a, b);
    bb(1, A_SHEET, SH_RANGE, 0, "Range", c);
}

static void v_filter(void)
{
    char a[24], f[24], v[16], pts[48], bw[24], rr[32], head[48], text[80];
    bool port2 = app.have, broken = !port2 || fil.kind == K_OVER || fil.kind == K_NONE, loss = fil.peak <= 1;
    bool limits = port2 && app.k.limits_on && (fil.kind == K_LOW || fil.kind == K_HIGH || fil.kind == K_BAND || fil.kind == K_FLAT);
    enum color c = C_T;
    top("Filter / Amp", 0);
    fq(f, cur()->mk[0].f);
    if (port2) fmt(a, "%.1f dB", (double)filter_y(app_near(cur()->mk[0].f)));
    else strcpy(a, "–");
    target(0, a, " at ", f, A_KEYPAD, K_M1);
    if (broken) strcpy(v, "––");
    else fmt(v, "%.1f", (double)fabsf(fil.peak));
    big(v, "dB", broken ? "" : loss ? "loss" : "gain", C_OK);
    text[0] = 0;
    if (!port2) {
        strcpy(head, "Measuring…");
    } else if (fil.kind == K_OVER) {
        strcpy(head, "Receiver overloaded");
        strcpy(text, "Fit an attenuator after the amplifier, then set Pad below.");
        c = C_NO;
    } else if (fil.kind == K_NONE) {
        strcpy(head, "No signal reaches Port 2");
        strcpy(text, "Connect the part between Port 1 and Port 2.");
        c = C_NO;
    } else if (app.cal < 0 || !(cal_taken(app.cal) & (1u << CAL_THRU))) {
        strcpy(head, "S21 is not calibrated here");
        strcpy(text, "Good to about 2 dB. Add the S21 steps in Calibrate, or zero on a through cable.");
        c = C_WA;
        if (zero_on()) {
            strcpy(head, "Measured against the through");
            strcpy(text, "Zeroed on your cable for this range.");
            c = C_OK;
        }
    } else if (fil.kind == K_AMP) {
        fmt(head, "Varies by %.1f dB across the range", (double)(fil.peak - fil.lowest));
        if (app.k.pad) fmt(text, "The %d dB pad is already allowed for.", app.k.pad);
        c = C_OK;
    } else if (fil.kind == K_FLAT) {
        strcpy(head, "Flat across the range");
        strcpy(text, "Looks like a through cable or attenuator.");
    } else if (!limits) {
        strcpy(head, "Limits are off");
        strcpy(text, "Tap Limits to set a pass or fail test.");
    } else if (fil.ok) {
        strcpy(head, "Passes the limits");
        strcpy(text, "Loss and rejection are inside your limits.");
        c = C_OK;
    } else {
        strcpy(head, "Fails the limits");
        c = C_NO;
        if (!fil.has_pass) strcpy(text, "The limit band is outside this sweep.");
        else if (fil.worst < -app.k.loss_half_db / 2.0f) fmt(text, "Loses %.1f dB inside the pass band.", (double)-fil.worst);
        else fmt(text, "Only %.0f dB rejection outside it.", (double)fil.rejection);
    }
    if (limits && fil.kind == K_FLAT) limits = false;
    hint_text(head, text, c);
    if (broken || (fil.le && fil.re)) {
        strcpy(pts, "–");
    } else {
        char x[16], y[16];
        if (fil.le) strcpy(x, "off screen");
        else mhz(x, fil.fl, -1);
        if (fil.re) strcpy(y, "off screen");
        else mhz(y, fil.fh, -1);
        fmt(pts, "%s – %s", x, y);
    }
    if (broken || fil.le || fil.re) strcpy(bw, "–");
    else df(bw, (double)fil.fh - fil.fl);
    if (broken || fil.kind == K_AMP || !fil.has_pass) strcpy(rr, "–");
    else if (!fil.has_stop) fmt(rr, "%.1f / – dB", (double)fil.ripple);
    else fmt(rr, "%.1f / %.0f dB", (double)fil.ripple, (double)fil.rejection);
    facts((const char *const[3][2]){{"−3 dB points", pts}, {"Bandwidth", bw}, {"Ripple / rejection", rr}});
    filter_chart(limits);
    bar(6);
    range_button();
    bb(1, A_SHEET, SH_LIMITS, 0, "Limits", !app.k.limits_on ? "Off" : limits ? "On" : "Not used");
    fmt(a, "%d dB", app.k.pad);
    bb(1, A_PAD, 0, 0, "Pad", app.k.pad ? a : "None");
    bb(1, A_ZERO, 0, 0, "Through", zero_on() ? "Zeroed" : "Set zero");
    save_compare();
}

/* ---- Component ---- */

static int16_t part_pos(float v, float hi, int t, int b)
{
    if (app.k.part_view == 0) return ypos(log10f(clampf(v, 1, 1e4f)), 0, 4, t, b);
    if (!(v == v) || (app.k.part_view == 1 && v > hi * 1.02f)) return GAP;
    return ypos(v, 0, hi, t, b);
}

static struct fcplx ref_part(int i)
{
    if (!app.k.fixture) return g_z(ref_g(i));
    struct fcplx t = ref_t(i);
    float d = t.re * t.re + t.im * t.im + 1e-18f;
    return (struct fcplx){100 * (t.re / d - 1), -100 * t.im / d};
}

static void part_chart(void)
{
    const int l = 284 + 64, r = 284 + 500, t = TOP + 14, b = TOP + 322;
    const struct setup *s = cur();
    int at = app_near(s->mk[0].f);
    float here = app.have ? part_y(at, part_z(at)) : 1, hi = 1e4f;
    char n[16];
    if (app.k.part_view == 0) {
        static const char *const names[5] = {"1 Ω", "10 Ω", "100 Ω", "1 kΩ", "10 kΩ"};
        for (int i = 0; i < 5; i++) grid_line(b - (b - t) * i / 4, l, r, names[i]);
    } else {
        if (app.k.part_view == 1) {
            /* Round the top to two figures, so the scale holds still from sweep to sweep. */
            hi = (here == here && here > 0 ? here : 1e-9f) * 2.5f;
            float p = powf(10, floorf(log10f(hi)) - 1);
            hi = ceilf(hi / p / 4) * p * 4;
        } else {
            hi = ceilf((here == here ? here : 10) * 2 / 20) * 20;
            if (hi < 10) hi = 10;
        }
        for (int i = 0; i < 5; i++) {
            if (!i) strcpy(n, "0");
            else if (app.k.part_view == 1) eng(n, hi * i / 4, prt.kind == 'C' ? 'F' : 'H');
            else fmt(n, "%.0f", (double)(hi * i / 4));
            grid_line(b - (b - t) * i / 4, l, r, n);
        }
    }
    if (app.have && prt.resonance) {
        int x = xpos(prt.resonance, l, r);
        gfx_dash_v(x - 1, t, b - t, C_WA, 2, 7, 5);
        gfx_text(&f15, x + (x > r - 120 ? -6 : 6), b - 10, x > r - 120 ? RIGHT : LEFT, C_WA, "self-resonance");
    }
    uint32_t h;
    memcpy(&h, &hi, 4);
    curves_for((uint32_t)app.k.part_view << 8 | (uint8_t)prt.kind, h);
    if (app.have) {
        if (ref_shown()) {
            int16_t *q = room(ref.n);
            for (int i = 0; !curve_kept && i < ref.n; i++) q[i] = part_pos(part_y(i * (s->n - 1) / (ref.n - 1), ref_part(i)), hi, t, b);
            gfx_trace(q, ref.n, S(l), S(r), 24, C_M, 32, true);
        }
        int16_t *y = room(s->n);
        for (int i = 0; !curve_kept && i < s->n; i++) y[i] = part_pos(part_y(i, part_z(i)), hi, t, b);
        gfx_trace(y, s->n, S(l), S(r), 32, C_T0, 32, false);
    }
    int x = xpos(s->mk[0].f, l, r);
    gfx_rect(x - 1, t, 2, b - t, C_AC, 0, 32);
    if (app.have && here == here) gfx_circle(S(x), part_pos(here, hi, t, b), S(7), 0, C_AC, false);
    ticks(l, r, b + 20);
    plot_area(l, r, t, b);
}

static void v_part(void)
{
    char f[24], z[40], q[16], rs[24], head[48], text[80], a[16], b[16];
    top("Component", 0);
    fq(f, cur()->mk[0].f);
    target("Test at ", f, 0, 0, A_KEYPAD, K_M1);
    bool none = !app.have || !prt.kind;
    int x = 12 + gfx_text(&f66b, 12, 188, LEFT, C_T, none ? "––" : prt.text) + 6;
    if (!none) {
        x += gfx_text(&f34b, x, 188, LEFT, C_T, prt.unit) + 9;
        gfx_text(&f24b, x, 188, LEFT, C_T, prt.kind == 'L' ? "Inductor" : prt.kind == 'C' ? "Capacitor" : "Resistive");
    }
    enum color c = C_T;
    text[0] = 0;
    bool high = app.have && hypotf(prt.r, prt.x) > 1e3f && !app.k.fixture;
    if (!app.have) {
        strcpy(head, "Measuring…");
    } else if (!prt.kind) {
        strcpy(head, "Nothing fitted?");
        strcpy(text, app.k.fixture ? "Connect a part between the ports." : "Connect a part to Port 1.");
        c = C_WA;
    } else if (app.cal < 0) {
        strcpy(head, "Not calibrated here");
        strcpy(text, "Treat these numbers as approximate.");
        c = C_WA;
    } else if ((app.k.fixture && prt.peak > 1500) || (prt.k1 && prt.peak > 1500 && prt.q < 30)) {
        mhz(a, prt.peak_f, 1);
        fmt(head, "Peak %.1f kΩ at %s MHz", (double)(prt.peak / 1e3f), a);
        mhz(a, prt.k1, 1);
        mhz(b, prt.k2, 1);
        fmt(text, "Over 1 kΩ from %s to %s MHz.", a, b);
        c = C_OK;
    } else if (prt.resonance) {
        mhz(a, prt.resonance, 1);
        fmt(head, "Self-resonant near %s MHz", a);
        bool well = prt.f < prt.resonance * .3f;
        strcpy(text, well ? "The test frequency is well below it." : prt.f < prt.resonance ? "Getting close: the value reads off."
                                                                                           : "Above it the part behaves the opposite way.");
        c = well ? C_OK : C_WA;
    } else {
        strcpy(head, "No self-resonance in this range");
    }
    if (high) strcpy(text, "High impedance: the series fixture reads better.");
    hint_text(head, text, c);
    strcpy(z, "–");
    strcpy(q, "–");
    strcpy(rs, "–");
    if (!none) {
        z_text(z, (struct fcplx){prt.r, prt.x});
        if (prt.kind != 'R') {
            if (prt.q > 300) strcpy(q, ">300");
            else fmt(q, prt.q < 10 ? "%.1f" : "%.0f", (double)prt.q);
        }
        if (prt.r < 1e3f) fmt(rs, prt.r < 10 ? "%.2f Ω" : "%.1f Ω", (double)prt.r);
        else fmt(rs, "%.2f kΩ", (double)(prt.r / 1e3f));
    }
    facts((const char *const[3][2]){{"Impedance", z}, {"Q", q}, {"Series resistance", rs}});
    part_chart();
    static const char *const views[] = {"|Z|", "L or C", "Q"};
    bar(5);
    range_button();
    bb(1, A_FIXTURE, 0, 0, "Fixture", app.k.fixture ? "Series, 1 to 2" : "On Port 1");
    bb(1, A_PART_VIEW, 0, 0, "Graph", views[app.k.part_view]);
    save_compare();
}

/* ---- Home ---- */

/* An outline in the mockup's drawing language: moves, lines and cubic curves, flattened. */
static void picture(int ox, int oy, enum color c, const int16_t *p, int n)
{
    int16_t *q = room(2 * (n * 8 + 8));
    if (!q) return;
    int k = 0;
    int16_t x = p[0], y = p[1];
    q[k++] = (int16_t)S(ox + x);
    q[k++] = (int16_t)S(oy + y);
    for (int i = 2; i + 5 < n + 2; i += 6) {
        for (int s = 1; s <= 10; s++) {
            float t = s / 10.0f, u = 1 - t, a = u * u * u, b = 3 * u * u * t, d = 3 * u * t * t, e = t * t * t;
            q[k++] = (int16_t)(SUB * ((float)ox + a * x + b * p[i] + d * p[i + 2] + e * p[i + 4]));
            q[k++] = (int16_t)(SUB * ((float)oy + a * y + b * p[i + 1] + d * p[i + 3] + e * p[i + 5]));
        }
        x = p[i + 4];
        y = p[i + 5];
    }
    gfx_curve(q, k / 2, 32, c, 32);
}
#define PICTURE(ox, oy, c, ...) do { static const int16_t p_[] = {__VA_ARGS__}; picture(ox, oy, c, p_, (int)(sizeof p_ / 2)); } while (0)

static int tile(int x, int y, int w, int h, enum action a, int arg, const struct font *f, const char *name, const char *text)
{
    int i = plate(x, y, w, h, a, arg, 0, C_P);
    gfx_text(f, x + 14, y + h - (f == &f34b ? 38 : 36), LEFT, ink(i, C_T), name);
    gfx_text(&f17, x + 14, y + h - 15, LEFT, ink(i, C_M), text);
    return i;
}

static void v_home(void)
{
    char b[48];
    top("Home", 0);
    work_taken();   /* the pictures take the curves' room */
    curve_used = 0;
    int i;
    fmt(b, "SWR and trim advice · %s", bands[app.k.band].name);
    i = tile(8, 66, 388, 196, A_TOOL, T_ANT, &f34b, "Antenna", b);
    PICTURE(20, 76, ink(i, C_T1), 2, 14, 110, 16, 140, 98, 175, 98, 210, 98, 240, 16, 348, 14);
    gfx_dash_h(22, 131, 346, ink(i, C_WA), 2, 7, 7);
    i = tile(404, 66, 388, 196, A_TOOL, T_VNA, &f34b, "Full VNA", "Your own range, traces and markers");
    PICTURE(416, 76, ink(i, C_T0), 2, 20, 60, 20, 70, 90, 110, 90, 150, 90, 160, 24, 205, 24);
    PICTURE(416, 76, ink(i, C_T3), 2, 100, 60, 98, 70, 34, 110, 34, 150, 34, 160, 98, 205, 100);
    gfx_circle(S(706), S(130), S(50), 16, ink(i, C_M), false);
    gfx_circle(S(731), S(130), S(25), 16, ink(i, C_M), false);
    PICTURE(416, 76, ink(i, C_T2), 262, 78, 250, 40, 300, 30, 304, 58, 308, 86, 284, 84, 280, 60);
    i = tile(8, 270, 256, 138, A_TOOL, T_CABLE, &f24b, "Cable", "Length, faults, loss");
    gfx_line(S(136), S(311), S(204), S(311), 32, ink(i, C_M));
    gfx_line(S(204), S(294), S(204), S(328), 32, ink(i, C_M));
    gfx_line(S(204), S(328), S(230), S(328), 32, ink(i, C_M));
    gfx_line(S(230), S(328), S(230), S(294), 32, ink(i, C_M));
    gfx_line(S(230), S(294), S(204), S(294), 32, ink(i, C_M));
    gfx_line(S(230), S(311), S(250), S(311), 32, ink(i, C_AC));
    i = tile(272, 270, 256, 138, A_TOOL, T_FILTER, &f24b, "Filter / Amp", MODEL_S21 ? "Loss, gain, bandwidth" : "Needs Port 2: not here yet");
    PICTURE(398, 280, ink(i, C_T3), 2, 56, 30, 54, 32, 10, 46, 10, 56, 10, 66, 10, 76, 10, 90, 10, 92, 54, 118, 56);
    i = tile(536, 270, 256, 138, A_TOOL, T_PART, &f24b, "Component", "L, C, R and Q");
    PICTURE(662, 280, ink(i, C_T0), 2, 34, 8, 34, 14, 34, 20, 34, 20, 18, 40, 18, 40, 34, 40, 18, 60, 18, 60, 34, 60, 18, 80, 18, 80, 34, 80, 18,
            100, 18, 100, 34, 106, 34, 112, 34, 118, 34);
    bar(3);
    bb(1, A_CAL, 0, 0, "Calibrate", 0);
    bb(1, A_SAVED, 0, 0, "Saved sweeps", 0);
    bb(1, A_SHEET, SH_DISPLAY, 0, "Display", 0);
}

/* ---- Saved sweeps ---- */

static void v_saved(void)
{
    static struct saved list[5];
    static int n, all = -1;
    static uint32_t seen;
    char b[80], x[24], y[24];
    top("Saved sweeps", 0);
    /* The drive is read when the screen opens and after something changed on it. */
    if (seen != app.data_gen || all < 0 || app.toast) {
        n = saved_list(list, 5);
        all = saved_count();
        seen = app.data_gen;
    }
    for (int i = 0; i < n; i++) {
        int yy = 66 + i * 66, k = plate(8, yy, 784, 60, A_LOAD, list[i].number, 0, C_P);
        fmt(b, "%s %d", list[i].title, list[i].number);
        gfx_text(&f18, 22, yy + 26, LEFT, ink(k, C_T), b);
        if (list[i].tool == T_CABLE) {
            length_text(x, list[i].range);
            fmt(b, "0 to %s, %s", x, coaxes[list[i].coax].name);
        } else {
            fs(x, list[i].a);
            fs(y, list[i].b);
            fmt(b, "%s to %s, %d points", x, y, list[i].n);
        }
        gfx_text(&f17, 22, yy + 47, LEFT, ink(k, C_M), b);
        gfx_text(&f17, 778, yy + 36, RIGHT, ink(k, C_M), list[i].result);
    }
#ifdef BOARD_F_V2
    if (!n) empty("No saved sweeps yet. Tap Save in any tool.");
#else
    if (!n) empty("Saving is not on this model yet.");
#endif
    bar(n ? 4 : 1);
    bb(1, A_HOME, 0, 0, "Back", 0);
    if (n) {
        bb(1, A_DELETE_ALL, 0, 0, "Delete all", 0);
        if (all > n) fmt(b, "The newest %d of %d. All are files on the drive.", n, all);
        else strcpy(b, "Files on the drive, for any VNA program.");
        bb(2, A_NONE, 0, B_OFF, b, 0);
    }
}

/* ---- Calibrate ---- */

static void plug(int x, int y, const char *label, const char *cap)
{
    gfx_rect(x, y + 46, 74, 60, C_P2, 6, 32);
    gfx_rect(x + 74, y + 54, 34, 44, C_WA, 0, 32);
    gfx_text(&f18b, x + 37, y + 134, CENTER, C_T, label);
    if (!cap) return;
    gfx_rect(x + 112, y + 48, 66, 56, C_AC, 5, 32);
    gfx_text(&f18b, x + 145, y + 82, CENTER, C_ON, cap);
}

static void v_calibrate(void)
{
    static const char *const parts[] = {"Open", "Short", "Load", "Through", "Isolation"};
    static const char *const what[] = {"an open", "a short", "a 50 Ω load", "a through cable", "separate ports"};
    static const char *const task[][2] = {
        {"Fit the open on Port 1", "Finger-tight is enough. Leave Port 2 empty."},
        {"Swap to the short on Port 1", "It usually has a centre pin and a solid back."},
        {"Swap to the 50 Ω load on Port 1", "Use the best load you have. It sets the accuracy."},
        {"Join Port 1 to Port 2", "Use the same cables you will measure with."},
        {"Fit the 50 Ω load on Port 1", "Take the through cable off and leave Port 2 empty. Or skip this: it only helps with very weak signals."},
    };
    char b[120], x[24], y[24];
    if (!app.c.active) {
        top("Calibrate", 0);
        for (int r = 0; r < CAL_RANGES; r++) {
            struct cal_range c = cal_range(r);
            uint8_t have = cal_taken(r);
            bool here = r == CAL_THIS;
            int px = 8 + (r & 1) * 395, py = 66 + (r >> 1) * 82, k = plate(px, py, 389, 76, A_CAL_START, r, 0, C_P);
            fs(x, here ? cur()->a : c.start);
            fs(y, here ? cur()->b : c.stop);
            gfx_text(&f20b, px + 14, py + 34, LEFT, ink(k, C_T), here ? "Just the current sweep" : c.name);
            fmt(b, "%s to %s", x, y);
            gfx_text(&f17, px + 14, py + 58, LEFT, ink(k, C_M), b);
            if (here && (c.start != cur()->a || c.stop != cur()->b)) continue;
            gfx_text(&f17, px + 375, py + 44, RIGHT, ink(k, have ? C_OK : C_M), have ? have & (1u << CAL_THRU) ? "Ports 1, 2" : "Port 1" : "Not done");
        }
        int all = plate(8, 312, 784, 76, A_CAL_START, CAL_RANGES, 0, C_P);
        gfx_text(&f20b, 22, 346, LEFT, ink(all, C_T), "All ranges");
        gfx_text(&f17, 22, 370, LEFT, ink(all, C_M), "The five fixed ranges with each part fitted once, so fewer swaps");
        bar(4);
        bb(1, A_BACK, 0, 0, "Back", 0);
        bb(3, A_NONE, 0, B_OFF, "Choose a range. The right one is picked automatically later.", 0);
        return;
    }
    const char *name = app.c.all ? "All ranges" : app.c.range == CAL_THIS ? "This sweep" : cal_range(app.c.range).name;
    int st = app.c.step;
    uint8_t taken = app.c.done ? cal_taken(app.c.range) : cal_new_taken();
    fmt(b, "Calibrate: %s", name);
    top(b, 0);
    for (int i = 0; i < (MODEL_S21 ? 5 : 3); i++) {
        bool now = i == st && !app.c.done, done = (taken & (1u << i)) && !now;
        step_box(i, 5, parts[i], i > 2 ? "for S21, optional" : 0, done ? "Done" : now ? "Now" : 0, now, done);
    }
    bar(4);
    if (app.c.done) {
        gfx_text(&f34b, 288, 102, LEFT, C_OK, "Calibration saved");
        fs(x, app.c.a);
        fs(y, app.c.b);
        fmt(b, "%s is ready for %s. Any sweep inside %s to %s will use it.", name, taken & (1u << CAL_THRU) ? "both ports" : "Port 1 (S11)", x, y);
        if (app.c.all) {
            strcpy(b, "Every range is ready. The right one is picked automatically for each sweep.");
            for (int r = 0; r < CAL_THIS; r++)
                if (app.c.missing & (1u << r)) {
                    fmt(b, "%s could not be solved: do it again on its own. The other ranges are ready.", cal_range(r).name);
                    break;
                }
        }
        gfx_para(&f20b, 288, 134, 490, 25, 4, C_M, b);
        bb(4, A_CAL_DONE, 0, B_HI, "Done", 0);
        return;
    }
    if (app.c.ask) {
        gfx_text(&f34b, 288, 102, LEFT, C_T, "Port 1 is done");
        gfx_para(&f20b, 288, 134, 490, 25, 4, C_M,
                 "That is enough for antennas. Add a through and isolation step if you also measure filters, amplifiers or cables with S21.");
        bb(2, A_CAL_FINISH, 0, B_HI, "Finish", 0);
        bb(2, A_CAL_MORE, 0, 0, "Add S21 steps", 0);
        return;
    }
    if (app.c.error) strcpy(b, app.c.error);
    else if (app.c.warn) fmt(b, st == CAL_ISOLN ? "Signal still reaches Port 2. Take the through cable off and measure again." : "That does not read like %s. Fit the right part and measure again.", what[st]);
    else if (st == 0 && app.c.replaces && !app.c.busy)
        strcpy(b, "This replaces your earlier calibrations as it goes. If you cancel partway, some will need doing again.");
    else strcpy(b, task[st][1]);
    bool bad = app.c.warn || app.c.error;
    gfx_text(&f34b, 288, 102, LEFT, C_T, bad ? "Check the part" : task[st][0]);
    gfx_para(&f20b, 288, 134, 490, 25, 3, bad ? C_WA : C_M, b);
    int ax = 288, ay = 200;
    if (st < 3) {
        plug(ax + 60, ay, "Port 1", st == 0 ? "Open" : st == 1 ? "Short" : "50 Ω");
    } else if (st == 3) {
        plug(ax + 10, ay, "Port 1", 0);
        work_taken();
        curve_used = 0;
        static const int16_t p[] = {118, 76, 190, 76, 190, 20, 245, 20, 300, 20, 300, 76, 372, 76};
        int16_t *q = room(2 * 21);
        for (int s = 0; s <= 20; s++) {
            const int16_t *e = s <= 10 ? p : p + 6;
            float t = s <= 10 ? s / 10.0f : (s - 10) / 10.0f, u = 1 - t, k[4] = {u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t}, cx = 0, cy = 0;
            for (int j = 0; j < 4; j++) {
                cx += k[j] * e[2 * j];
                cy += k[j] * e[2 * j + 1];
            }
            q[2 * s] = (int16_t)(SUB * ((float)ax + cx));
            q[2 * s + 1] = (int16_t)(SUB * ((float)ay + cy));
        }
        gfx_curve(q, 21, 96, C_AC, 32);
        gfx_rect(ax + 372, ay + 54, 34, 44, C_WA, 0, 32);
        gfx_rect(ax + 406, ay + 46, 74, 60, C_P2, 6, 32);
        gfx_text(&f18b, ax + 443, ay + 134, CENTER, C_T, "Port 2");
    } else {
        plug(ax + 10, ay, "Port 1", "50 Ω");
        plug(ax + 250, ay, "Port 2, empty", 0);
    }
    if (app.c.busy) {
        gfx_rect(288, 390, 494, 12, C_P2, 6, 32);
        if (app.c.all) {
            fmt(b, "%s, %d of %d", cal_range(app.c.range).name, app.c.range + 1, app_cal_ranges());
            gfx_text(&f17, 288, 380, LEFT, C_M, b);
        }
        int w = 494 * cal_part() / 100;
        if (w > 12) gfx_rect(288, 390, w, 12, C_AC, 6, 32);
    }
    bool redo = st > 0 && st != 3;
    bool skip = st == CAL_ISOLN;
    bar(3 + redo + app.c.warn + skip);
    bb(1, A_CAL_CANCEL, 0, 0, "Cancel", 0);
    if (redo) bb(1, A_CAL_REDO, 0, 0, "Redo last", 0);
    if (app.c.warn) bb(1, A_CAL_USE, 0, 0, "Use it anyway", 0);
    if (skip) bb(1, A_CAL_SKIP, 0, app.c.busy ? B_OFF : 0, "Skip", 0);
    bb(2, A_CAL_MEASURE, 0, B_HI | (app.c.busy ? B_OFF : 0), app.c.busy ? "Measuring…" : app.c.warn ? "Measure again" : "Measure", 0);
}

/* ---- Hardware, touch set-up ---- */

static void v_hardware(void)
{
    char b[64], h[12];
    uint32_t id = engine_mcu_idcode(), lcd = engine_lcd_id();
    uint16_t rx, ry;
    uint8_t keys = engine_buttons();
    int y = 66;
    top("Hardware", 0);
#define ROW(label, color) do { gfx_rect(8, y + 33, 784, 1, C_G, 0, 32); gfx_text(&f18, 16, y + 23, LEFT, C_M, label); \
                               gfx_text(&f18b, 240, y + 23, LEFT, color, b); y += 34; } while (0)
    strcpy(b, FW_NAME " " FW_VERSION ", " __DATE__);
    ROW("Firmware", C_T);
    extern size_t fmt_hex(char *buf, uint32_t v, int digits);
    h[fmt_hex(h, id, 8)] = 0;
    fmt(b, "%s, ID %s, %u KB flash", (id & 0xFFFFF000) == 0x70050000 ? "Artery AT32F403A" : (id & 0xFFF) == 0x414 ? "STM32F103 family" :
#ifdef BOARD_H4
        (id & 0xFFF) == 0x422 ? "STM32F303" :
#endif
        "Unknown",
        h, (unsigned)engine_flash_size_kb());
    ROW("Processor", C_T);
    h[fmt_hex(h, lcd, 6)] = 0;
    if (lcd) fmt(b, "ID %s, %d × %d", h, SCREEN_W, SCREEN_H);
    else fmt(b, "%d × %d", SCREEN_W, SCREEN_H);
    for (char *p = b; *p; p++)  /* the font has no multiplication sign */
        if ((uint8_t)p[0] == 0xC3 && (uint8_t)p[1] == 0x97) {
            *p = 'x';
            memmove(p + 1, p + 2, strlen(p + 2) + 1);
        }
    ROW("Screen", C_T);
    bool low = engine_si5351_ok();
    strcpy(b, low ? engine_chips() : "NO ANSWER (Si5351)");
    ROW("Signal chips", low ? C_OK : C_NO);
    bool xtal = engine_crystal_ok();
    strcpy(b, xtal ? MODEL_CRYSTAL ", running" : "NOT RUNNING: slow, no USB");
    ROW("Crystal", xtal ? C_OK : C_NO);
#ifdef BOARD_H4
    fmt(b, "Set for %s", generator_names[app.k.generator]);
    ROW("Signal chip kind", C_T);
#elif MODEL_DRIVE
    uint16_t drive = engine_drive_id();
    h[fmt_hex(h, drive, 4)] = 0;
    fmt(b, "%s, ID %s, saved sweeps: %d", drive == DRIVE_KNOWN_ID ? "2 MB" : "Unknown", h, saved_count());
    ROW("Drive", drive == DRIVE_KNOWN_ID ? C_T : C_WA);
#endif
#if MODEL_BATTERY
    int mv = (int)engine_battery_mv();
    fmt(b, "%.2f V", mv / 1000.0);
    ROW("Battery", C_T);
#endif
    if (!MODEL_MIDDLE_KEY) fmt(b, "%s %s", keys & ENGINE_KEY_LEFT ? "Left" : "–", keys & ENGINE_KEY_RIGHT ? "Right" : "–");
    else fmt(b, "%s %s %s", keys & ENGINE_KEY_LEFT ? "Left" : "–", keys & ENGINE_KEY_MIDDLE ? "Middle" : "–", keys & ENGINE_KEY_RIGHT ? "Right" : "–");
    ROW("Keys held", C_T);
    if (engine_touch(&rx, &ry)) fmt(b, "%d, %d", rx, ry);
    else strcpy(b, app.k.touch_ok ? "Set up" : "Not set up yet");
    ROW("Touch panel", app.k.touch_ok ? C_T : C_WA);
#ifdef BOARD_H4
    bar(4);
    bb(1, A_HOME, 0, 0, "Back", 0);
    bb(1, A_TOUCH_SETUP, 0, 0, "Set up touch", 0);
    bb(1, A_GENERATOR, 0, 0, "Signal chip kind", generator_names[app.k.generator]);
    bb(1, A_DFU, 0, 0, "Update mode", 0);
#elif defined(MODEL_TURNED)
    bar(4);
    bb(1, A_HOME, 0, 0, "Back", 0);
    bb(1, A_TOUCH_SETUP, 0, 0, "Set up touch", 0);
    bb(1, A_TURN, 0, 0, "Turn picture", "upside down");
    bb(1, A_DFU, 0, 0, "Update mode", 0);
#else
    bar(3);
    bb(1, A_HOME, 0, 0, "Back", 0);
    bb(1, A_TOUCH_SETUP, 0, 0, "Set up touch", 0);
    bb(1, A_BEEP, 0, 0, "Touch click", app.k.beep ? "On" : "Off");
#endif
}

static void v_touch(void)
{
    static const int16_t at[4][2] = {{80, 80}, {720, 80}, {80, 400}, {720, 400}};
    char b[40];
    int k = app_cross();
    gfx_text(&f34b, 400, 210, CENTER, C_T, "Set up the touch panel");
    gfx_text(&f20b, 400, 250, CENTER, app.toast ? C_AC : C_M, app.toast ? app.toast : "Touch the middle of each cross with something pointed.");
    fmt(b, "%d of 4", k + 1 > 4 ? 4 : k + 1);
    gfx_text(&f20b, 400, 284, CENTER, C_M, b);
#if !MODEL_MIDDLE_KEY
    gfx_text(&f17, 400, 330, CENTER, C_M, "Left or right key: the picture the other way up");
#elif defined(MODEL_TURNED)
    gfx_text(&f17, 400, 330, CENTER, C_M, "Middle key: skip. Left or right: the picture the other way up");
#else
    gfx_text(&f17, 400, 330, CENTER, C_M, "Middle key: skip");
#endif
    if (k > 3) return;
    int x = at[k][0], y = at[k][1];
    gfx_line(S(x - 24), S(y), S(x + 24), S(y), 24, C_AC);
    gfx_line(S(x), S(y - 24), S(x), S(y + 24), 24, C_AC);
    gfx_circle(S(x), S(y), S(14), 16, C_T, false);
}

/* ---- sheets ---- */

static void sheet_top(const char *title)
{
    gfx_rect(0, TOP, 800, BOTTOM - TOP, C_B, 0, 32);
    gfx_text(&f24b, 8, 104, LEFT, C_T, title);
    btn(672, 67, 120, 56, A_CLOSE, 0, 0, &f20b, "Close", 0, C_M, 0, C_M);
}

/* Cell i of a grid of n columns and r rows below the sheet's title. */
static int cell(int i, int n, int r, enum action a, int arg, int flags, const struct font *f, const char *t, const char *b, enum color bc,
                const char *c, enum color cc)
{
    int w = (784 - 6 * (n - 1)) / n, h = (278 - 6 * (r - 1)) / r;
    return btn(8 + i % n * (w + 6), 130 + i / n * (h + 6), w, h, a, arg, flags, f, t, b, bc, c, cc);
}

static void sheet_band(void)
{
    sheet_top("Choose a band");
    for (int i = 0; i < BANDS; i++) {
        char a[16], c[16], b[40];
        fs(a, bands[i].a);
        fs(c, bands[i].b);
        a[strlen(a) - 4] = 0;
        if (bands[i].a < 1000000000 && bands[i].b >= 1000000000) strcpy(c, "0    ");
        if (bands[i].a >= 1000000000) fmt(b, "%u–%u MHz", (unsigned)(bands[i].a / 1000000), (unsigned)(bands[i].b / 1000000));
        else fmt(b, "%s–%s", a, c);
        bool cal = cal_for(bands[i].a, bands[i].b, false) >= 0;
        cell(i, 5, 4, A_BAND, i, i == app.k.band ? B_HI : 0, &f18, bands[i].name, b, C_M, cal ? "Calibrated" : "No cal", cal ? C_M : C_WA);
    }
}

static void sheet_display(void)
{
    static const char *const t[3][2] = {{"Dark", "Indoors"}, {"Daylight", "High contrast, for outdoors"}, {"Night red", "Keeps your night vision"}};
    char b[16];
    sheet_top("Display");
    for (int i = 0; i < 3; i++) cell(i, 3, 2, A_THEME, i, i == app.k.theme ? B_HI : 0, &f24b, t[i][0], t[i][1], C_M, 0, C_M);
    fmt(b, "%d", app.k.brightness);
    strcat(b, "%");
    if (!MODEL_BACKLIGHT) strcpy(b, "Always on");
    cell(3, 3, 2, A_BRIGHTNESS, 0, MODEL_BACKLIGHT ? 0 : B_OFF, &f18, "Brightness", b, C_M, 0, C_M);
    cell(4, 3, 2, A_TOUCH_SETUP, 0, 0, &f18, "Touch panel", "Set up again", C_M, 0, C_M);
    cell(5, 3, 2, A_HARDWARE, 0, 0, &f18, "Hardware", "What is inside this analyser", C_M, 0, C_M);
}

static void sheet_range(void)
{
    char c[24], s[24];
    sheet_top("Range");
    fq(c, cur()->a / 2 + cur()->b / 2);
    df(s, (double)cur()->b - cur()->a);
    cell(0, 4, 2, A_KEYPAD, K_CENTER, 0, &f18, "Center", c, C_M, 0, C_M);
    cell(1, 4, 2, A_KEYPAD, K_SPAN, 0, &f18, "Span", s, C_M, 0, C_M);
    cell(2, 4, 2, A_ZOOM, 0, 0, &f18, "Zoom in", "around the marker", C_M, 0, C_M);
    cell(3, 4, 2, A_ZOOM, 1, 0, &f18, "Zoom out", "around the marker", C_M, 0, C_M);
    cell(4, 4, 2, A_SHEET, SH_BAND, 0, &f18, "Ham and", "service bands", C_T, 0, C_M);
    cell(5, 4, 2, A_RANGE, 0, 0, &f18, "HF", "1.5–31 MHz", C_M, 0, C_M);
    cell(6, 4, 2, A_RANGE, 1, 0, &f18, "VHF and UHF", "50–450 MHz", C_M, 0, C_M);
    cell(7, 4, 2, A_RANGE, 2, 0, &f18, "Whole range", "50 kHz–" MODEL_MAX_TEXT, C_M, 0, C_M);
}

static void sheet_markers(void)
{
    const struct setup *s = cur();
    sheet_top("Markers");
    for (int i = 0; i < 4; i++) {
        char n[16], f[24];
        const struct marker *m = &s->mk[i];
        fmt(n, "Marker %d", i + 1);
        if (m->on) fq(f, m->f);
        else strcpy(f, "Off");
        cell(i, 4, 2, A_MARKER, i, i == s->active ? B_HI : 0, &f24b, n, f, C_M, m->on && m->follow ? "Follows lowest SWR" : 0, C_M);
    }
    const struct marker *m = &s->mk[s->active];
    cell(4, 4, 2, A_MARKER_ON, 0, 0, &f18, m->on ? "Turn off" : "Turn on", 0, C_M, 0, C_M);
    cell(5, 4, 2, A_KEYPAD, K_M1 + s->active, 0, &f18, "Set frequency", 0, C_M, 0, C_M);
    cell(6, 4, 2, A_MARKER_AUTO, 0, s->active ? 0 : B_OFF, &f18, m->follow ? "Stop following" : "Follow lowest SWR", 0, C_M, 0, C_M);
    cell(7, 4, 2, A_MARKER_CENTER, 0, 0, &f18, "Center sweep here", 0, C_M, 0, C_M);
}

static void sheet_coax(void)
{
    sheet_top("Cable type");
    for (int i = 0; i < COAXES; i++) {
        char b[16];
        bool own = i == COAXES - 1;
        fmt(b, "VF %.2f", (double)(own ? app.k.custom_vf : coaxes[i].vf));
        cell(i, 4, 2, own ? A_KEYPAD : A_COAX, own ? K_VF : i, i == app.k.coax ? B_HI : 0, &f20b, coaxes[i].name, b, C_M, 0, C_M);
    }
}

static void sheet_limits(void)
{
    char a[24], b[24], c[48], d[40], e[64], x[16], y[16];
    sheet_top("Pass or fail limits");
    fq(a, app.k.pass_a);
    fq(b, app.k.pass_b);
    fmt(c, app.k.loss_half_db & 1 ? "%.1f dB in the pass band" : "%.0f dB in the pass band", app.k.loss_half_db / 2.0);
    fmt(d, "%d dB outside it", app.k.rejection);
    mhz(x, (uint32_t)(app.k.pass_a * .8), 1);
    mhz(y, app.k.pass_b > ENGINE_MAX_HZ / 5 * 4 ? ENGINE_MAX_HZ : (uint32_t)(app.k.pass_b * 1.25), 1);
    fmt(e, "below %s and above %s MHz", x, y);
    cell(0, 3, 2, A_LIMITS_ON, 0, app.k.limits_on ? B_HI : 0, &f18, "Limits", app.k.limits_on ? "On" : "Off", C_M, 0, C_M);
    cell(1, 3, 2, A_KEYPAD, K_PASS_A, 0, &f18, "Pass band from", a, C_M, 0, C_M);
    cell(2, 3, 2, A_KEYPAD, K_PASS_B, 0, &f18, "Pass band to", b, C_M, 0, C_M);
    cell(3, 3, 2, A_LIMIT_LOSS, 0, 0, &f18, "Most loss allowed", c, C_M, 0, C_M);
    cell(4, 3, 2, A_LIMIT_REJ, 0, 0, &f18, "Least rejection", d, C_M, 0, C_M);
    cell(5, 3, 2, A_NONE, 0, B_OFF, &f18, "Outside means", e, C_M, 0, C_M);
}

static void element(const struct element *e, int x, int y, bool below)
{
    char b[24];
    eng(b, e->value, e->kind == 'L' ? 'H' : 'F');
    gfx_rect(x - 42, y - 17, 84, 34, C_P2, 4, 32);
    gfx_frame(x - 42, y - 17, 84, 34, C_T0, 2, 4);
    gfx_text(&f15b, x, y + 5, CENTER, C_T, b);
    const char *n = e->kind == 'L' ? "Coil" : "Capacitor";
    if (below) gfx_text(&f15, x + 48, y + 5, LEFT, C_M, n);
    else gfx_text(&f15, x, y - 23, CENTER, C_M, n);
}

static void sheet_match(void)
{
    uint32_t f = cur()->mk[0].f;
    struct fcplx g = s11[app_near(f)], z = g_z(g);
    char a[40], b[24], t[90];
    z_text(a, z);
    fq(b, f);
    fmt(t, "L-match for %s at %s", a, b);
    sheet_top(app.have ? t : "L-match");
    if (!app.have || g_swr(g) < 1.1f) {
        gfx_text(&f20b, 400, 200, CENTER, C_M, app.have ? "This is already matched. No network needed." : "Measuring…");
        return;
    }
    struct match m[2];
    match_network(z, f, m);
    for (int i = 0; i < 2; i++) {
        int x = 8 + i * 396, ox = x + 8, oy = 178;
        gfx_rect(x, 130, 388, 206, C_P, 6, 32);
        fmt(a, "Option %d", i + 1);
        gfx_text(&f20b, x + 14, 162, LEFT, C_T, a);
        int px = m[i].at_load ? 240 : 110, sx = m[i].at_load ? 130 : 230;
        gfx_rect(ox + 30, oy + 39, 310, 2, C_M, 0, 32);
        gfx_rect(ox + px - 1, oy + 40, 2, 96, C_M, 0, 32);
        gfx_rect(ox + px - 16, oy + 135, 32, 2, C_M, 0, 32);
        gfx_text(&f15, ox + 4, oy + 28, LEFT, C_M, "Radio");
        gfx_text(&f15, ox + 366, oy + 28, RIGHT, C_M, "Antenna");
        element(&m[i].series, ox + sx, oy + 40, false);
        element(&m[i].shunt, ox + px, oy + 94, true);
    }
}

static void sheet_more(void)
{
    const struct setup *s = cur();
    char p[12], a[16];
    sheet_top("More");
    fmt(p, "%d", s->n);
    fmt(a, "%d sweeps", s->avg);
    cell(0, 4, 2, A_POINTS, 0, 0, &f18, "Points", p, C_M, 0, C_M);
    cell(1, 4, 2, A_AVERAGE, 0, 0, &f18, "Averaging", s->avg > 1 ? a : "Off", C_M, 0, C_M);
    cell(2, 4, 2, A_RUN, 0, 0, &f18, app.running ? "Hold sweep" : "Resume sweep", 0, C_M, 0, C_M);
    cell(3, 4, 2, A_COMPARE, 0, 0, &f18, s->compare ? "Stop compare" : "Compare saved", 0, C_M, 0, C_M);
    if (app.tool == T_ANT) cell(4, 4, 2, A_SHEET, SH_MATCH, 0, &f18, "L-match", "at the target", C_M, 0, C_M);
    else cell(4, 4, 2, A_TOOL, T_CABLE, 0, &f18, "Time domain", "opens Cable", C_M, 0, C_M);
    cell(5, 4, 2, A_SAVED, 0, 0, &f18, "Saved sweeps", 0, C_M, 0, C_M);
    cell(6, 4, 2, A_SHEET, SH_DISPLAY, 0, &f18, "Display", 0, C_M, 0, C_M);
    cell(7, 4, 2, A_CAL, 0, 0, &f18, "Calibrate", 0, C_M, 0, C_M);
}

static void sheet_trace(void)
{
    const struct trace_set *t = &cur()->tr[cur()->selected];
    char b[16];
    fmt(b, "Trace %d", cur()->selected + 1);
    sheet_top(b);
    const int count = MODEL_S21 ? FORMATS : F_S21;  /* those of S21 are the last */
    for (int i = 0; i < count; i++) cell(i, 4, 3, A_FORMAT, i, t->on && t->format == i ? B_HI : 0, &f18, formats[i].name, 0, C_M, 0, C_M);
    cell(count, 4, 3, A_TRACE_OFF, 0, 0, &f18, t->on ? "Turn off" : "Turn on", 0, C_M, 0, C_M);
}

static void sheet_keypad(void)
{
    static const char *const titles[] = {"Start", "Stop", "Center", "Span", "Marker frequency", "Marker frequency", "Marker frequency",
                                         "Marker frequency", "Pass band from", "Pass band to", "Real cable length", "Velocity factor"};
    int k = app.sheet_arg;
    sheet_top(k == K_M1 && app.view == V_ANT ? "Target frequency" : k == K_M1 && app.view == V_PART ? "Test frequency" : titles[k]);
    gfx_rect(8, 130, 784, 64, C_P, 6, 32);
    gfx_text(&f34b, 24, 175, LEFT, C_T, app.digits[0] ? app.digits : "0");
    gfx_text(&f17, 776, 168, RIGHT, app.key_error ? C_NO : C_M,
             app.key_error ? app.key_error : k == K_VF ? "From 0.40 to 1.00" : "Type a number, then choose the unit");
    static const char keys[3][4] = {{'7', '8', '9', '0'}, {'4', '5', '6', '.'}, {'1', '2', '3', 0}};
    static const char *const units[] = {"GHz", "MHz", "kHz"};
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 6; c++) {
            int x = 8 + c * 131, y = 200 + r * 71, w = 125, h = 66;
            char t[2] = {c < 4 ? keys[r][c] : 0, 0};
            if (t[0]) btn(x, y, w, h, A_DIGIT, t[0], 0, &f26b, t, 0, C_M, 0, C_M);
            else if (c == 4) {
                const char *u = k == K_LENGTH ? r == 0 ? "m" : r == 1 ? "ft" : 0 : k == K_VF ? r ? 0 : "Set" : units[r];
                if (u) btn(x, y, w, h, A_UNIT, r, B_HI, &f26b, u, 0, C_M, 0, C_M);
            } else if (c == 5 && r < 2) {
                btn(x, y, w, h, A_DIGIT, r ? 'C' : 'B', 0, &f26b, r ? "Clear" : "⌫", 0, C_M, 0, C_M);
            }
        }
}

void view_draw(void)
{
    static void (*const views[])(void) = {v_antenna, v_vna, v_cable, v_filter, v_part, v_home, v_scan, v_saved, v_loss, v_zo, v_calibrate,
                                          v_hardware, v_touch};
    static void (*const sheets[])(void) = {0, sheet_band, sheet_display, sheet_range, sheet_markers, sheet_coax, sheet_limits, sheet_match,
                                           sheet_more, sheet_trace, sheet_keypad};
    button_count = 0;
    plot_l = plot_r = 0;
    if (app.updating >= 0) {  /* nothing here may use the curves' memory: the drive's writer has it */
        char b[8];
        fmt(b, "%d", app.updating);
        strcat(b, "%");
        gfx_text(&f34b, 400, 210, CENTER, C_T, "Receiving a firmware update");
        gfx_text(&f20b, 400, 300, CENTER, C_M, b);
        gfx_rect(200, 240, 400, 20, C_P2, 6, 32);
        if (app.updating > 3) gfx_rect(200, 240, 4 * app.updating, 20, C_AC, 6, 32);
        return;
    }
    views[app.view]();
    focus_count = button_count;
    if (app.sheet) {
        /* The sheet's buttons first: the keys stay among them. What it doesn't cover can still be touched. */
        struct button rest[16];
        int n = 0;
        for (int i = 0; i < button_count && n < 16; i++)
            if (buttons[i].y + buttons[i].h <= TOP || buttons[i].y >= BOTTOM) rest[n++] = buttons[i];
        button_count = 0;
        plot_r = 0;
        sheets[app.sheet]();
        focus_count = button_count;
        for (int i = 0; i < n && button_count < MAX_BUTTONS; i++) buttons[button_count++] = rest[i];
    }
    if (app.focus >= focus_count) app.focus = (int8_t)(focus_count - 1);
    if (app.keyed && app.focus >= 0) {
        const struct button *b = &buttons[app.focus];
        gfx_frame(b->x, b->y, b->w, b->h, C_T, 4, 6);
    }
}
