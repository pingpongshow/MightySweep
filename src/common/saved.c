/* Saved sweeps: Touchstone files SWEEPnnn.S1P or .S2P in the root of the analyser's drive, which a
 * computer opens as they are. A comment line holds what the analyser needs to show them again. */
#include <math.h>
#include <string.h>

#include "drive.h"
#include "out.h"
#include "saved.h"
#include "storage.h"
#include "tools.h"
#include "version.h"
#include "work.h"

struct ref ref;

struct fcplx ref_g(int i) { return (struct fcplx){ref.g[i][0] / 16384.0f, ref.g[i][1] / 16384.0f}; }

struct fcplx ref_t(int i)
{
    float m = powf(10, ref.t[i][0] / 2000.0f), a = ref.t[i][1] / 10000.0f;
    return (struct fcplx){m * cosf(a), m * sinf(a)};
}

#if MODEL_DRIVE
static int16_t small(float v)
{
    v *= 16384;
    return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
}

static void ref_store(int i, struct fcplx g, struct fcplx t)
{
    if (i < 0 || i >= REF_POINTS) return;
    ref.g[i][0] = small(g.re);
    ref.g[i][1] = small(g.im);
    ref.t[i][0] = (int16_t)(100 * g_db(t));
    ref.t[i][1] = (int16_t)(10000 * atan2f(t.im, t.re));
}

static void file_name(char name[13], uint32_t number, bool s2p)
{
    memcpy(name, "SWEEP000", 8);
    for (int i = 7; i > 4; i--, number /= 10) name[i] = (char)('0' + number % 10);
    memcpy(name + 8, s2p ? ".S2P" : ".S1P", 5);
}

/* ---- the files there are ---- */

#define LIST 8
struct found { uint16_t top[LIST]; bool s2p[LIST]; int count; uint16_t want; bool is, two; };

static void look(const char *name, uint32_t size, uint8_t attributes, uint16_t cluster, void *ctx)
{
    (void)size;
    (void)attributes;
    (void)cluster;
    struct found *f = ctx;
    if (strncmp(name, "SWEEP", 5) != 0 || strlen(name) != 12 || name[8] != '.' || name[9] != 'S' || name[11] != 'P') return;
    uint16_t n = 0;
    for (int i = 5; i < 8; i++) {
        if (name[i] < '0' || name[i] > '9') return;
        n = (uint16_t)(n * 10 + (name[i] - '0'));
    }
    bool two = name[10] == '2';
    f->count++;
    if (n == f->want) {
        f->is = true;
        f->two = two;
    }
    for (int i = 0; i < LIST; i++) {
        if (n <= f->top[i]) continue;
        for (int k = LIST - 1; k > i; k--) {
            f->top[k] = f->top[k - 1];
            f->s2p[k] = f->s2p[k - 1];
        }
        f->top[i] = n;
        f->s2p[i] = two;
        break;
    }
}

static bool find(struct found *f, uint16_t want)
{
    memset(f, 0, sizeof *f);
    f->want = want;
    return drive_list(look, f) >= 0;
}

int saved_count(void)
{
    struct found f;
    return find(&f, 0) ? f.count : 0;
}

/* ---- the comment line: "! A 0 5 0 50 0 0 1500000 31000000 401|title|result" ---- */

static uint32_t take_number(const char **p)
{
    uint32_t v = 0;
    while (**p == ' ') (*p)++;
    while (**p >= '0' && **p <= '9') v = v * 10 + (uint32_t)(*(*p)++ - '0');
    return v;
}

static void take_text(const char **p, char *out, size_t max)
{
    size_t n = 0;
    if (**p == '|') (*p)++;
    for (; **p && **p != '|' && **p != '\n'; (*p)++)
        if (n + 1 < max) out[n++] = **p;
    out[n] = 0;
}

