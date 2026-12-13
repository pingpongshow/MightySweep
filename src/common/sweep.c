#include "sweep.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "calibration.h"
#include "flash_window.h"
#include "storage.h"

struct sweep_settings sweep_now = {1500000, 31000000, 101};
struct fcplx s11[SWEEP_MAX_POINTS] OWN_RAM, s21[SWEEP_MAX_POINTS];
uint16_t sweep_count;
bool sweep_clipped;

uint32_t sweep_frequency(uint32_t start, uint32_t stop, uint16_t points, uint16_t i)
{
    if (points < 2 || stop < start) return start;
    return start + (uint32_t)(((uint64_t)(stop - start) * i + (points - 1) / 2) / (points - 1));
}

static struct fcplx pack(struct cplx v) { return (struct fcplx){(float)v.re, (float)v.im}; }
static struct cplx unpack(struct fcplx v) { return (struct cplx){v.re, v.im}; }

static bool on = true;
void cal_enable(bool want) { on = want; }
bool cal_enabled(void) { return on; }

static bool reset_by_host;

void sweep_set(uint32_t start, uint32_t stop, uint16_t points)
{
    if ((start != sweep_now.start || stop != sweep_now.stop || points != sweep_now.points) && !reset_by_host) on = true;
    sweep_now = (struct sweep_settings){start, stop, points};
}

void sweep_raw(const struct reading *r, struct cplx *a, struct cplx *b)
{
    *a = c_div(c_sub(r->a1, r->a3), r->a2);
    *b = c_div(r->a4, r->a2);
    double g[4];
    if (r->gain_used != r->gain_band && engine_gains(g, false) == 0 && g[r->gain_used] > 0) {
        double k = g[r->gain_band] / g[r->gain_used];
        b->re *= k;
        b->im *= k;
    }
}

static uint8_t averaging = 1;
void sweep_set_averaging(uint8_t n) { averaging = n < 1 ? 1 : n > SWEEP_MAX_AVERAGING ? SWEEP_MAX_AVERAGING : n; }
uint8_t sweep_averaging(void) { return averaging; }

static int measure(uint32_t f, bool with_s21, int times, struct cplx *a, struct cplx *b)
{
    struct cplx sa = {0, 0}, sb = {0, 0};
    sweep_clipped = false;
    for (int k = 0; k < times; k++) {
        struct reading r;
        if (engine_measure(f, with_s21, &r) != 0) return -1;
        struct cplx p, q;
        sweep_raw(&r, &p, &q);
        sa = c_add(sa, p);
        sb = c_add(sb, q);
        sweep_clipped |= with_s21 && r.clipped;
    }
    *a = (struct cplx){sa.re / times, sa.im / times};
    *b = (struct cplx){sb.re / times, sb.im / times};
    return 0;
}

int sweep_measure(uint32_t f, bool with_s21, struct cplx *a, struct cplx *b) { return measure(f, with_s21, averaging, a, b); }

void sweep_store(uint16_t i, uint16_t count, struct cplx a, struct cplx b)
{
    if (i >= SWEEP_MAX_POINTS) return;
    s11[i] = pack(a);
    s21[i] = pack(b);
    sweep_count = count;
}

/* ---- calibrations in flash ---- */

#define SLOTS MODEL_CAL_SLOTS
#define STANDARD_SIZE ((CAL_MAX_POINTS * 8 + FLASH_PAGE - 1) / FLASH_PAGE * FLASH_PAGE)
#define CAL_MAGIC 0x314C4143u  /* "CAL1" */
static const uint32_t breaks[] = MODEL_BREAKS;  /* the signal source changes here: nothing is interpolated across them */
#define SPLIT_HZ breaks[0]
#define SPLIT_POINT (CAL_MAX_POINTS > 201 ? 120 : 70)

struct header {
    uint32_t magic, sequence;
    uint32_t start, stop;
    uint16_t points;
    uint8_t range, taken;
    uint32_t standard_crc[CAL_STANDARDS];
    uint32_t crc;  /* of what is above */
};

static int8_t slot_of[CAL_RANGES] = {-1, -1, -1, -1, -1, -1};
static uint32_t generation;
uint32_t cal_generation(void) { return generation; }

const char *const cal_words[CAL_STANDARDS] = {"open", "short", "load", "thru", "isoln"};

