#include "tools.h"

#include <math.h>
#include <stdarg.h>
#include <string.h>

#include "out.h"

#define PI 3.14159265f
#define M 1000000u

struct antenna ant;
struct cable cab = {.fault = -1, .end = -1};
struct filter fil;
struct part prt;

const struct band bands[BANDS] = {
    {"160 m", 1800000, 2000000}, {"80 m", 3500000, 4000000}, {"60 m", 5330000, 5410000}, {"40 m", 7000000, 7300000},
    {"30 m", 10100000, 10150000}, {"20 m", 14000000, 14350000}, {"17 m", 18068000, 18168000}, {"15 m", 21000000, 21450000},
    {"12 m", 24890000, 24990000}, {"10 m", 28000000, 29700000}, {"6 m", 50000000, 54000000}, {"2 m", 144000000, 148000000},
    {"1.25 m", 222000000, 225000000}, {"70 cm", 420000000, 450000000}, {"33 cm", 902000000, 928000000},
    {"23 cm", 1240000000, 1300000000}, {"Airband", 118000000, 137000000}, {"Marine", 156000000, 162000000},
    {"LoRa 868", 863000000, 870000000}, {"LoRa 915", 902000000, 928000000},
};
/* Loss in dB per 100 m = k1 sqrt(MHz) + k2 MHz. */
const struct coax coaxes[COAXES] = {
    {"RG-58", .66f, 1.42f, .018f}, {"RG-8X", .82f, .98f, .009f}, {"RG-213", .66f, .6f, .008f}, {"LMR-240", .84f, .78f, .001f},
    {"LMR-400", .85f, .386f, .0009f}, {"RG-174", .66f, 2.7f, .02f}, {"RG-6 (75 Ω)", .82f, .6f, .003f}, {"Custom", .7f, 0, 0},
};
const struct format_info formats[FORMATS] = {
    {"SWR", "SWR", {{1, 3}, {1, 5}, {1, 10}}, 3, ""},
    {"S11 LogMag", "S11 dB", {{-40, 0}, {-20, 0}, {-60, 0}}, 3, " dB"},
    {"S11 Smith", "Smith", {{0, 1}}, 1, ""},
    {"S11 Phase", "S11 phase", {{-180, 180}}, 1, "°"},
    {"Resistance", "R", {{0, 100}, {0, 250}, {0, 1000}}, 3, " Ω"},
    {"Reactance", "X", {{-100, 100}, {-250, 250}, {-1000, 1000}}, 3, " Ω"},
    {"|Z|", "|Z|", {{0, 200}, {0, 500}, {0, 2000}}, 3, " Ω"},
    {"S11 Delay", "S11 delay", {{-500, 500}, {-50, 50}, {-5, 5}}, 3, " ns"},
    {"S21 LogMag", "S21 dB", {{-80, 0}, {-40, 0}, {-10, 2}}, 3, " dB"},
    {"S21 Phase", "S21 phase", {{-180, 180}}, 1, "°"},
    {"S21 Delay", "S21 delay", {{-500, 500}, {-50, 50}, {-5, 5}}, 3, " ns"},
};

/* ---- text ---- */

int fmt(char *b, const char *f, ...)
{
    va_list ap;
    va_start(ap, f);
    char *o = b;
    for (; *f; f++) {
        if (*f != '%') {
            *o++ = *f;
            continue;
        }
        int digits = 0;
        if (*++f == '.') {
            digits = f[1] - '0';
            f += 2;
        }
        char t[40];
        size_t n = 0;
        const char *s = t;
        if (*f == 's') {
            s = va_arg(ap, const char *);
            n = strlen(s);
        } else if (*f == 'd') {
            int v = va_arg(ap, int);
            if (v < 0) t[n++] = '-';
            n += fmt_u32(t + n, v < 0 ? (uint32_t)-v : (uint32_t)v);
        } else if (*f == 'u') {
            n = fmt_u32(t, va_arg(ap, unsigned));
        } else if (*f == 'f') {
            double v = va_arg(ap, double);
            if (!(v > -1e9 && v < 4e9)) v = 0;
            if (digits) {
                n = fmt_fixed(t, v, digits);
            } else {
                int32_t w = (int32_t)(v < 0 ? v - .5 : v + .5);
                if (w < 0) t[n++] = '-';
                n += fmt_u32(t + n, w < 0 ? (uint32_t)-w : (uint32_t)w);
            }
        } else {
            t[n++] = *f;
        }
        if (s == t && t[0] == '-') {  /* U+2212 */
            memcpy(o, "\xE2\x88\x92", 3);
            o += 3;
            s++;
            n--;
        }
        memcpy(o, s, n);
        o += n;
    }
    *o = 0;
    va_end(ap);
    return (int)(o - b);
}