static bool read_head(uint16_t number, bool s2p, struct saved *s)
{
    char name[13], b[513];
    file_name(name, number, s2p);
    int n = drive_read_head(name, (uint8_t *)b, 512);
    if (n <= 0) return false;
    b[n] = 0;
    memset(s, 0, sizeof *s);
    s->number = number;
    s->s2p = s2p;
    const char *p = strstr(b, "\n! SET ");
    if (!p) return false;
    p += 7;
    s->tool = (uint8_t)take_number(&p);
    s->band = (uint8_t)take_number(&p);
    s->coax = (uint8_t)take_number(&p);
    s->range = (uint16_t)take_number(&p);
    s->pad = (uint8_t)take_number(&p);
    s->fixture = (uint8_t)take_number(&p);
    s->a = take_number(&p);
    s->b = take_number(&p);
    s->n = (uint16_t)take_number(&p);
    take_text(&p, s->title, sizeof s->title);
    take_text(&p, s->result, sizeof s->result);
    return s->tool < TOOLS && s->band < BANDS && s->coax < COAXES && s->n > 1 && s->n <= SWEEP_MAX_POINTS && s->a < s->b;
}

bool saved_read(uint16_t number, struct saved *s)
{
    struct found f;
    return find(&f, number) && f.is && read_head(number, f.two, s);
}

int saved_list(struct saved *s, int max)
{
    struct found f;
    int n = 0;
    if (!find(&f, 0)) return 0;
    for (int i = 0; i < LIST && n < max; i++)
        if (f.top[i] && read_head(f.top[i], f.s2p[i], &s[n])) n++;
    return n;
}

/* ---- writing ---- */

static size_t line(int k, const struct saved *s, char *b)
{
    if (k == 0) return (size_t)fmt(b, "! " FW_NAME " " FW_VERSION ", " MODEL_NAME "\n");
    if (k == 1) return (size_t)fmt(b, "! %d points, %s\n", s->n, app.cal >= 0 ? "corrected by the analyser" : "raw (not calibrated)");
    if (k == 2)
        return (size_t)fmt(b, "! SET %d %d %d %d %d %d %u %u %d|%s|%s\n", s->tool, s->band, s->coax, s->range, s->pad, s->fixture,
                           (unsigned)s->a, (unsigned)s->b, s->n, s->title, s->result);
    if (k == 3) return (size_t)fmt(b, "# HZ S RI R 50\n");
    int i = k - 4;
    size_t n = fmt_u32(b, app_f(i));
    double v[8] = {s11[i].re, s11[i].im, s21[i].re, s21[i].im, 0, 0, 0, 0};
    for (int j = 0; j < (s->s2p ? 8 : 2); j++) {
        b[n++] = ' ';
        n += fmt_fixed(b + n, v[j], j < 4 ? 7 : 0);
    }
    b[n++] = '\n';
    return n;
}

const char *saved_write(struct saved *s)
{
    struct found f;
    if (!app.have) return "Wait for a whole sweep first";
    if (drive_has("UPDATE.BIN")) return "A firmware update is waiting: restart first";
    if (!find(&f, 0)) return "The drive can't be read";
    if (f.top[0] >= 999) return "SWEEP999 is taken: delete some files";
    s->number = (uint16_t)(f.top[0] + 1);
    s->n = cur()->n;
    s->a = cur()->a;
    s->b = cur()->b;
    s->s2p = app.with_s21;
    char name[13], b[200];
    file_name(name, s->number, s->s2p);
    /* Twice through the same lines: the writer needs the size first, and checks the bytes against the CRC. */
    uint32_t size = 0, crc = 0;
    for (int k = 0; k < s->n + 4; k++) {
        size_t n = line(k, s, b);
        size += (uint32_t)n;
        crc = storage_crc32(crc, (const uint8_t *)b, (uint32_t)n);
    }
    const char *why = drive_create_begin(name, size, SAVED_KEEP_FREE);
    for (int k = 0; !why && k < s->n + 4; k++) {
        size_t n = line(k, s, b);
        why = drive_create_write((const uint8_t *)b, (uint32_t)n);
    }
    if (!why) why = drive_create_finish(crc);
    if (why) {
        drive_create_abandon();
        return why;
    }
    /* It is also ready to compare with. */
    int step = s->n > REF_POINTS ? 2 : 1;
    ref.number = s->number;
    ref.tool = s->tool;
    ref.a = s->a;
    ref.b = s->b;
    ref.n = (uint16_t)((s->n - 1) / step + 1);
    for (int i = 0; i < ref.n; i++) ref_store(i, s11[i * step], s->s2p ? s21[i * step] : (struct fcplx){0, 0});
    return 0;
}

