#include "app.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "drive.h"
#include "gfx.h"
#include "out.h"
#include "storage.h"
#include "tools.h"
#include "work.h"

#define M 1000000u
#define SETTINGS_VERSION 1
#define HOST_IDLE_MS 5000
#define FRAME_MS 60
#define PORT1_ONLY "On this model only Port 1 measures so far"

struct app app;

int app_near(uint32_t f)
{
    const struct setup *s = cur();
    if (f <= s->a || s->b <= s->a) return 0;
    if (f >= s->b) return s->n - 1;
    return (int)(((uint64_t)(f - s->a) * (uint32_t)(s->n - 1) + (s->b - s->a) / 2) / (s->b - s->a));
}

uint32_t app_f(int i) { return sweep_frequency(cur()->a, cur()->b, cur()->n, (uint16_t)i); }

void app_toast(const char *s)
{
    size_t n = strlen(s);
    if (n >= sizeof app.toast_text) n = sizeof app.toast_text - 1;
    memmove(app.toast_text, s, n);
    app.toast_text[n] = 0;
    app.toast = app.toast_text;
    app.toast_until = engine_millis() + 2200;
    app.dirty = true;
}

/* ---- settings ---- */

static int cross_at;                                 /* the touch set-up: which cross is next */

#ifdef MODEL_TURNED
/* The picture the other way up, and the touch panel with it. */
static void turn(struct keep *k)
{
    const int32_t far[2] = {(SCREEN_W - 1) * 65536, (SCREEN_H - 1) * 65536};
    k->turned = !k->turned;
    for (int i = 0; i < 2; i++) {
        k->touch[3 * i] = -k->touch[3 * i];
        k->touch[3 * i + 1] = -k->touch[3 * i + 1];
        k->touch[3 * i + 2] = far[i] - k->touch[3 * i + 2];
    }
}
#endif

static void defaults(struct keep *k)
{
    memset(k, 0, sizeof *k);
    static const struct { uint32_t a, b, f; uint16_t n; uint8_t avg, tr[4], selected; } d[TOOLS] = {
        {13825000, 14525000, 14175000, 201, 4, {F_SWR, F_R, F_X, F_SMITH}, 0},
        {1500000, 31000000, 14200000, 401, 4, {F_LOG, F_SWR, F_SMITH, MODEL_S21 ? F_S21 : F_PH}, 3},
        {1000000, 200000000, 14000000, 201, 4, {F_LOG, F_SWR, F_SMITH, F_PH}, 0},
        {9000000, 21000000, 14175000, 401, 4, {F_S21, F_LOG, F_SMITH, F_P21}, 0},
        {1500000, 31000000, 3000000, 201, 16, {F_Z, F_R, F_X, F_SMITH}, 0},
    };
    for (int t = 0; t < TOOLS; t++) {
        struct setup *s = &k->set[t];
        s->a = d[t].a;
        s->b = d[t].b;
        s->n = d[t].n;
        s->avg = d[t].avg;
        s->selected = d[t].selected;
        for (int i = 0; i < 4; i++) {
            s->tr[i] = (struct trace_set){1, d[t].tr[i], 0};
            s->mk[i] = (struct marker){d[t].f, i == 0, 0};
        }
    }
    k->set[T_ANT].mk[1] = (struct marker){14175000, 1, 1};
    k->set[T_ANT].mk[2].f = 14000000;
    k->set[T_ANT].mk[3].f = 14350000;
    k->set[T_VNA].mk[1] = (struct marker){21000000, 1, 0};
    k->set[T_VNA].mk[2].f = 7000000;
    k->set[T_VNA].mk[3].f = 28000000;
    k->band = 5;
    k->limits_on = 1;
    k->loss_half_db = 3;
    k->rejection = 40;
    k->cable_range = 50;
    k->cursor = 10;
    k->custom_vf = .7f;
    k->pass_a = 14000000;
    k->pass_b = 14350000;
    k->brightness = 70;
    k->beep = 1;
    /* Close enough to find the buttons until this one's panel is set up. */
#ifdef MODEL_TURNED
    /* One LiteVNA 64's, from AetherVNA. */
    static const int32_t touch[6] = {0, -8640, 34071511, 6168, 0, -2319319};
#elif defined(BOARD_H4)
    /* NanoVNA-D's: 380, 665 read at 16 pixels from the top left corner, 3600, 3450 at 16 from the bottom right one. */
    static const int32_t touch[6] = {9098, 0, -2408664, 0, 6754, -3442834};
#else
    static const int32_t touch[6] = {-13155, -83, 53115002, -117, 8285, -860808};  /* one F V2's */
#endif
    memcpy(k->touch, touch, sizeof touch);
#ifdef MODEL_TURNED
    k->turned = 0;
    if (MODEL_TURNED) turn(k);
#endif
}

/* What is kept, as one number. A marker that follows the lowest SWR moves by itself: where it is
 * now doesn't count, or the flash would be written all the time. */
static uint32_t fingerprint(void)
{
    uint32_t crc = storage_crc32(0, (const uint8_t *)&app.k + sizeof app.k.set, sizeof app.k - sizeof app.k.set);
    for (int t = 0; t < TOOLS; t++) {
        struct setup s = app.k.set[t];
        for (int i = 0; i < 4; i++)
            if (s.mk[i].follow) s.mk[i].f = 0;
        crc = storage_crc32(crc, (const uint8_t *)&s, sizeof s);
    }
    return crc;
}
static uint32_t kept;  /* as last written */

static bool sane(const struct keep *k)
{
    for (int t = 0; t < TOOLS; t++) {
        const struct setup *s = &k->set[t];
        if (s->a < ENGINE_MIN_HZ || s->b > ENGINE_MAX_HZ || s->a >= s->b || s->n < 2 || s->n > SWEEP_MAX_POINTS || !s->avg ||
            s->active > 3 || s->selected > 3)
            return false;
        for (int i = 0; i < 4; i++)
            if (s->tr[i].format >= FORMATS || s->tr[i].scale >= formats[s->tr[i].format].scales) return false;
    }
    return k->theme < THEMES && k->band < BANDS && k->smax < 3 && k->coax < COAXES && k->cable_range >= 25 && k->cable_range <= 150 &&
           k->part_view < 3 && k->brightness >= 10 && k->brightness <= 100 && k->custom_vf >= .4f && k->custom_vf <= 1;
}

const char *app_save_settings(void)
{
    const char *why = settings_save(&app.k, sizeof app.k, SETTINGS_VERSION);
    if (!why) kept = fingerprint();
    return why;
}

/* ---- the sweep ---- */

static struct {
    int point, pass, stride;
    bool clipped;
} own;

void work_taken(void) { app.data_gen++; }  /* the curves on the screen are worked out again */

static bool needs_s21(void)
{
    if (!MODEL_S21) return false;
    if (app.tool == T_FILTER || (app.tool == T_PART && app.k.fixture)) return true;
    if (app.view != V_VNA) return false;
    for (int i = 0; i < 4; i++)
        if (cur()->tr[i].on && (cur()->tr[i].format == F_S21 || cur()->tr[i].format == F_P21 || cur()->tr[i].format == F_D21)) return true;
    return false;
}