static void trim(char *b)  /* idle zeros off a number at the end of b */
{
    char *e = b + strlen(b);
    if (!strchr(b, '.')) return;
    while (e[-1] == '0') *--e = 0;
    if (e[-1] == '.') *--e = 0;
}

void mhz(char *b, uint32_t f, int digits)
{
    if (digits < 0) digits = f < M ? 4 : f < 1000 * M ? 3 : 2;
    const char *form[] = {"%.0f", "%.1f", "%.2f", "%.3f", "%.4f"};
    fmt(b, form[digits], f / 1e6);
}

void fq(char *b, uint32_t f)
{
    if (f < M) fmt(b, "%.1f kHz", f / 1e3);
    else if (f >= 1000 * M) fmt(b, "%.4f GHz", f / 1e9);
    else fmt(b, "%.3f MHz", f / 1e6);
}

void fs(char *b, uint32_t f)
{
    const char *u = f < M ? " kHz" : f >= 1000 * M ? " GHz" : " MHz";
    fmt(b, f < M ? "%.2f" : "%.4f", f < M ? f / 1e3 : f >= 1000 * M ? f / 1e9 : f / 1e6);
    trim(b);
    strcat(b, u);
}

void df(char *b, double f)
{
    if (f < 0) f = -f;
    if (f >= 1e6) fmt(b, "%.2f MHz", f / 1e6);
    else fmt(b, "%.0f kHz", f / 1e3);
}

void swr_text(char *b, float s)
{
    if (s >= 100) strcpy(b, ">99");
    else fmt(b, s >= 10 ? "%.0f" : "%.2f", (double)s);
}

void z_text(char *b, struct fcplx z)
{
    float r = z.re > 9999 ? 9999 : z.re < -999 ? -999 : z.re, x = z.im > 9999 ? 9999 : z.im < -9999 ? -9999 : z.im, a = fabsf(x);
    b += fmt(b, r < 100 ? "%.1f" : "%.0f", (double)r);
    b += fmt(b, x < 0 ? " − j" : " + j");
    fmt(b, a < 100 ? "%.1f Ω" : "%.0f Ω", (double)a);
}

void show(char *b, enum format f, float v)
{
    if (f == F_SWR) {
        swr_text(b, v);
        return;
    }
    fmt(b, fabsf(v) < 100 ? "%.1f%s" : "%.0f%s", (double)v, formats[f].unit);
}

static void eng_parts(char *num, char *unit, float v, char u)
{
    static const struct { float k; const char *p; } step[] = {{1e-3f, "m"}, {1e-6f, "µ"}, {1e-9f, "n"}, {1e-12f, "p"}};
    float a = fabsf(v);
    int i = 0;
    while (i < 3 && a < step[i].k * .9995f) i++;
    float x = v / step[i].k;
    fmt(num, x < 10 ? "%.2f" : x < 100 ? "%.1f" : "%.0f", (double)x);
    char us[2] = {u, 0};
    fmt(unit, "%s%s", step[i].p, us);
}

void eng(char *b, float v, char u)
{
    char n[16], s[8];
    eng_parts(n, s, v, u);
    fmt(b, "%s %s", n, s);
}

void length_text(char *b, float m)
{
    if (app.k.feet) fmt(b, "%.0f ft", (double)(m * 3.28084f));
    else fmt(b, "%.1f m", (double)m);
}

/* ---- a point's values ---- */

float c_mag(struct fcplx c) { return sqrtf(c.re * c.re + c.im * c.im); }

static float to_swr(float m)
{
    if (m > .9999f) m = .9999f;
    return (1 + m) / (1 - m);
}
float g_swr(struct fcplx g) { return to_swr(c_mag(g)); }
float g_db(struct fcplx g) { return 10 * log10f(g.re * g.re + g.im * g.im + 1e-18f); }