/* ---- reading one back ---- */

static struct { int column, point, step; float v[5], scale; bool comment, number, negative, point_seen; } r;

static void number_end(void)
{
    if (!r.number) return;
    if (r.column < 5) r.v[r.column] = r.negative ? -r.v[r.column] : r.v[r.column];
    r.column++;
    r.number = false;
}

static void parse(const uint8_t *p, uint32_t n)
{
    while (n--) {
        char c = (char)*p++;
        if (c == '\n') {
            number_end();
            if (!r.comment && r.column >= 3) {
                if (r.point % r.step == 0)
                    ref_store(r.point / r.step, (struct fcplx){r.v[1], r.v[2]}, r.column >= 5 ? (struct fcplx){r.v[3], r.v[4]} : (struct fcplx){0, 0});
                r.point++;
            }
            r.column = 0;
            r.comment = false;
            continue;
        }
        if (r.comment) continue;
        if (c == '!' || c == '#') {
            r.comment = true;
        } else if ((c >= '0' && c <= '9') || c == '-' || c == '.') {
            if (!r.number) {
                r.number = true;
                r.negative = r.point_seen = false;
                r.scale = 1;
                if (r.column < 5) r.v[r.column] = 0;
            }
            if (c == '-') r.negative = true;
            else if (c == '.') r.point_seen = true;
            else if (r.column > 0 && r.column < 5) {
                if (r.point_seen) r.v[r.column] += (float)(c - '0') * (r.scale *= .1f);
                else r.v[r.column] = r.v[r.column] * 10 + (float)(c - '0');
            }
        } else {
            number_end();
        }
    }
}

bool saved_load(uint16_t number)
{
    struct saved s;
    if (ref.number == number && ref.n > 1) return true;
    ref.n = 0;
    if (!saved_read(number, &s)) return false;
    char name[13];
    file_name(name, number, s.s2p);
    memset(&r, 0, sizeof r);
    r.step = s.n > REF_POINTS ? 2 : 1;
    if (drive_read_file(name, parse) < 0 || r.point != s.n) return false;
    ref.number = number;
    ref.tool = s.tool;
    ref.a = s.a;
    ref.b = s.b;
    ref.n = (uint16_t)((s.n - 1) / r.step + 1);
    return true;
}

const char *saved_delete_all(void)
{
    if (drive_has("UPDATE.BIN")) return "A firmware update is waiting: restart first";
    ref.n = 0;
    for (int guard = 0; guard < 999; guard++) {
        struct found f;
        if (!find(&f, 0)) return "The drive can't be read";
        if (!f.top[0]) return 0;
        char name[13];
        file_name(name, f.top[0], f.s2p[0]);
        const char *why = drive_delete(name);
        if (why) return why;
    }
    return 0;
}

#else  /* nowhere to save to */
bool saved_read(uint16_t number, struct saved *s) { return false; }
int saved_list(struct saved *s, int max) { return 0; }
int saved_count(void) { return 0; }
const char *saved_write(struct saved *s) { return app.have ? "Saving is not on this model yet" : "Wait for a whole sweep first"; }
bool saved_load(uint16_t number) { return false; }
const char *saved_delete_all(void) { return 0; }
#endif