/* The sweep starts over: another range, tool, calibration or number of points. */
static void restart(void)
{
    struct setup *s = cur();
    if (app.tool == T_CABLE && app.view != V_VNA) cable_sweep();
    sweep_set(s->a, s->b, s->n);
    app.cal = cal_enabled() ? cal_for(s->a, s->b, app.tool == T_CABLE) : -1;
    app.with_s21 = needs_s21();
    app.have = app.full = app.clipped = false;
    own.point = own.pass = 0;
    own.clipped = false;
    own.stride = (s->n - 1) / 50 > 1 ? (s->n - 1) / 50 : 1;
    while ((s->n - 1) % own.stride) own.stride--;
    sweep_count = s->n;
    for (int i = 0; i < 14; i++) app.loss[i] = -1;
    if (s->compare && !ref_shown()) {
        if (!saved_load(s->compare)) s->compare = 0;
    }
    app.data_gen++;
    app.dirty = true;
}

static int measure_at(uint32_t f, bool port2, struct cplx *a, struct cplx *b)
{
    if (sweep_measure(f, port2, a, b) != 0) return -1;
    cal_correct(app.cal, f, *a, *b, a, b);
    if (port2 && !(app.cal >= 0 && (cal_taken(app.cal) & (1u << CAL_THRU)))) {
        double k = pow(10, -port2_typical(f) / 20);  /* no through measured: about right instead of 10 dB high */
        b->re *= k;
        b->im *= k;
    }
    return 0;
}

static void mix(struct fcplx *old, struct cplx now, int parts)
{
    float x = (float)now.re - old->re, y = (float)now.im - old->im;
    /* A jump is something changed on the port, not noise: it shows at once. */
    if (parts > 1 && x * x + y * y > .0025f) parts = 1;
    old->re += x / (float)parts;
    old->im += y / (float)parts;
}

static void zo_check(void);

/* One point. The first pass is coarse, filled in between, so a new range shows within a second. */
static void own_step(void)
{
    struct setup *s = cur();
    struct cplx a, b;
    if (measure_at(app_f(own.point), app.with_s21, &a, &b) != 0) return;
    own.clipped |= sweep_clipped;
    int i = own.point;
    if (own.pass == 0) {
        s11[i] = (struct fcplx){(float)a.re, (float)a.im};
        s21[i] = (struct fcplx){(float)b.re, (float)b.im};
        for (int k = 1; k < own.stride && i; k++) {
            int from = i - own.stride;
            float t = (float)k / (float)own.stride;
            s11[from + k] = (struct fcplx){s11[from].re + (s11[i].re - s11[from].re) * t, s11[from].im + (s11[i].im - s11[from].im) * t};
            s21[from + k] = (struct fcplx){s21[from].re + (s21[i].re - s21[from].re) * t, s21[from].im + (s21[i].im - s21[from].im) * t};
        }
        own.point += own.stride;
    } else {
        int parts = own.pass < s->avg ? own.pass : s->avg;
        mix(&s11[i], a, parts);
        if (app.with_s21) mix(&s21[i], b, parts);
        own.point++;
    }
    if (own.point < s->n) return;
    own.point = 0;
    app.have = true;
    app.full = own.pass > 0 || own.stride == 1;
    if (own.pass < 100) own.pass++;
    app.clipped = own.clipped;
    own.clipped = false;
    tools_update();
    app.data_gen++;
    app.dirty = true;
    if (app.view == V_ZO) zo_check();
}

bool app_progress(int *percent)
{
    if (app.sheet || !(app.view <= V_PART || app.view == V_ZO) || !app.running) return false;
    *percent = 100 * own.point / cur()->n;
    return true;
}

/* The loss of the cable at a band's middle: half the return loss over 21 points 3 % wide, the median. */
static struct { int band, point; float v[21]; } job = {.band = -1};

static bool cable_good(void) { return app.have && cab.end >= 0 && cab.fault < 0 && !cab.far; }

static int next_loss(void)
{
    if (app.tool != T_CABLE || !cable_good()) return -1;
    if (app.view == V_LOSS) {
        for (int i = 0; i < 14; i++)
            if (app.loss[i] < 0) return i;
        return -1;
    }
    if (app.view != V_CABLE) return -1;
    return app.loss[5] < 0 ? 5 : app.loss[11] < 0 ? 11 : -1;
}

static bool loss_step(void)
{
    if (job.band < 0) {
        /* Between two sweeps, not in the middle of one. */
        if ((own.point && app.view != V_LOSS) || !app.full || (job.band = next_loss()) < 0) return false;
        job.point = 0;
    }
    double mid = bands[job.band].a / 2.0 + bands[job.band].b / 2.0, f = mid * (.985 + .03 * job.point / 20);
    struct cplx a, b;
    int cal = app.cal;
    app.cal = cal_for((uint32_t)(mid * .985), (uint32_t)(mid * 1.015), true);
    measure_at((uint32_t)f, false, &a, &b);
    app.cal = cal;
    float v = -g_db((struct fcplx){(float)a.re, (float)a.im}) / 2;
    int k = job.point++;
    for (; k > 0 && job.v[k - 1] > v; k--) job.v[k] = job.v[k - 1];
    job.v[k] = v;
    if (job.point == 21) {
        app.loss[job.band] = job.v[10] > 0 ? job.v[10] : 0;
        job.band = -1;
        app.dirty = true;
    }
    return true;
}

static void scan_step(void)
{
    const struct band *b = &bands[app.scan.band];
    uint32_t f = sweep_frequency(b->a, b->b, 31, app.scan.point);
    struct cplx p, q;
    int was = app.cal;
    app.cal = cal_for(b->a, b->b, false);
    if (measure_at(f, false, &p, &q) == 0) {
        float v = g_swr((struct fcplx){(float)p.re, (float)p.im});
        if (!app.scan.point || v < app.scan.best[app.scan.band]) app.scan.best[app.scan.band] = v;
    }
    app.cal = was;
    if (++app.scan.point < 31) return;
    app.scan.point = 0;
    app.scan.band++;
    app.scan.done = app.scan.band == 10;
    app.dirty = true;
}

/* ---- moving about ---- */

static void go(enum view v)
{
    if (v == V_CAL && app.view != V_CAL) app.back = app.view;
    app.view = (uint8_t)v;
    app.sheet = SH_NONE;
    app.focus = v <= V_PART ? -1 : v == V_HOME ? 1 : 0;
    app.c.error = 0;
    app.dirty = true;
}

static void use(enum tool t)
{
    app.tool = (uint8_t)t;
    job.band = -1;
}

static void range(uint32_t a, uint32_t b)
{
    struct setup *s = cur();
    s->a = a;
    s->b = b;
    s->compare = 0;
    for (int i = 0; i < 4; i++) {
        struct marker *m = &s->mk[i];
        if (!m->follow && (m->f < a || m->f > b)) m->f = i ? a + (uint32_t)((double)(b - a) * (i + 1) / 6) : (uint32_t)(((double)a + b) / 2);
    }
    restart();
}