static uint32_t slot_address(int slot) { return FLASH_WINDOW_START + (uint32_t)slot * SLOT_SIZE; }
static const struct header *header(int slot) { return (const struct header *)(const void *)engine_flash_map(slot_address(slot)); }
static const struct fcplx *standard(int slot, int which)
{
    return (const struct fcplx *)(const void *)engine_flash_map(slot_address(slot) + FLASH_PAGE + (uint32_t)which * STANDARD_SIZE);
}

#define at_most(hz) ((hz) < ENGINE_MAX_HZ ? (hz) : ENGINE_MAX_HZ)
struct cal_range cal_range(int r)
{
    static const struct cal_range fixed[CAL_THIS] = {
        {"HF", 1500000, 31000000},        {"VHF/UHF", 48000000, 460000000}, {"800–1300 MHz", 800000000, at_most(1310000000)},
        {"Whole range", ENGINE_MIN_HZ, ENGINE_MAX_HZ}, {"Cable tests", 200000, at_most(1400000000)},
    };
    if (r >= 0 && r < CAL_THIS) return fixed[r];
    struct cal_range c = {"This sweep", 0, 0};
    if (slot_of[CAL_THIS] >= 0) {
        c.start = header(slot_of[CAL_THIS])->start;
        c.stop = header(slot_of[CAL_THIS])->stop;
    }
    return c;
}

/* A wide range has SPLIT_POINT points below the first break, closest at the bottom, and the rest above. */
static bool wide(uint32_t start, uint32_t stop) { return start < 1000000 && stop > 1000000000u; }

static uint32_t grid(uint32_t start, uint32_t stop, uint16_t points, uint16_t i)
{
    if (!wide(start, stop) || points != CAL_MAX_POINTS) return sweep_frequency(start, stop, points, i);
    if (i >= SPLIT_POINT) return sweep_frequency(SPLIT_HZ, stop, CAL_MAX_POINTS - SPLIT_POINT, (uint16_t)(i - SPLIT_POINT));
    return start + (uint32_t)((uint64_t)(SPLIT_HZ - start) * (uint32_t)(i * i) / (SPLIT_POINT * SPLIT_POINT));
}

static bool slot_good(int slot)
{
    const struct header *h = header(slot);
    if (!h || h->magic != CAL_MAGIC || h->range >= CAL_RANGES || h->points < 2 || h->points > CAL_MAX_POINTS ||
        h->start >= h->stop || (h->taken & 7) != 7 || h->crc != storage_crc32(0, (const uint8_t *)h, offsetof(struct header, crc)))
        return false;
    for (int k = 0; k < CAL_STANDARDS; k++)
        if ((h->taken & (1u << k)) &&
            storage_crc32(0, (const uint8_t *)standard(slot, k), h->points * (uint32_t)sizeof(struct fcplx)) != h->standard_crc[k])
            return false;
    return true;
}

void cal_init(void)
{
    for (int r = 0; r < CAL_RANGES; r++) slot_of[r] = -1;
    for (int s = 0; s < SLOTS; s++) {
        if (!slot_good(s)) continue;
        int r = header(s)->range;
        if (slot_of[r] < 0 || header(s)->sequence > header(slot_of[r])->sequence) slot_of[r] = (int8_t)s;
    }
    generation++;
}

uint8_t cal_taken(int r) { return r >= 0 && r < CAL_RANGES && slot_of[r] >= 0 ? header(slot_of[r])->taken : 0; }

int cal_for(uint32_t a, uint32_t b, bool cable)
{
    int best = -1;
    uint32_t width = 0;
    for (int r = 0; r < CAL_RANGES; r++) {
        if (slot_of[r] < 0 || (r == CAL_CABLE && !cable)) continue;
        const struct header *h = header(slot_of[r]);
        if (h->start > a || h->stop < b) continue;
        if (best < 0 || h->stop - h->start < width) {
            best = r;
            width = h->stop - h->start;
        }
    }
    return best;
}