static struct fcplx div_(struct fcplx a, struct fcplx b)
{
    float d = b.re * b.re + b.im * b.im;
    if (d < 1e-18f) d = 1e-18f;
    return (struct fcplx){(a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d};
}

struct fcplx g_z(struct fcplx g)
{
    struct fcplx z = div_((struct fcplx){1 + g.re, g.im}, (struct fcplx){1 - g.re, -g.im});
    return (struct fcplx){z.re * 50, z.im * 50};
}

float value(enum format f, int i)
{
    switch (f) {
    case F_SWR: return g_swr(s11[i]);
    case F_LOG: return g_db(s11[i]);
    case F_PH: return atan2f(s11[i].im, s11[i].re) * 180 / PI;
    case F_R: return g_z(s11[i]).re;
    case F_X: return g_z(s11[i]).im;
    case F_Z: return c_mag(g_z(s11[i]));
    case F_S21: return g_db(s21[i]);
    case F_P21: return atan2f(s21[i].im, s21[i].re) * 180 / PI;
    case F_DL:
    case F_D21: {
        const struct fcplx *s = f == F_DL ? s11 : s21;
        int a = i > 3 ? i - 3 : 0, b = i + 3 < cur()->n ? i + 3 : cur()->n - 1;
        struct fcplx q = div_(s[b], s[a]);
        float w = (float)(app_f(b) - app_f(a));
        return w > 0 ? -atan2f(q.im, q.re) / (2 * PI * w) * 1e9f : 0;
    }
    default: return 0;
    }
}

/* ---- Antenna ---- */

static float mag2(int i) { return s11[i].re * s11[i].re + s11[i].im * s11[i].im; }

static void antenna_update(void)
{
    int n = cur()->n, bi = 0;
    float top = 0;
    for (int i = 0; i < n; i++) {
        if (mag2(i) < mag2(bi)) bi = i;
        if (mag2(i) > top) top = mag2(i);
    }
    int l = bi, r = bi;
    while (l > 0 && mag2(l) <= 1.0f / 9) l--;
    while (r < n - 1 && mag2(r) <= 1.0f / 9) r++;
    ant = (struct antenna){bi, g_swr(s11[bi]), app_f(bi), app_f(l), app_f(r), l == 0, r == n - 1, bi < 2 || bi > n - 3,
                           to_swr(sqrtf(top)) < 1.15f, g_swr(s11[bi]) > 15};
}

void antenna_hint(struct hint *h)
{
    uint32_t t = cur()->mk[0].f;
    char s[16], m[16], d[20];
    if (!app.have) {
        strcpy(h->head, "Measuring…");
        h->text[0] = 0;
        h->level = H_PLAIN;
        return;
    }
    if (app.cal < 0) {
        strcpy(h->head, "Not calibrated here");
        strcpy(h->text, "Treat these numbers as approximate.");
        h->level = H_WARN;
        return;
    }
    if (ant.none) {
        bool open = ant.best > 40;
        strcpy(h->head, open ? "Nothing found on Port 1" : "No match in this range");
        strcpy(h->text, open ? "Check the cable and connector." : "This antenna does not tune here.");
        h->level = H_BAD;
        return;
    }
    if (ant.flat) {
        strcpy(h->head, "Flat across the range");
        strcpy(h->text, "Reads like a dummy load, not an antenna.");
        h->level = H_PLAIN;
        return;
    }
    swr_text(s, ant.best);
    mhz(m, ant.f, -1);
    if (ant.edge) {
        fmt(h->head, "Resonance is %s this sweep", ant.at < 2 ? "below" : "above");
        fmt(h->text, "Best %s at %s, at the edge.", s, m);
        h->level = H_WARN;
        return;
    }
    double off = (double)ant.f - t;
    if (fabs(off) < t * .0016) {
        strcpy(h->head, "On target");
        fmt(h->text, "Best %s at %s", s, m);
        h->level = H_OK;
        return;
    }
    df(d, off);
    fmt(h->head, "%s about %.1f", off < 0 ? "Shorten" : "Lengthen", fabs(off) / t * 100);
    strcat(h->head, "%");
    fmt(h->text, "Best %s at %s, %s %s.", s, m, d, off < 0 ? "low" : "high");
    h->level = H_WARN;
}

/* ---- Cable ---- */

float cable_vf(void) { return app.k.coax == COAXES - 1 ? app.k.custom_vf : coaxes[app.k.coax].vf; }
float cable_x(int i) { return 2 * .98f * app.k.cable_range * i / (TD - 1); }
int cable_points(void) { return (int)((TD - 1) / (2 * .98f)) + 1; }

#define CABLE_POINTS 201
void cable_sweep(void)
{
    /* The range reaches to the alias distance of half the graph's span: step = v / (4 range). */
    double step = cable_vf() * 299792458.0 / (4.0 * app.k.cable_range);
    if (step * CABLE_POINTS > ENGINE_MAX_HZ) step = (double)ENGINE_MAX_HZ / CABLE_POINTS;
    cur()->a = (uint32_t)(step + .5);
    cur()->b = (uint32_t)(step * CABLE_POINTS + .5);
    cur()->n = CABLE_POINTS;
}

/* The sine of a turn's fraction (2^32 a whole turn), 1.0 = 16384. */
static int32_t sine(uint32_t t)
{
    extern const int16_t quarter_sine[257];
    uint32_t k = t >> 22, q = k >> 8;
    int f = (int)(k & 255);
    int32_t v = q & 1 ? quarter_sine[256 - f] : quarter_sine[f];
    return q & 2 ? -v : v;
}

/* The reflection's size along the cable, from a Hann-weighted sweep (the mockup's transform). */
static void transform(const int16_t (*w)[2], int64_t sum, int i, float *re, float *im)
{
    uint32_t step = (uint32_t)(.98 * i / (TD - 1) * 4294967296.0), t = step;
    int64_t a = 0, b = 0;
    for (int k = 0; k < CABLE_POINTS; k++, t += step) {
        int32_t s = sine(t), c = sine(t + 0x40000000u);
        a += (int32_t)w[k][0] * c - (int32_t)w[k][1] * s;
        b += (int32_t)w[k][0] * s + (int32_t)w[k][1] * c;
    }
    *re = (float)a / (float)sum;
    *im = (float)b / (float)sum;
}

/* g in 1/8192 units weighted into w; the weights' sum, scaled as transform's. */
static int64_t weigh(int16_t w[CABLE_POINTS][2], bool compare)
{
    int64_t sum = 0;
    for (int k = 0; k < CABLE_POINTS; k++) {
        int32_t h = 8192 + sine((uint32_t)((uint64_t)k * 0x80000000u / CABLE_POINTS) + 0x40000000u) / 2;
        struct fcplx g = compare ? ref_g(k) : s11[k];
        float m = 8192 * (float)h / 16384;
        float x = g.re > 3 ? 3 : g.re < -3 ? -3 : g.re, y = g.im > 3 ? 3 : g.im < -3 ? -3 : g.im;
        w[k][0] = (int16_t)(x * m);
        w[k][1] = (int16_t)(y * m);
        sum += (int64_t)h * 8192;
    }
    return sum;
}

static int16_t unit(float m) { return (int16_t)(m > 1.9f ? 1.9f * 16384 : m * 16384); }

void cable_compare(int16_t out[TD])
{
    int16_t w[CABLE_POINTS][2];
    int64_t sum = weigh(w, true);
    float a, b;
    for (int i = 0; i < TD; i++) {
        transform(w, sum, i, &a, &b);
        out[i] = unit(sqrtf(a * a + b * b));
    }
}

static void cable_update(void)
{
    int16_t w[CABLE_POINTS][2];
    int64_t sum = weigh(w, false);
    float a, b;
    for (int i = 0; i < TD; i++) {
        transform(w, sum, i, &a, &b);
        cab.td[i] = unit(sqrtf(a * a + b * b));
    }
    /* The three strongest peaks, in order along the cable. */
    cab.tops = 0;
    int at[3] = {0, 0, 0};
    for (int i = 2; i < TD - 2; i++) {
        int16_t v = cab.td[i];
        if (v <= 1147 || v < cab.td[i - 1] || v <= cab.td[i + 1]) continue;  /* 0.07 */
        if (cab.tops < 3) {
            at[cab.tops++] = i;
            continue;
        }
        int low = 0;
        for (int k = 1; k < 3; k++)
            if (cab.td[at[k]] < cab.td[at[low]]) low = k;
        if (cab.td[at[low]] >= v) continue;
        for (int k = low; k < 2; k++) at[k] = at[k + 1];
        at[2] = i;
    }
    for (int k = 0; k < cab.tops; k++) {
        float p = cab.td[at[k] - 1], q = cab.td[at[k]], r = cab.td[at[k] + 1], d = 2 * (p - 2 * q + r);
        cab.top[k].x = cable_x(at[k]) + (d != 0 ? (p - r) / d : 0) * cable_x(1);
        cab.top[k].m = q / 16384;
        transform(w, sum, at[k], &a, &b);
        cab.top[k].open = a > 0;
    }
    cab.end = cab.tops - 1;
    cab.fault = cab.tops > 1 ? 0 : -1;
    cab.far = cab.end >= 0 && cab.top[cab.end].x > app.k.cable_range;
}

/* ---- Filter / Amp ---- */

static int16_t zero[201];
static struct { uint32_t a, b; bool on; } zeroed;

bool zero_on(void) { return zeroed.on && zeroed.a == cur()->a && zeroed.b == cur()->b; }
void zero_clear(void) { zeroed.on = false; }

static float zero_at(int i)
{
    if (!zero_on()) return 0;
    int x = i * 200 * 16 / (cur()->n - 1), k = x >> 4, t = x & 15;
    return (zero[k] * (16 - t) + zero[k < 200 ? k + 1 : k] * t) / 1600.0f;
}

float filter_y(int i) { return g_db(s21[i]) + app.k.pad - zero_at(i); }

bool zero_set(void)
{
    int n = cur()->n;
    for (int i = 0; i < n; i += (n - 1) / 50 > 0 ? (n - 1) / 50 : 1) {
        float y = g_db(s21[i]) + app.k.pad;
        if (y < -6 || y > 3) return false;
    }
    for (int k = 0; k <= 200; k++) zero[k] = (int16_t)(100 * (g_db(s21[k * (n - 1) / 200]) + app.k.pad));
    zeroed.a = cur()->a;
    zeroed.b = cur()->b;
    zeroed.on = true;
    return true;
}

static uint32_t crossing(int in, int out, float level)
{
    float a = filter_y(in), b = filter_y(out), t = a != b ? (a - level) / (a - b) : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return (uint32_t)(app_f(in) + ((double)app_f(out) - app_f(in)) * (double)t);
}

static void filter_update(void)
{
    int n = cur()->n, pi = 0;
    float peak = -999, low = 999, raw = -999;
    const float pa = app.k.pass_a, pb = app.k.pass_b;
    float worst = 999, best = -999, through = -999;
    for (int i = 0; i < n; i++) {
        float d = g_db(s21[i]), y = d + app.k.pad - zero_at(i), f = app_f(i);
        if (d > raw) raw = d;
        if (y > peak) {
            peak = y;
            pi = i;
        }
        if (y < low) low = y;
        if (f >= pa && f <= pb) {
            if (y < worst) worst = y;
            if (y > best) best = y;
        }
        if ((f <= pa * .8f || f >= pb * 1.25f) && y > through) through = y;
    }
    int l = pi, r = pi;
    while (l > 0 && filter_y(l) > peak - 3) l--;
    while (r < n - 1 && filter_y(r) > peak - 3) r++;
    memset(&fil, 0, sizeof fil);
    fil.peak = peak;
    fil.lowest = low;
    fil.le = l == 0;
    fil.re = r == n - 1;
    fil.fl = fil.le ? cur()->a : crossing(l + 1, l, peak - 3);
    fil.fh = fil.re ? cur()->b : crossing(r - 1, r, peak - 3);
    fil.has_pass = worst < 999;
    fil.has_stop = through > -999;
    fil.worst = worst;
    fil.rejection = -through;
    fil.ripple = fil.has_pass ? best - worst : 0;
    /* Without a through the level is only known within a dB or two. */
    const bool known = zero_on() || (app.cal >= 0 && (cal_taken(app.cal) & (1u << CAL_THRU)));
    fil.kind = app.clipped || raw > (known ? 1 : 3) ? K_OVER : peak < -30 ? K_NONE : peak > 1 ? K_AMP : fil.le && fil.re ? K_FLAT
               : fil.le ? K_LOW : fil.re ? K_HIGH : K_BAND;
    fil.ok = fil.has_pass && worst >= -app.k.loss_half_db / 2.0f && (!fil.has_stop || fil.rejection >= app.k.rejection);
}

/* ---- Component ---- */

struct fcplx part_z(int i)
{
    if (!app.k.fixture) return g_z(s11[i]);
    struct fcplx q = div_((struct fcplx){1, 0}, s21[i]);
    return (struct fcplx){100 * (q.re - 1), 100 * q.im};
}

float part_y(int i, struct fcplx z)
{
    float w = 2 * PI * (float)app_f(i);
    if (app.k.part_view == 0) return c_mag(z);
    if (app.k.part_view == 1) return prt.kind == 'C' ? (z.im < 0 ? -1 / (w * z.im) : NAN) : (z.im > 0 ? z.im / w : NAN);
    return fabsf(z.im) / (z.re > .05f ? z.re : .05f);
}

static void part_update(void)
{
    int n = cur()->n, i = app_near(cur()->mk[0].f), a = i > 3 ? i - 3 : 0, b = i + 3 < n ? i + 3 : n - 1, mi = 0, run = 0;
    float w = 2 * PI * (float)app_f(i), r = 0, x = 0, x0 = 0, top = -1;
    for (int k = a; k <= b; k++) {
        struct fcplx z = part_z(k);
        r += z.re / (b - a + 1);
        x += z.im / (b - a + 1);
    }
    x = part_z(i).im * .4f + x * .6f;
    for (int k = 0; k < 9; k++) x0 += part_z(k).im;
    memset(&prt, 0, sizeof prt);
    for (int k = 0; k < n; k++) {
        struct fcplx z = part_z(k);
        float m = c_mag(z);
        if (m > top) {
            top = m;
            mi = k;
        }
        if (m >= 1000) {
            if (!prt.k1) prt.k1 = app_f(k);
            prt.k2 = app_f(k);
        }
        run = k >= 6 && z.im * x0 < 0 ? run + 1 : 0;
        if (run == 5 && !prt.resonance) prt.resonance = app_f(k - 4);
    }
    prt.f = app_f(i);
    prt.r = r > .01f ? r : .01f;
    prt.x = x;
    prt.q = fabsf(x) / prt.r;
    prt.peak = top;
    prt.peak_f = app_f(mi);
    prt.kind = hypotf(r, x) > 2e4f ? 0 : prt.q < .5f ? 'R' : x > 0 ? 'L' : 'C';
    prt.value_ = prt.kind == 'L' ? x / w : prt.kind == 'C' ? -1 / (w * x) : r;
    if (prt.kind == 'L' || prt.kind == 'C') {
        eng_parts(prt.text, prt.unit, prt.value_, prt.kind == 'L' ? 'H' : 'F');
    } else if (prt.kind == 'R') {
        fmt(prt.text, r >= 1000 ? "%.2f" : "%.1f", (double)(r >= 1000 ? r / 1000 : r));
        strcpy(prt.unit, r >= 1000 ? "kΩ" : "Ω");
    }
}

/* ---- matching: two L networks from 50 ohm to z ---- */

void match_network(struct fcplx z, uint32_t f, struct match m[2])
{
    float w = 2 * PI * (float)f, r = z.re > .1f ? z.re : .1f, x = z.im;
    for (int k = 0; k < 2; k++) {
        float s = k ? -1 : 1, xs, b;
        m[k].at_load = r > 50;
        if (r > 50) {
            float q = r * r + x * x;
            b = (x + s * sqrtf(r / 50) * sqrtf(q - 50 * r)) / q;
            xs = 1 / b + x * 50 / r - 50 / (b * r);
        } else {
            xs = s * sqrtf(r * (50 - r)) - x;
            b = s * sqrtf((50 - r) / r) / 50;
        }
        m[k].series = xs > 0 ? (struct element){'L', xs / w} : (struct element){'C', -1 / (w * xs)};
        m[k].shunt = b > 0 ? (struct element){'C', b / w} : (struct element){'L', -1 / (w * b)};
    }
}

void tools_update(void)
{
    if (app.tool == T_CABLE) {
        cable_update();
        return;
    }
    if (app.tool == T_FILTER) filter_update();
    if (app.tool == T_PART) part_update();
    antenna_update();
    for (int i = 0; i < 4; i++)
        if (cur()->mk[i].follow) cur()->mk[i].f = ant.f;
}