static void set_band(int i)
{
    const struct band *b = &bands[i];
    app.k.band = (uint8_t)i;
    uint32_t w = (b->b - b->a) / 2, least = b->a / 250;
    if (w < least) w = least;
    cur()->mk[0].f = b->a / 2 + b->b / 2;
    range(b->a - w, b->b + w);
}

static const char *set_frequency(int k, double f)
{
    struct setup *s = cur();
    const bool bad = f < ENGINE_MIN_HZ || f > ENGINE_MAX_HZ;
    static const char *const limits = "Range is 50 kHz to " MODEL_MAX_TEXT;
    if (k == K_SPAN) {
        double c = ((double)s->a + s->b) / 2;
        if (f < 1000 || c - f / 2 < ENGINE_MIN_HZ || c + f / 2 > ENGINE_MAX_HZ) return "That span does not fit here";
        range((uint32_t)(c - f / 2), (uint32_t)(c + f / 2));
        return 0;
    }
    if (bad) return limits;
    uint32_t v = (uint32_t)(f + .5);
    if (k == K_PASS_A || k == K_PASS_B) {
        if (k == K_PASS_A ? v >= app.k.pass_b : v <= app.k.pass_a) return "From must be below To";
        *(k == K_PASS_A ? &app.k.pass_a : &app.k.pass_b) = v;
        if (app.have) tools_update();
        return 0;
    }
    if (k == K_START) {
        if (v >= s->b) return "Start must be below stop";
        range(v, s->b);
    } else if (k == K_STOP) {
        if (v <= s->a) return "Stop must be above start";
        range(s->a, v);
    } else if (k == K_CENTER) {
        double w = (s->b - s->a) / 2.0;
        if (f - ENGINE_MIN_HZ < w) w = f - ENGINE_MIN_HZ;
        if (ENGINE_MAX_HZ - f < w) w = ENGINE_MAX_HZ - f;
        if (w < 500) return "Too close to the limit";
        range((uint32_t)(f - w), (uint32_t)(f + w));
    } else {
        if (v < s->a || v > s->b) return "Outside the current sweep";
        s->mk[k - K_M1] = (struct marker){v, 1, 0};
        if (app.have) tools_update();
        app.data_gen++;
    }
    return 0;
}

static double typed(void)
{
    double v = 0, scale = 1;
    bool point = false;
    for (const char *p = app.digits; *p; p++) {
        if (*p == '.') point = true;
        else if (point) v += (*p - '0') * (scale /= 10);
        else v = v * 10 + (*p - '0');
    }
    return v;
}

/* unit: 0 GHz, 1 MHz, 2 kHz for a frequency; 0 m, 1 ft for a length; 0 for a factor. */
static void enter(int unit)
{
    int k = app.sheet_arg;
    double v = typed();
    if (v <= 0) {
        app.key_error = "Enter a number first";
        return;
    }
    if (k == K_LENGTH) {
        double m = unit ? v / 3.28084 : v;
        if (m < .5 || m > 300) {
            app.key_error = "Use 0.5 to 300 m";
            return;
        }
        app.zo.length = (float)m;
        app.sheet = SH_NONE;
        app.focus = 0;
        return;
    }
    if (k == K_VF) {
        if (v < .4 || v > 1) {
            app.key_error = "Use 0.40 to 1.00";
            return;
        }
        app.k.custom_vf = (float)v;
        app.k.coax = COAXES - 1;
        cur()->compare = 0;
        app_do(A_CLOSE, 0);
        restart();
        return;
    }
    app.key_error = set_frequency(k, v * (unit == 0 ? 1e9 : unit == 1 ? 1e6 : 1e3));
    if (!app.key_error) app_do(A_CLOSE, 0);
}

/* ---- saving and comparing ---- */

void app_describe(struct saved *q)
{
    static const char *const names[TOOLS] = {"", "Full VNA", "", "Filter", "Component"};
    char t[24], v[24];
    q->tool = app.tool;
    q->band = app.k.band;
    q->coax = app.k.coax;
    q->range = app.k.cable_range;
    q->pad = app.k.pad;
    q->fixture = app.k.fixture;
    if (app.tool == T_ANT) fmt(q->title, "%s antenna", bands[app.k.band].name);
    else if (app.tool == T_CABLE) fmt(q->title, "%s cable", coaxes[app.k.coax].name);
    else strcpy(q->title, names[app.tool]);
    if (app.tool == T_CABLE) {
        if (cab.end >= 0 && !cab.far) {
            length_text(t, cab.top[cab.end].x);
            fmt(q->result, "%s at %s", cab.top[cab.end].open ? "Open" : "Short", t);
        } else {
            strcpy(q->result, "No end found");
        }
    } else if (app.tool == T_FILTER) {
        fmt(q->result, "Peak S21 %.1f dB", (double)fil.peak);
    } else if (app.tool == T_PART) {
        fmt(q->result, "%s %s", prt.kind ? prt.text : "Nothing fitted", prt.unit);
    } else {
        swr_text(v, ant.best);
        fmt(q->result, "Best SWR %s", v);
    }
}

static void save(void)
{
    struct saved s;
    memset(&s, 0, sizeof s);
    app_describe(&s);
    app_toast("Saving…");
    app_draw();
    const char *why = saved_write(&s);
    if (why) {
        app_toast(why);
        return;
    }
    char b[64];
    fmt(b, "Saved: %s %d", s.title, s.number);
    app_toast(b);
}

/* The newest saved sweep of this tool and range, drawn dotted. */
static void compare(void)
{
    struct setup *s = cur();
    if (s->compare) {
        s->compare = 0;
        app.data_gen++;
        return;
    }
    struct saved list[5];
    int n = saved_list(list, 5);
    for (int i = 0; i < n; i++) {
        const struct saved *q = &list[i];
        if (q->tool != app.tool || q->a != s->a || q->b != s->b || (app.tool == T_PART && q->fixture != app.k.fixture)) continue;
        if (app.tool == T_CABLE && q->coax != app.k.coax) continue;
        if (!saved_load(q->number)) break;
        s->compare = q->number;
        app.data_gen++;
        char b[64];
        fmt(b, "Dotted line: %s %d", q->title, q->number);
        app_toast(b);
        return;
    }
    app_toast("Save a sweep of this range first");
}

static void load(uint16_t number)
{
    struct saved q;
    if (!saved_read(number, &q) || !saved_load(number)) {
        app_toast("That file can't be read");
        return;
    }
    use((enum tool)q.tool);
    struct setup *s = cur();
    s->n = q.n;
    if (q.tool == T_CABLE) {
        if (q.range >= 25 && q.range <= 150) app.k.cable_range = q.range;
        app.k.coax = q.coax;
        if (app.k.cursor > q.range) app.k.cursor = q.range;
    } else {
        if (q.tool == T_ANT) app.k.band = q.band;
        if (q.tool == T_FILTER) app.k.pad = q.pad;
        if (q.tool == T_PART) app.k.fixture = q.fixture;
        range(q.a, q.b);
    }
    s->compare = number;
    go((enum view)q.tool);
    restart();
    char b[64];
    fmt(b, "Dotted line: %s %d", q.title, number);
    app_toast(b);
}