/* The calibration points on either side of f, and how far between them; both on f's side of a break. */
static bool position(const struct header *h, uint32_t f, uint16_t *i, double *t)
{
    if (f < h->start || f > h->stop) return false;
    uint16_t lo = 0, hi = (uint16_t)(h->points - 1);
    while (hi - lo > 1) {
        uint16_t mid = (uint16_t)((lo + hi) / 2);
        if (grid(h->start, h->stop, h->points, mid) <= f) lo = mid;
        else hi = mid;
    }
    uint32_t a = grid(h->start, h->stop, h->points, lo), b = grid(h->start, h->stop, h->points, (uint16_t)(lo + 1));
    for (unsigned k = 0; k < sizeof breaks / sizeof *breaks; k++) {
        if (a >= breaks[k] || b < breaks[k]) continue;
        if (f < breaks[k] && lo > 0) {
            b = a;
            a = grid(h->start, h->stop, h->points, --lo);
        } else if (f >= breaks[k] && lo + 2 < h->points) {
            a = b;
            b = grid(h->start, h->stop, h->points, (uint16_t)(++lo + 1));
        }
        break;
    }
    *i = lo;
    *t = ((double)f - a) / ((double)b - a);
    return true;
}

static bool terms_at(int slot, uint16_t i, struct cal_terms *t)
{
    if (!cal_one_port(unpack(standard(slot, CAL_OPEN)[i]), unpack(standard(slot, CAL_SHORT)[i]),
                      unpack(standard(slot, CAL_LOAD)[i]), t))
        return false;
    uint8_t taken = header(slot)->taken;
    if (taken & (1u << CAL_ISOLN)) t->ex = unpack(standard(slot, CAL_ISOLN)[i]);
    if (taken & (1u << CAL_THRU)) t->et = c_sub(unpack(standard(slot, CAL_THRU)[i]), t->ex);
    return true;
}

bool cal_correct(int r, uint32_t f, struct cplx raw11, struct cplx raw21, struct cplx *a, struct cplx *b)
{
    uint16_t i;
    double frac;
    struct cal_terms t, u;
    *a = raw11;
    *b = raw21;
    if (r < 0 || r >= CAL_RANGES || slot_of[r] < 0 || !position(header(slot_of[r]), f, &i, &frac) ||
        !terms_at(slot_of[r], i, &t) || !terms_at(slot_of[r], (uint16_t)(i + 1), &u))
        return false;
    cal_lerp(&t, &u, frac, &t);
    *a = cal_reflection(raw11, &t);
    *b = cal_transmission(raw21, *a, &t);
    return true;
}

uint16_t sweep_data(int array, uint16_t i, struct cplx *v)
{
    *v = (struct cplx){0, 0};
    if (array < 2) {
        if (i < sweep_count) *v = unpack(array ? s21[i] : s11[i]);
        return sweep_count;
    }
    int r = cal_for(sweep_now.start, sweep_now.stop, false), which = array - 2;
    if (r >= 0 && which < CAL_STANDARDS && (cal_taken(r) & (1u << which))) {
        uint16_t k;
        double t;
        if (position(header(slot_of[r]), sweep_frequency(sweep_now.start, sweep_now.stop, sweep_now.points, i), &k, &t)) {
            struct cplx a = unpack(standard(slot_of[r], which)[k]), b = unpack(standard(slot_of[r], which)[k + 1]);
            *v = (struct cplx){a.re + (b.re - a.re) * t, a.im + (b.im - a.im) * t};
        }
    }
    return sweep_now.points;
}

/* ---- making a calibration ---- */

static struct {
    struct header h;
    int slot;                 /* the free one it goes to, or -1 */
    int which;                /* being measured, or -1 */
    int times;                /* measurements averaged per point */
    uint16_t point;
    const char *error;
    bool unlikely;
} make = {.slot = -1, .which = -1};

/* cal_all_new's: the other ranges being made, while `make` holds the one at hand. */
static struct { struct header h; int8_t slot; } all[CAL_THIS];
static bool making_all;

static void prepare(int range, uint32_t start, uint32_t stop, uint16_t points)
{
    memset(&make.h, 0, sizeof make.h);
    make.h.magic = CAL_MAGIC;
    make.h.start = start;
    make.h.stop = stop;
    make.h.points = points > CAL_MAX_POINTS ? CAL_MAX_POINTS : points < 2 ? 2 : points;
    make.h.range = (uint8_t)range;
}

const char *cal_new(int range, uint32_t start, uint32_t stop, uint16_t points)
{
    cal_abandon();
    make.slot = -1;
    for (int s = 0; s < SLOTS && make.slot < 0; s++) {
        bool used = false;
        for (int r = 0; r < CAL_RANGES; r++) used |= slot_of[r] == s;
        if (!used) make.slot = s;
    }
    if (make.slot < 0) make.slot = slot_of[range];  /* no slot over: the range's own, its old calibration gone with the first part */
    if (make.slot < 0 || stop <= start) return "That range can't be calibrated";
    prepare(range, start, stop, points);
    return 0;
}