/* ---- Z0 and velocity factor: the cable's input impedance, open and then shorted ---- */

#define ZO_POINTS 51
static float zo_open[ZO_POINTS][2];
static float zo_z0;
float app_zo_z0(void) { return zo_z0; }

static void zo_check(void)
{
    if (!app.zo.wait || !app.full) return;
    app.zo.wait = false;
    app.zo.error = 0;
    bool want_open = !app.zo.open_done;
    if (cab.end < 0) app.zo.error = "No far end found. Is the cable on Port 1?";
    else if (cab.far) app.zo.error = "The cable is longer than the range on the graph. Choose a longer range.";
    else if (cab.fault >= 0) app.zo.error = "There is a fault in this cable. Repair it first.";
    else if (cab.top[cab.end].open != want_open)
        app.zo.error = want_open ? "That reads like a shorted end. Open it and measure again."
                                 : "That reads like an open end. Short it and measure again.";
    if (app.zo.error) return;
    if (want_open) {
        for (int i = 0; i < ZO_POINTS; i++) {
            struct fcplx z = g_z(s11[i * 4 < 201 ? i * 4 : 200]);
            zo_open[i][0] = z.re;
            zo_open[i][1] = z.im;
        }
        app.zo.x = cab.top[cab.end].x / cable_vf();
        app.zo.open_done = true;
        return;
    }
    /* Z0 = sqrt(Z open x Z short), the median over the sweep. */
    float v[ZO_POINTS];
    for (int i = 0; i < ZO_POINTS; i++) {
        float m = sqrtf(c_mag(g_z(s11[i * 4])) * c_mag((struct fcplx){zo_open[i][0], zo_open[i][1]}));
        int k = i;
        for (; k > 0 && v[k - 1] > m; k--) v[k] = v[k - 1];
        v[k] = m;
    }
    zo_z0 = v[ZO_POINTS / 2];
    app.zo.short_done = true;
}

/* ---- the calibration wizard ---- */

static void cal_open_wizard(int r)
{
    app.c.all = r == CAL_RANGES;  /* every fixed range with each part */
    if (app.c.all) r = 0;
    struct cal_range c = cal_range(r);
    app.c.range = r;
    app.c.a = r == CAL_THIS ? cur()->a : c.start;
    app.c.b = r == CAL_THIS ? cur()->b : c.stop;
    app.c.replaces = false;
    app.c.error = app.c.all ? cal_all_new(&app.c.replaces) : cal_new(r, app.c.a, app.c.b, CAL_MAX_POINTS);
    if (app.c.error) {
        app_toast(app.c.error);
        return;
    }
    app.c.active = true;
    app.c.step = 0;
    app.c.ask = app.c.done = app.c.warn = app.c.busy = false;
    app.focus = -1;
}

static void cal_measure(void)
{
    if (app.c.all) cal_all_select(app.c.range);
    cal_begin((enum cal_standard)app.c.step, sweep_averaging() > 4 ? sweep_averaging() : 4);
    app.c.busy = true;
}

/* How many ranges the part at hand is measured over: Cable tests has no use for S21. */
int app_cal_ranges(void) { return !app.c.all ? 1 : app.c.step < 3 ? CAL_THIS : CAL_THIS - 1; }

static void cal_next(void)
{
    app.c.warn = false;
    if (app.c.all) {
        if (++app.c.range < app_cal_ranges()) {
            cal_measure();
            return;
        }
        app.c.range = 0;
    }
    app.c.step++;
    if (app.c.step == 3 && MODEL_S21) app.c.ask = true;
    if (app.c.step == (MODEL_S21 ? 5 : 3)) app_do(A_CAL_FINISH, 0);
}

static void cal_poll(void)
{
    int r = cal_step();
    if (r == 0) return;
    app.c.busy = false;
    app.dirty = true;
    if (r < 0) app.c.error = cal_error();
    else if (cal_unlikely() && !app.c.accept) app.c.warn = true;
    else cal_next();
}

/* ---- what the buttons do ---- */

static void cycle(uint8_t *v, const uint8_t *list, int n)
{
    for (int i = 0; i < n; i++)
        if (list[i] == *v) {
            *v = list[(i + 1) % n];
            return;
        }
    *v = list[0];
}

void app_do(enum action a, int arg)
{
    struct setup *s = cur();
    app.dirty = true;
    switch (a) {
    case A_NONE: break;
    case A_HOME: go(V_HOME); break;
    case A_TOOL:
        if (arg == T_FILTER && !MODEL_S21) {
            app_toast(PORT1_ONLY);
            break;
        }
        use((enum tool)arg);
        go((enum view)arg);
        app.running = true;
        restart();
        break;
    case A_SIMPLE:
        for (int i = 0; i < BANDS; i++)
            if (s->mk[0].f >= bands[i].a && s->mk[0].f <= bands[i].b) {
                app.k.band = (uint8_t)i;
                break;
            }
        go(V_ANT);
        restart();
        break;
    case A_EXPERT:
        go(V_VNA);
        restart();
        break;
    case A_CAL:
        go(V_CAL);
        app.c.active = false;
        break;
    case A_SAVED: go(V_SAVED); break;
    case A_SHEET:
        app.sheet = (uint8_t)arg;
        app.focus = 1;
        break;
    case A_CLOSE:
        app.sheet = SH_NONE;
        app.focus = app.view <= V_PART ? -1 : 0;
        break;
    case A_BACK:
        if (app.back <= V_PART) {
            go((enum view)app.back);
            restart();
        } else {
            go(V_HOME);
        }
        break;
    case A_THEME:
        app.k.theme = (uint8_t)arg;
        gfx_theme(arg);
        break;
    case A_BAND:
        app_do(A_CLOSE, 0);
        set_band(arg);
        break;
    case A_BAND_STEP: set_band((app.k.band + arg + BANDS) % BANDS); break;
    case A_OPEN_BAND:
        use(T_ANT);
        go(V_ANT);
        set_band(arg);
        break;
    case A_SMAX:
        app.k.smax = (uint8_t)((app.k.smax + 1) % 3);
        break;
    case A_SCAN:
        go(V_SCAN);
        memset(&app.scan, 0, sizeof app.scan);
        break;
    case A_SAVE: save(); break;
    case A_COMPARE:
        app_do(A_CLOSE, 0);
        compare();
        break;
    case A_LOAD: load((uint16_t)arg); break;
    case A_DELETE_ALL: {
        static uint32_t asked;
        if (!asked || engine_millis() - asked > 4000) {
            asked = engine_millis() | 1;
            app_toast("Tap again to delete every saved sweep");
            break;
        }
        asked = 0;
        for (int t = 0; t < TOOLS; t++) app.k.set[t].compare = 0;
        const char *why = saved_delete_all();
        app_toast(why ? why : "Deleted");
        app.focus = 0;
        break;
    }
    case A_KEYPAD:
        app.sheet = SH_KEYPAD;
        app.sheet_arg = (uint8_t)arg;
        app.digits[0] = 0;
        app.key_error = 0;
        app.focus = 1;
        break;
    case A_DIGIT: {
        size_t n = strlen(app.digits);
        app.key_error = 0;
        if (arg == 'C') app.digits[0] = 0;
        else if (arg == 'B') app.digits[n ? n - 1 : 0] = 0;
        else if (n < 10 && !(arg == '.' && strchr(app.digits, '.'))) {
            app.digits[n] = (char)arg;
            app.digits[n + 1] = 0;
        }
        break;
    }
    case A_UNIT: enter(arg); break;
    case A_CHIP:
        if (s->selected == arg || !s->tr[arg].on) app_do(A_SHEET, SH_TRACE);
        s->selected = (uint8_t)arg;
        break;
    case A_FORMAT: {
        bool had = app.with_s21;
        for (int i = 0; arg == F_SMITH && i < 4; i++)
            if (i != s->selected && s->tr[i].format == F_SMITH) s->tr[i] = (struct trace_set){s->tr[i].on, F_SWR, 0};
        s->tr[s->selected] = (struct trace_set){1, (uint8_t)arg, 0};
        app_do(A_CLOSE, 0);
        if (needs_s21() && !had) restart();
        break;
    }
    case A_TRACE_OFF: {
        bool had = app.with_s21;
        s->tr[s->selected].on = !s->tr[s->selected].on;
        app_do(A_CLOSE, 0);
        if (needs_s21() && !had) restart();
        break;
    }
    case A_SCALE: {
        struct trace_set *t = &s->tr[s->selected];
        for (int i = 0; i < 4 && (!t->on || t->format == F_SMITH); i++) t = &s->tr[i];
        t->scale = (uint8_t)((t->scale + 1) % formats[t->format].scales);
        break;
    }
    case A_ZOOM: {
        double c = s->mk[s->active].f, w = (double)(s->b - s->a) * (arg ? 2.5 : .4) / 2, lo = c - w, hi = c + w;
        if (w < 500) {
            app_toast("That is as close as it goes");
            break;
        }
        app_do(A_CLOSE, 0);
        range(lo < ENGINE_MIN_HZ ? ENGINE_MIN_HZ : (uint32_t)lo, hi > ENGINE_MAX_HZ ? ENGINE_MAX_HZ : (uint32_t)hi);
        break;
    }
    case A_RANGE: {
        static const uint32_t r[3][2] = {{1500000, 31000000}, {50000000, 450000000}, {ENGINE_MIN_HZ, ENGINE_MAX_HZ}};
        app_do(A_CLOSE, 0);
        range(r[arg][0], r[arg][1]);
        break;
    }
    case A_MARKER:
        s->active = (uint8_t)arg;
        s->mk[arg].on = 1;
        if (s->mk[arg].f < s->a || s->mk[arg].f > s->b) s->mk[arg].f = s->a / 2 + s->b / 2;
        break;
    case A_MARKER_ON: {
        struct marker *m = &s->mk[s->active];
        int n = 0;
        for (int i = 0; i < 4; i++) n += s->mk[i].on;
        if (m->on && n == 1) {
            app_toast("Keep at least one marker on");
            break;
        }
        m->on = !m->on;
        for (int i = 0; i < 4 && !s->mk[s->active].on; i++)
            if (s->mk[i].on) s->active = (uint8_t)i;
        break;
    }
    case A_MARKER_AUTO:
        s->mk[s->active].follow = !s->mk[s->active].follow;
        s->mk[s->active].on = 1;
        if (app.have) tools_update();
        break;
    case A_MARKER_CENTER: {
        const char *why = set_frequency(K_CENTER, s->mk[s->active].f);
        if (why) app_toast(why);
        else app_do(A_CLOSE, 0);
        break;
    }
    case A_POINTS:
        s->n = s->n < 101 ? 101 : s->n < 201 ? 201 : s->n < 401 ? 401 : s->n < SWEEP_MAX_POINTS ? SWEEP_MAX_POINTS : 51;
        restart();
        break;
    case A_AVERAGE:
        s->avg = s->avg == 1 ? 4 : s->avg == 4 ? 16 : 1;
        break;
    case A_RUN:
        app.running = !app.running;
        app_do(A_CLOSE, 0);
        break;
    case A_CABLE_RANGE:
        app.k.cable_range = app.k.cable_range == 25 ? 50 : app.k.cable_range == 50 ? 150 : 25;
        s->compare = 0;
        if (app.k.cursor > app.k.cable_range) app.k.cursor = app.k.cable_range;
        restart();
        break;
    case A_CABLE_UNIT: app.k.feet = !app.k.feet; break;
    case A_COAX:
        app.k.coax = (uint8_t)arg;
        s->compare = 0;
        app_do(A_CLOSE, 0);
        restart();
        break;
    case A_LOSS: go(V_LOSS); break;
    case A_ZO: go(V_ZO); break;
    case A_CABLE_BACK:
        go(V_CABLE);
        break;
    case A_ZO_RESET: memset(&app.zo, 0, sizeof app.zo); break;
    case A_ZO_MEASURE:
        app.zo.wait = true;
        app.zo.error = 0;
        app.running = true;
        restart();
        break;
    case A_ZO_USE: {
        if (app.zo.x <= 0 || app.zo.length <= 0) break;
        float v = app.zo.length / app.zo.x;
        if (v < .4f || v > 1) {
            app_toast("That factor can't be right. Check the length.");
            break;
        }
        app.k.custom_vf = v;
        app.k.coax = COAXES - 1;
        s->compare = 0;
        go(V_CABLE);
        restart();
        char b[48];
        fmt(b, "Custom VF set to %.3f", (double)v);
        app_toast(b);
        break;
    }
    case A_LIMITS_ON: app.k.limits_on = !app.k.limits_on; break;
    case A_LIMIT_LOSS: {
        static const uint8_t l[] = {1, 2, 3, 6, 12};
        cycle(&app.k.loss_half_db, l, 5);
        if (app.have) tools_update();
        break;
    }
    case A_LIMIT_REJ: {
        static const uint8_t l[] = {20, 30, 40, 50, 60};
        cycle(&app.k.rejection, l, 5);
        if (app.have) tools_update();
        break;
    }
    case A_PAD: {
        static const uint8_t l[] = {0, 10, 20, 30};
        cycle(&app.k.pad, l, 4);
        zero_clear();
        s->compare = 0;
        if (app.have) tools_update();
        app.data_gen++;
        break;
    }
    case A_ZERO:
        if (zero_on()) {
            zero_clear();
            app_toast("Zero cleared");
        } else if (!app.full) {
            app_toast("Wait for a whole sweep first");
        } else {
            app_toast(zero_set() ? "Zeroed on the through cable" : "Join the ports with a through cable first");
        }
        if (app.have) tools_update();
        app.data_gen++;
        break;
    case A_FIXTURE:
        if (!MODEL_S21) {
            app_toast(PORT1_ONLY);
            break;
        }
        app.k.fixture = !app.k.fixture;
        s->compare = 0;
        restart();
        break;
    case A_PART_VIEW: app.k.part_view = (uint8_t)((app.k.part_view + 1) % 3); break;
    case A_CAL_START: cal_open_wizard(arg); break;
    case A_CAL_CANCEL:
        cal_abandon();
        app.c.active = app.c.busy = false;
        app.focus = 0;
        break;
    case A_CAL_REDO:
        cal_abandon_step();
        app.c.busy = app.c.warn = false;
        if (app.c.step) app.c.step--;
        if (app.c.all) app.c.range = 0;
        break;
    case A_CAL_MEASURE:
        if (app.c.busy) break;
        app.c.warn = false;
        app.c.error = 0;
        app.c.accept = false;
        app.have = false;
        if (app.c.all) app.c.range = 0;
        cal_measure();
        break;
    case A_CAL_USE:
        app.c.accept = true;  /* for the ranges still to come with this part */
        cal_next();
        break;
    case A_CAL_SKIP:  /* isolation: S21 does without, but for very weak signals */
        if (app.c.busy || app.c.step != CAL_ISOLN) break;
        cal_forget(CAL_ISOLN);
        app.c.warn = false;
        app_do(A_CAL_FINISH, 0);
        break;
    case A_CAL_MORE: app.c.ask = false; break;
    case A_CAL_FINISH:
        app.c.ask = false;
        app.c.missing = 0;
        if (app.c.all) {
            /* Each on its own: one that can't be solved doesn't cost the others. */
            const char *why = 0;
            for (int r = 0; r < CAL_THIS; r++) {
                cal_all_select(r);
                const char *w = cal_finish();
                if (w) app.c.missing |= (uint8_t)(1u << r), why = w;
            }
            app.c.error = app.c.missing == (1u << CAL_THIS) - 1 ? why : 0;
            app.c.range = 0;
        } else {
            app.c.error = cal_finish();
        }
        if (app.c.error) {
            app.c.step = 2;
            app_toast(app.c.error);
        } else {
            app.c.done = true;
        }
        break;
    case A_CAL_DONE:
        app.c.active = false;
        app_do(A_BACK, 0);
        break;
    case A_HARDWARE: go(V_HARDWARE); break;
    case A_TOUCH_SETUP: go(V_TOUCH); break;
    case A_BRIGHTNESS:
        app.k.brightness = (uint8_t)(app.k.brightness >= 100 ? 25 : app.k.brightness >= 70 ? 100 : app.k.brightness >= 45 ? 70 : 45);
        engine_backlight(app.k.brightness / 100.0);
        break;
    case A_BEEP: app.k.beep = !app.k.beep; break;
#ifdef BOARD_H4
    case A_GENERATOR:
        app.k.generator = (uint8_t)((app.k.generator + 1) % GENERATORS);
        engine_generator(app.k.generator);
        restart();
        break;
#else
    case A_GENERATOR: break;
#endif
#if MODEL_UPDATE_MODE
    case A_DFU:
        app_toast("Update mode: the display stays as it is. Switch off and on to leave it.");
        app_draw();
        engine_dfu();
        break;
#else
    case A_DFU: break;
#endif
#ifdef MODEL_TURNED
    case A_TURN:
        turn(&app.k);
        cross_at = 0;                                /* those touched before were elsewhere */
        engine_screen_turn(app.k.turned);
        gfx_invalidate();
        break;
#else
    case A_TURN: break;
#endif
    }
}