const char *cal_all_new(bool *replaces)
{
    cal_abandon();
    *replaces = false;
    /* The free slots first, then those of the fixed ranges; CAL_THIS's is left alone. */
    uint8_t left = (1u << SLOTS) - 1;
    for (int r = 0; r < CAL_RANGES; r++)
        if (slot_of[r] >= 0) left &= (uint8_t)~(1u << slot_of[r]);
    uint8_t old = 0;
    for (int r = 0; r < CAL_THIS; r++)
        if (slot_of[r] >= 0) old |= (uint8_t)(1u << slot_of[r]);
    for (int r = 0; r < CAL_THIS; r++) {
        if (!left) {
            left = old;
            old = 0;
            *replaces = true;
        }
        if (!left) return "There is no room for them";
        int s = 0;
        while (!(left & (1u << s))) s++;
        left &= (uint8_t)~(1u << s);
        struct cal_range c = cal_range(r);
        prepare(r, c.start, c.stop, CAL_MAX_POINTS);
        all[r].h = make.h;
        all[r].slot = (int8_t)s;
    }
    make.h = all[0].h;
    make.slot = all[0].slot;
    making_all = true;
    return 0;
}

void cal_all_select(int r)
{
    if (!making_all || r < 0 || r >= CAL_THIS) return;
    all[make.h.range].h = make.h;
    all[make.h.range].slot = (int8_t)make.slot;
    make.h = all[r].h;
    make.slot = all[r].slot;
    make.which = -1;
}

void cal_forget(enum cal_standard which)
{
    make.which = -1;
    make.h.taken &= (uint8_t)~(1u << which);
    for (int r = 0; making_all && r < CAL_THIS; r++) all[r].h.taken &= (uint8_t)~(1u << which);
}

/* Before a slot's first page is written: whatever it held is gone, and must not be found again. */
static const char *empty_slot(int slot)
{
    if (header(slot)->magic == 0xFFFFFFFFu) return 0;
    for (int r = 0; r < CAL_RANGES; r++)
        if (slot_of[r] == slot) {
            slot_of[r] = -1;
            generation++;
        }
    return storage_write_page(slot_address(slot), 0, 0);
}

/* Whether this very range is being made. */
bool cal_making(int range, uint32_t start, uint32_t stop)
{
    return make.slot >= 0 && make.h.range == range && make.h.start == start && make.h.stop == stop;
}

void cal_begin(enum cal_standard which, int times)
{
    make.times = times;
    make.which = which;
    make.point = 0;
    make.error = 0;
    make.unlikely = false;
    make.h.taken &= (uint8_t)~(1u << which);
}

uint8_t cal_new_taken(void) { return make.slot < 0 ? 0 : make.h.taken; }
const char *cal_error(void) { return make.error; }
int cal_progress(void) { return make.which < 0 ? 0 : 100 * make.point / make.h.points; }
bool cal_unlikely(void) { return make.unlikely; }
void cal_abandon_step(void) { make.which = -1; }
void cal_abandon(void)
{
    make.which = -1;
    make.slot = -1;
    making_all = false;
}

/* The standard's typical size and place, seen over the lower half of its sweep: the parts' own
 * delays turn the readings further up. */
static bool unlikely(int which)
{
    const uint8_t have = make.h.taken;
    uint16_t n = make.h.points / 2, step = n > 40 ? n / 40 : 1;
    int bad = 0, seen = 0;
    for (uint16_t i = 0; i < n; i = (uint16_t)(i + step), seen++) {
        struct cplx m = unpack(s11[i]);
        if (which == CAL_OPEN) {
            bad += c_abs(m) < 0.3;
        } else if (which == CAL_SHORT && (have & 1)) {
            struct cplx o = unpack(standard(make.slot, CAL_OPEN)[i]);
            bad += c_abs(m) < 0.3 || c_abs(c_sub(m, o)) < c_abs(o);
        } else if (which == CAL_LOAD && (have & 3) == 3) {
            struct cplx o = unpack(standard(make.slot, CAL_OPEN)[i]), s = unpack(standard(make.slot, CAL_SHORT)[i]);
            struct cplx mid = {(o.re + s.re) / 2, (o.im + s.im) / 2};
            bad += c_abs(c_sub(m, mid)) > 0.3 * c_abs(c_sub(o, s));
        } else if (which == CAL_THRU) {
            bad += c_abs(m) < 0.1;
        } else if (which == CAL_ISOLN) {
            bad += c_abs(m) > 0.05;
        }
    }
    return bad * 2 > seen;
}