/* ---- the three keys ---- */

static int focusable(int i) { return i >= 0 && i < button_count && !(buttons[i].flags & B_OFF); }

static int step_focus(int from, int d)
{
    for (int k = 0; k < focus_count; k++) {
        from = (from + d + focus_count) % focus_count;
        if (focusable(from)) return from;
    }
    return from;
}

static void move_marker(int d)
{
    if (app.view == V_CABLE) {
        float c = app.k.cursor + (float)d * app.k.cable_range / 250;
        app.k.cursor = c < 0 ? 0 : c > app.k.cable_range ? app.k.cable_range : c;
        return;
    }
    struct marker *m = &cur()->mk[app.view == V_VNA ? cur()->active : 0];
    int i = app_near(m->f) + d;
    m->follow = 0;
    m->f = app_f(i < 0 ? 0 : i > cur()->n - 1 ? cur()->n - 1 : i);
    if (app.tool == T_PART && app.have) tools_update();
}

void app_key(enum key k)
{
    app.keyed = true;
    app.dirty = true;
    if (app.view == V_TOUCH) {  /* out of the crosses without a working panel */
#ifdef MODEL_TURNED
        if (k == KEY_LEFT || k == KEY_RIGHT) app_do(A_TURN, 0);
#endif
        if (k == KEY_OK || k == KEY_BACK) go(V_HOME);
        return;
    }
    if (k == KEY_BACK) {
        if (app.sheet) app_do(A_CLOSE, 0);
        else if (on_chart() && app.focus >= 0) app.focus = -1;
        else if (app.view == V_CAL && app.c.active) app_do(app.c.done ? A_CAL_DONE : A_CAL_CANCEL, 0);
        else if (app.view == V_CAL) app_do(A_BACK, 0);
        else if (app.view == V_SCAN) app_do(A_TOOL, T_ANT);
        else if (app.view == V_LOSS || app.view == V_ZO) app_do(A_CABLE_BACK, 0);
        else go(V_HOME);
        return;
    }
    if (k == KEY_OK) {
        if (app.focus < 0 || !focusable(app.focus)) {
            /* Into the bottom bar; on the other screens its highlighted button acts at once. */
            int first = -1;
            for (int i = 0; i < focus_count && first < 0; i++)
                if (focusable(i) && (buttons[i].flags & B_BAR) && (on_chart() || (buttons[i].flags & B_HI))) first = i;
            for (int i = 0; i < focus_count && first < 0; i++)
                if (focusable(i)) first = i;
            app.focus = (int8_t)first;
            if (on_chart() || first < 0) return;
        }
        struct button b = buttons[app.focus];
        app_do((enum action)b.act, b.arg);
        return;
    }
    int d = k == KEY_LEFT ? -1 : 1;
    if (on_chart() && app.focus < 0) move_marker(d);
    else app.focus = (int8_t)step_focus(app.focus < 0 ? (d > 0 ? -1 : 0) : app.focus, d);
}