static int failed(const char *why)
{
    make.which = -1;
    make.error = why;
    return -1;
}

int cal_step(void)
{
    if (make.slot < 0 || make.which < 0) return failed("no calibration started");
    bool port2 = make.which >= CAL_THRU;
    struct cplx a, b;
    if (measure(grid(make.h.start, make.h.stop, make.h.points, make.point), port2, make.times, &a, &b) != 0)
        return failed("the receiver didn't answer");
    s11[make.point] = pack(port2 ? b : a);
    if (++make.point < make.h.points) return 0;
    make.unlikely = unlikely(make.which);
    const char *stuck = empty_slot(make.slot);
    if (stuck) return failed(stuck);
    uint32_t bytes = make.h.points * (uint32_t)sizeof(struct fcplx);
    uint32_t at = slot_address(make.slot) + FLASH_PAGE + (uint32_t)make.which * STANDARD_SIZE;
    for (uint32_t done = 0; done < bytes; done += FLASH_PAGE) {
        const char *why = engine_flash_write_page(at + done, (const uint8_t *)s11 + done);
        if (why) return failed(why);
    }
    make.h.standard_crc[make.which] = storage_crc32(0, (const uint8_t *)s11, bytes);
    make.h.taken |= (uint8_t)(1u << make.which);
    make.which = -1;
    sweep_count = 0;
    return 1;
}

const char *cal_finish(void)
{
    if (make.slot < 0 || (make.h.taken & 7) != 7) return "cal done: needs open, short and load";
    struct cal_terms t;
    for (uint16_t i = 0; i < make.h.points; i++)
        if (!cal_one_port(unpack(standard(make.slot, CAL_OPEN)[i]), unpack(standard(make.slot, CAL_SHORT)[i]),
                          unpack(standard(make.slot, CAL_LOAD)[i]), &t))
            return "Open, short and load read alike. Check the parts.";
    for (int r = 0; r < CAL_RANGES; r++)
        if (slot_of[r] >= 0 && header(slot_of[r])->sequence >= make.h.sequence) make.h.sequence = header(slot_of[r])->sequence + 1;
    make.h.crc = storage_crc32(0, (const uint8_t *)&make.h, offsetof(struct header, crc));
    /* The header last: until it is there, the range's old calibration stands. */
    const char *why = storage_write_page(slot_address(make.slot), &make.h, sizeof make.h);
    if (why) return why;
    slot_of[make.h.range] = (int8_t)make.slot;
    make.slot = -1;
    on = true;
    reset_by_host = false;
    generation++;
    return 0;
}

void cal_host_reset(bool reset)
{
    reset_by_host = reset;
    on = !reset;
}

double port2_typical(uint32_t f)
{
#ifndef BOARD_F_V2
    return 0;  /* nobody has measured this model's */
#else
    /* Measured on an F V2 (2026-12-13) through half a metre of cable, the cable's loss put back. */
    static const struct { uint32_t khz; float db; } at[] = {
        {50, 3.0f}, {200, 3.6f}, {500, 5.9f}, {1000, 10.15f}, {1400, 13.1f}, {1850, 15.65f}, {2300, 17.05f}, {2600, 17.1f},
        {3050, 16.35f}, {3650, 15.0f}, {4400, 13.7f}, {5000, 13.05f}, {7000, 12.1f}, {10000, 11.65f}, {20000, 11.15f},
        {40000, 10.65f}, {70000, 10.35f}, {135000, 10.3f}, {330000, 11.1f}, {500000, 11.7f}, {900000, 10.8f}, {1200000, 11.1f},
        {1900000, 12.3f}, {2150000, 13.0f}, {2300000, 16.2f}, {2500000, 20.0f}, {2700000, 20.9f}, {3000000, 21.2f},
    };
    const int n = sizeof at / sizeof at[0];
    double khz = f / 1000.0;
    for (int i = 1; i < n; i++)
        if (khz <= at[i].khz)
            return at[i - 1].db + (double)(at[i].db - at[i - 1].db) * (khz - at[i - 1].khz) / (at[i].khz - at[i - 1].khz);
    return (double)at[n - 1].db;
#endif
}