static void keys_poll(uint32_t now)
{
    static uint32_t next, since, repeat;
    static uint8_t last, stable;
    static bool held;
    if ((int32_t)(now - next) < 0) return;
    next = now + 10;
    uint8_t b = engine_buttons();
    if (b == last && b != stable) {
        uint8_t down = (uint8_t)(b & ~stable), up = (uint8_t)(stable & ~b);
        stable = b;
        since = now;
        repeat = now + 500;
        if (down & ENGINE_KEY_LEFT) app_key(KEY_LEFT);
        else if (down & ENGINE_KEY_RIGHT) app_key(KEY_RIGHT);
        if (down & ENGINE_KEY_MIDDLE) held = false;
        if ((up & ENGINE_KEY_MIDDLE) && !held) app_key(KEY_OK);
    } else if (b == stable && b) {
        if ((b & ENGINE_KEY_MIDDLE) && !held && now - since >= 500) {
            held = true;
            app_key(KEY_BACK);
        } else if ((b == ENGINE_KEY_LEFT || b == ENGINE_KEY_RIGHT) && app.view != V_TOUCH && (int32_t)(now - repeat) >= 0) {
            repeat = now + 70;
            enum key k = b == ENGINE_KEY_LEFT ? KEY_LEFT : KEY_RIGHT;
            app_key(k);
            if (on_chart() && app.focus < 0 && now - since > 2000) {
                app_key(k);
                app_key(k);
                app_key(k);
            }
        }
    }
    last = b;
}

/* ---- touch ---- */

static uint32_t beep_until;
static void click(void)
{
    if (!app.k.beep) return;
    engine_beep(true);
    beep_until = engine_millis() + 15;
}

static int button_at(int x, int y)
{
    for (int i = button_count - 1; i >= 0; i--)
        if (x >= buttons[i].x && x < buttons[i].x + buttons[i].w && y >= buttons[i].y && y < buttons[i].y + buttons[i].h) return i;
    return -1;
}

void app_drag(int x, int y)
{
    float q;
    if (!on_chart() || !view_plot(x, y, &q)) return;
    q = q < 0 ? 0 : q > 1 ? 1 : q;
    app.dirty = true;
    if (app.view == V_CABLE) {
        app.k.cursor = q * app.k.cable_range;
        return;
    }
    struct marker *m = &cur()->mk[app.view == V_VNA ? cur()->active : 0];
    m->follow = 0;
    m->f = app_f(app_near(cur()->a + (uint32_t)((double)(cur()->b - cur()->a) * (double)q)));
    if (app.tool == T_PART && app.have) tools_update();
}

static void unkey(void)
{
    if (app.keyed && on_chart()) app.focus = -1;
    app.keyed = false;
    app.dirty = true;
}

void app_tap(int x, int y)
{
    unkey();
    int i = button_at(x, y);
    if (i >= 0) {
        if (!focusable(i)) return;
        struct button b = buttons[i];
        app.focus = (int8_t)i;
        app_do((enum action)b.act, b.arg);
        if (on_chart()) app.focus = -1;
    } else {
        app_drag(x, y);
    }
}

/* The four crosses: the first three give the panel's equation, the fourth checks it. */
static const int16_t cross[4][2] = {{80, 80}, {720, 80}, {80, 400}, {720, 400}};
static uint16_t cross_raw[4][2];
int app_cross(void) { return cross_at; }

static void touch_solve(void)
{
    int64_t x[3], y[3], d;
    for (int i = 0; i < 3; i++) {
        x[i] = cross_raw[i][0];
        y[i] = cross_raw[i][1];
    }
    d = (x[0] - x[2]) * (y[1] - y[2]) - (x[1] - x[2]) * (y[0] - y[2]);
    cross_at = 0;
    if (d > -10000 && d < 10000) {
        app_toast("Those taps were too close together. Once more.");
        return;
    }
    int32_t c[6];
    int at[4][2];                                    /* where the crosses are on the display */
    for (int i = 0; i < 4; i++) {
        at[i][0] = cross[i][0];
        at[i][1] = cross[i][1];
        gfx_to_screen(&at[i][0], &at[i][1]);
    }
    for (int k = 0; k < 2; k++) {
        int64_t u[3] = {at[0][k], at[1][k], at[2][k]};
        int64_t p = ((u[0] - u[2]) * (y[1] - y[2]) - (u[1] - u[2]) * (y[0] - y[2])) * 65536 / d;
        int64_t q = ((x[0] - x[2]) * (u[1] - u[2]) - (x[1] - x[2]) * (u[0] - u[2])) * 65536 / d;
        c[3 * k] = (int32_t)p;
        c[3 * k + 1] = (int32_t)q;
        c[3 * k + 2] = (int32_t)(u[0] * 65536 - p * x[0] - q * y[0]);
    }
    int32_t ex = (int32_t)(((int64_t)c[0] * cross_raw[3][0] + (int64_t)c[1] * cross_raw[3][1] + c[2]) >> 16) - at[3][0];
    int32_t ey = (int32_t)(((int64_t)c[3] * cross_raw[3][0] + (int64_t)c[4] * cross_raw[3][1] + c[5]) >> 16) - at[3][1];
    if ((int64_t)ex * ex + (int64_t)ey * ey > (SCREEN_W == GFX_W ? 25 * 25 : 15 * 15)) {
        app_toast("The last cross did not line up. Once more.");
        return;
    }
    memcpy(app.k.touch, c, sizeof c);
    app.k.touch_ok = 1;
    const char *why = app_save_settings();
    go(V_HOME);
    app_toast(why ? why : "Touch panel set up");
}

static void touch_poll(uint32_t now)
{
    static uint32_t next;
    static int downs, ups, x, y, button = -1;
    static bool down, dragging;
    uint16_t rx, ry;
    if ((int32_t)(now - next) < 0) return;
    next = now + 8;
    if (beep_until && (int32_t)(now - beep_until) >= 0) {
        engine_beep(false);
        beep_until = 0;
    }
    if (engine_touch(&rx, &ry)) {
        ups = 0;
        if (++downs < 2) return;
        const int32_t *c = app.k.touch;
        x = (int)(((int64_t)c[0] * rx + (int64_t)c[1] * ry + c[2]) >> 16);
        y = (int)(((int64_t)c[3] * rx + (int64_t)c[4] * ry + c[5]) >> 16);
        gfx_from_screen(&x, &y);
        if (!down) {
            down = true;
            if (app.view == V_TOUCH) {
                cross_raw[cross_at][0] = rx;
                cross_raw[cross_at][1] = ry;
                click();
                return;
            }
            unkey();
            button = button_at(x, y);
            if (button >= 0 && !focusable(button)) button = -1;
            dragging = button < 0;
            app.pressed = (int8_t)button;
            if (button >= 0) click();
        }
        if (app.view == V_TOUCH) {
            /* The latest reading while the finger rests is the best one. */
            cross_raw[cross_at][0] = (uint16_t)((cross_raw[cross_at][0] * 3 + rx) / 4);
            cross_raw[cross_at][1] = (uint16_t)((cross_raw[cross_at][1] * 3 + ry) / 4);
        } else if (dragging) {
            app_drag(x, y);
        } else {
            int8_t over = (int8_t)(button_at(x, y) == button ? button : -1);
            if (over != app.pressed) app.dirty = true;
            app.pressed = over;
        }
        return;
    }
    downs = 0;
    if (!down || ++ups < 3) return;
    down = false;
    if (app.view == V_TOUCH) {
        app.dirty = true;
        if (++cross_at == 4) touch_solve();
        return;
    }
    int hit = app.pressed;
    app.pressed = -1;
    app.dirty = true;
    if (!dragging && hit >= 0 && hit < button_count) {
        struct button b = buttons[hit];
        app.focus = (int8_t)hit;
        app_do((enum action)b.act, b.arg);
        if (on_chart()) app.focus = -1;
    }
}

/* ---- a host on USB ---- */

static uint32_t host_last;
static bool host_seen, host_sweeping;

void app_host_byte(uint32_t now)
{
    host_last = now;
    host_seen = true;
}

static bool host_busy(uint32_t now) { return host_seen && !host_sweeping && now - host_last < HOST_IDLE_MS; }

/* The sweep in memory is the host's, of a kind the screen doesn't show (a few points, one frequency). */
static bool host_holds;

bool app_host_range(uint32_t a, uint32_t b, uint16_t n)
{
    if (app.c.busy) return false;
    sweep_set(a, b, n);
    host_holds = n < SWEEP_MIN_POINTS || b - a < n;
    if (host_holds) {
        app_host_spoiled();
        host_sweeping = false;
        return true;
    }
    if (app.view != V_VNA || app.tool != T_VNA) {
        use(T_VNA);
        go(V_VNA);
    }
    struct setup *s = cur();
    if (s->a != a || s->b != b || s->n != n) {
        s->n = n;
        range(a, b);
    }
    app.with_s21 = true;
    host_sweeping = true;  /* it asked for this range: measured at once, not after the host's silence */
    return true;
}

void app_host_swept(bool with_s21, int cal)
{
    host_sweeping = false;
    if (host_holds) return;
    app.cal = cal;
    app.have = app.full = true;
    app.with_s21 = with_s21;
    app.clipped = false;
    own.point = 0;
    own.pass = 1;
    tools_update();
    app.data_gen++;
    app.dirty = true;
}

/* s11[] and s21[] hold something else now: the screen's sweep starts over when it is its turn. */
void app_host_spoiled(void)
{
    app.have = app.full = false;
    own.point = own.pass = 0;
    app.data_gen++;
    app.dirty = true;
}

void app_changed(void)
{
    if (app.tool == T_VNA && app.view == V_VNA && needs_s21() && !app.with_s21) restart();
    if (app.tool == T_VNA && app.have) tools_update();
    app.data_gen++;
    app.dirty = true;
}

void app_host_run(bool run)
{
    app.running = run;
    if (run) host_sweeping = true;
    app.dirty = true;
}

void app_host_data(void)
{
    if (host_holds || app.full || app.c.busy || app.view > V_PART) return;
    for (uint32_t k = 0; k < 3u * SWEEP_MAX_POINTS && !app.full && !engine_stop_requested(); k++) own_step();
}

bool app_host_tick(void)
{
    static uint32_t next;
    uint32_t now = engine_millis();
    if ((int32_t)(now - next) < 0) return false;
    next = now + 10;
    return (engine_buttons() & ENGINE_KEY_MIDDLE) != 0;
}

void app_updating(uint32_t done, uint32_t size)
{
    int percent = size ? (int)(done * 100 / size) : 0;
    if (done && percent == app.updating) return;
    app.updating = (int8_t)percent;
    app_draw();
}

void app_update_ended(const char *why)
{
    app.updating = -1;
    app_toast(why ? why : "Update received. Restart to install it.");
}

/* ---- battery ---- */

int app_battery(void)
{
    static uint32_t next;
    static int percent = -1, smooth;
    uint32_t now = engine_millis();
    if (percent >= 0 && (int32_t)(now - next) < 0) return percent;
    next = now + 5000;
    int mv = (int)engine_battery_mv();
    smooth = smooth ? (smooth * 3 + mv) / 4 : mv;
    static const int16_t t[][2] = {{3300, 0}, {3600, 10}, {3700, 25}, {3780, 45}, {3870, 60}, {3990, 80}, {4150, 100}};
    percent = smooth <= t[0][0] ? 0 : 100;
    for (int i = 0; i < 6; i++)
        if (smooth > t[i][0] && smooth <= t[i + 1][0])
            percent = t[i][1] + (smooth - t[i][0]) * (t[i + 1][1] - t[i][1]) / (t[i + 1][0] - t[i][0]);
    return percent;
}

/* ---- the loop ---- */

void app_init(void)
{
    memset(&app, 0, sizeof app);
    app.focus = app.pressed = app.updating = -1;
    app.running = true;
    if (!settings_load(&app.k, sizeof app.k, SETTINGS_VERSION) || !sane(&app.k)) defaults(&app.k);
    kept = fingerprint();
    cal_init();
    gfx_theme(app.k.theme);
#ifdef BOARD_H4
    engine_generator(app.k.generator);
#endif
#ifdef MODEL_TURNED
    engine_screen_turn(app.k.turned);
#endif
    engine_backlight(app.k.brightness / 100.0);
    cross_at = 0;
    use(T_ANT);
    restart();
    go(app.k.touch_ok ? V_HOME : V_TOUCH);
}

void app_draw(void)
{
    gfx_begin();
    view_draw();
    gfx_end();
    app.dirty = false;
}

void app_poll(uint32_t now)
{
    static uint32_t next_frame, next_progress;
    static uint32_t cal_seen;
    touch_poll(now);
    keys_poll(now);
    if (app.toast && (int32_t)(now - app.toast_until) >= 0) {
        app.toast = 0;
        app.dirty = true;
    }
    if (cal_generation() != cal_seen) {
        cal_seen = cal_generation();
        if (app.view <= V_PART) restart();
        app.dirty = true;
    }
    if (app.c.busy) {
        cal_poll();
    } else if (!host_busy(now)) {
        if (host_seen && !host_sweeping) {
            /* The host has gone quiet: the screen's own work goes on, calibrated. */
            host_seen = false;
            if (host_holds) {
                host_holds = false;
                if (app.view <= V_PART) restart();
            }
            if (!cal_enabled()) {
                cal_host_reset(false);
                if (app.view <= V_PART) restart();
            }
        }
        if (app.view == V_SCAN) {
            if (!app.scan.done) scan_step();
        } else if (app.view <= V_PART || app.view == V_LOSS || app.view == V_ZO) {
            if (!loss_step() && (app.running || !app.have) && app.view != V_LOSS) own_step();
        }
        if (host_sweeping && app.full) host_sweeping = false;
    }
    if ((int32_t)(now - next_progress) >= 0) {
        next_progress = now + (app.view == V_HARDWARE ? 250 : 400);
        int p;
        if (app.c.busy || app.view == V_HARDWARE || app_progress(&p)) app.dirty = true;
        app_battery();
    }
    if (app.dirty && (int32_t)(now - next_frame) >= 0) {
        app_draw();
        next_frame = engine_millis() + FRAME_MS;
    }
    /* What changed is kept once it has been left alone for a while (the flash wears with each write). */
    static uint32_t next_look, seen, changed_at;
    if ((int32_t)(now - next_look) < 0) return;
    next_look = now + 1000;
    uint32_t f = fingerprint();
    if (f != seen) {
        seen = f;
        changed_at = now;
    } else if (f != kept && now - changed_at > 15000 && !app.c.busy) {
        app_save_settings();
        kept = f;  /* tried once, whatever came of it */
    }
}
