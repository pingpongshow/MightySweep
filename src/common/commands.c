#include "commands.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "calibration.h"
#include "detector.h"
#include "engine.h"
#include "out.h"
#include "version.h"
#include "flash_window.h"
#include "storage.h"
#include "drive.h"
#include "app.h"
#include "gfx.h"
#include "saved.h"
#include "tools.h"
#include "work.h"

/* A whole number from the shell, in range; false if it isn't one. */
static bool number(const char *s, uint32_t lo, uint32_t hi, uint32_t *v)
{
    if (!s || !*s) return false;
    char *end;
    unsigned long long x = strtoull(s, &end, 10);
    if (*end || x < lo || x > hi) return false;
    *v = (uint32_t)x;
    return true;
}

#define BUSY "error: the analyser is calibrating"

static void cmd_help(int argc, char **argv)
{
    shell_help();
}

static void cmd_version(int argc, char **argv)
{
    out_line(FW_PROTOCOL);
}

static void cmd_info(int argc, char **argv)
{
    /* The first lines keep the stock layout, which software parses. */
    out_line("Model:        " MODEL_ID);
#ifdef MODEL_BOARD
    out_line("Board:        " MODEL_BOARD);
#endif
    out_line("Frequency:    50k ~ " MODEL_MAX_INFO);
    out_line("Build time:   " __DATE__ " - " __TIME__);
    out_line("Firmware:     " FW_NAME " " FW_VERSION);
    out_line("License:      GPL-3.0-or-later");
    /* Which chip: the core's ID register and the flash size it reports (the writer refuses
     * anything but 512 KB). */
    out_str("MCU:          IDCODE 0x");
    out_hex(engine_mcu_idcode(), 8);
    out_str(", flash ");
    out_u32(engine_flash_size_kb());
    out_line(" KB");
    out_str("Signal chips: ");
    out_line(engine_si5351_ok() ? engine_chips() : "the Si5351 doesn't answer");
}

static void cmd_sn(int argc, char **argv)
{
    char uid[25];
    engine_uid(uid);
    out_line(uid);
}

static void cmd_lcd_id(int argc, char **argv)
{
    out_hex(engine_lcd_id(), 6);
    out_crlf();
}

static void cmd_lcd(int argc, char **argv) { engine_lcd_probe(argc, argv); }

static void cmd_resolution(int argc, char **argv)
{
    out_line(SCREEN_W == 800 ? "800,480" : "480,320");
}

static void cmd_pwm(int argc, char **argv)
{
    if (argc != 1) {
        out_str("usage: pwm {0.0-1.0}, now ");
        out_fixed(engine_backlight_duty(), 2);
        out_crlf();
        return;
    }
    /* A decimal like 0.5 or 1 (no library strtod: it needs a heap). */
    double d = 0, scale = 1;
    bool point = false, digits = false, bad = false;
    for (const char *p = argv[0]; *p; p++) {
        if (*p == '.' && !point) {
            point = true;
        } else if (*p >= '0' && *p <= '9') {
            digits = true;
            if (point) {
                scale /= 10;
                d += (*p - '0') * scale;
            } else {
                d = d * 10 + (*p - '0');
            }
        } else {
            bad = true;
        }
    }
    if (bad || !digits || d > 1) {
        out_line("usage: pwm {0.0-1.0}");
        return;
    }
    engine_backlight(d);
}


static void cmd_sweep(int argc, char **argv)
{
    if (argc == 0) {
        out_u32(sweep_now.start);
        out_char(' ');
        out_u32(sweep_now.stop);
        out_char(' ');
        out_u32(sweep_now.points);
        out_crlf();
        return;
    }
    uint32_t a, b = sweep_now.stop, n = sweep_now.points;
    if (!number(argv[0], ENGINE_MIN_HZ, ENGINE_MAX_HZ, &a) || (argc > 1 && !number(argv[1], ENGINE_MIN_HZ, ENGINE_MAX_HZ, &b)) ||
        (argc > 2 && !number(argv[2], 1, 100000, &n))) {
        out_line("usage: sweep [start(Hz)] [stop(Hz)] [points]");
        return;
    }
    if (n < SWEEP_MIN_POINTS || n > SWEEP_MAX_POINTS) {
        out_line("sweep points exceeds range 11 - " MODEL_POINTS_TEXT "");
        return;
    }
    if (!app_host_range(a, b, (uint16_t)n)) out_line(BUSY);
}

static void cmd_frequencies(int argc, char **argv)
{
    for (uint16_t i = 0; i < sweep_now.points; i++) {
        out_u32(sweep_frequency(sweep_now.start, sweep_now.stop, sweep_now.points, i));
        out_crlf();
    }
}

/* `scan` output mask: the stock bits, and one more for raw readings whatever the calibration. */
#define MASK_FREQ 1
#define MASK_S11 2
#define MASK_S21 4
#define MASK_RAW 16

static void print_pair(struct cplx v)
{
    out_fixed(v.re, 6);
    out_char(' ');
    out_fixed(v.im, 6);
    out_char(' ');
}

/* A mask as a number, or as newer firmware's "0b111". */
static bool mask_arg(const char *s, uint32_t *v)
{
    if (s[0] != '0' || s[1] != 'b') return number(s, 0, 255, v);
    *v = 0;
    for (s += 2; *s == '0' || *s == '1'; s++) *v = *v << 1 | (uint32_t)(*s - '0');
    return !*s && *v < 256;
}

static void cmd_scan(int argc, char **argv)
{
    uint32_t a, b, n = sweep_now.points, mask = 0;
    if (argc < 2 || !number(argv[0], ENGINE_MIN_HZ, ENGINE_MAX_HZ, &a) || !number(argv[1], ENGINE_MIN_HZ, ENGINE_MAX_HZ, &b) ||
        (argc > 2 && !number(argv[2], 1, 100000, &n)) || (argc > 3 && !mask_arg(argv[3], &mask))) {
        out_line("usage: scan {start(Hz)} {stop(Hz)} [points] [outmask]");
        return;
    }
    /* A long sweep arrives in pieces, and the last may hold a point or two: any number will do. */
    if (n > SWEEP_MAX_POINTS) {
        out_line("sweep points exceeds range 1 - " MODEL_POINTS_TEXT "");
        return;
    }
    if (b < a) {
        uint32_t t = a;
        a = b;
        b = t;
    }
    if (!app_host_range(a, b, (uint16_t)n)) {
        out_line(BUSY);
        return;
    }
    bool print = (mask & (MASK_FREQ | MASK_S11 | MASK_S21)) != 0;
    /* S21 when it is printed, or when nothing is: then the result is read with `data`. */
    bool with_s21 = (mask & MASK_S21) || !print;
    int cal = (mask & MASK_RAW) || !cal_enabled() ? -1 : cal_for(a, b, false);
    for (uint16_t i = 0; i < n; i++) {
        /* A Ctrl-C from the host stops it between points: the points so far, then this line. So
         * does the analyser's middle key, which is all it reads meanwhile. */
        if (engine_stop_requested() || app_host_tick()) {
            out_line("scan: stopped");
            return;
        }
        uint32_t f = sweep_frequency(a, b, (uint16_t)n, i);
        struct cplx p = {0, 0}, q = {0, 0};
        if (sweep_measure(f, with_s21, &p, &q) == 0) cal_correct(cal, f, p, q, &p, &q);
        sweep_store(i, (uint16_t)n, p, q);
        if (!print) continue;
        if (mask & MASK_FREQ) {
            out_u32(f);
            out_char(' ');
        }
        if (mask & MASK_S11) print_pair(p);
        if (mask & MASK_S21) print_pair(q);
        out_crlf();
    }
    app_host_swept(with_s21, cal);  /* a whole one is shown on the screen */
}

static void cmd_data(int argc, char **argv)
{
    uint32_t array = 0;
    if (argc > 1 || (argc == 1 && !number(argv[0], 0, 6, &array))) {
        out_line("usage: data [array]");
        return;
    }
    if (array < 2) app_host_data();
    struct cplx v;
    uint16_t n = sweep_data((int)array, 0, &v);
    for (uint16_t i = 0; i < n; i++) {
        sweep_data((int)array, i, &v);
        out_fixed(v.re, 6);
        out_char(' ');
        out_fixed(v.im, 6);
        out_crlf();
    }
}


/* `avg [1-16]`: how many times each point is measured and averaged, for `scan` and the calibration
 * steps. Without a number it prints the setting. Each step multiplies the time a sweep takes. */
static void cmd_avg(int argc, char **argv)
{
    uint32_t n;
    if (argc == 0) {
        out_u32(sweep_averaging());
        out_crlf();
        return;
    }
    if (argc != 1 || !number(argv[0], 1, SWEEP_MAX_AVERAGING, &n)) {
        out_line("usage: avg [1-16]");
        return;
    }
    sweep_set_averaging((uint8_t)n);
}

/* `cal`: the stock words, but each step measures its standard over the current sweep (the stock
 * firmware copies the last scan instead). `cal done` keeps it in flash as the "This sweep"
 * calibration, beside those made on the screen. */
static bool host_making(void) { return cal_making(CAL_THIS, sweep_now.start, sweep_now.stop); }

/* A step has to end within about 2.5 s: programs take a longer silence for the end of the answer. */
#define HOST_CAL_POINTS 181

static const char *host_standard(int which)
{
    if (app.c.busy) return BUSY;
    if (!host_making()) {
        const char *why = cal_new(CAL_THIS, sweep_now.start, sweep_now.stop,
                                  sweep_now.points > HOST_CAL_POINTS ? HOST_CAL_POINTS : sweep_now.points);
        if (why) return why;
    }
    app.c.active = false;  /* the screen's own steps, if it was in the middle of them */
    cal_begin((enum cal_standard)which, sweep_averaging());
    int r;
    while ((r = cal_step()) == 0) {
        if (!engine_stop_requested() && !app_host_tick()) continue;
        cal_abandon_step();
        return "cal: stopped";
    }
    app_host_spoiled();
    return r < 0 ? cal_error() : 0;
}

static void cmd_cal(int argc, char **argv)
{
    if (argc == 0) {
        /* What has been taken, in the stock order, then "cal'ed" once it is worked out. */
        static const enum cal_standard order[] = {CAL_LOAD, CAL_OPEN, CAL_SHORT, CAL_THRU, CAL_ISOLN};
        int r = cal_for(sweep_now.start, sweep_now.stop, false);
        bool making = host_making(), any = false;
        uint8_t have = making ? cal_new_taken() : cal_taken(r);
        for (size_t i = 0; i < sizeof order / sizeof *order; i++) {
            if (!(have & (1u << order[i]))) continue;
            if (any) out_char(' ');
            out_str(cal_words[order[i]]);
            any = true;
        }
        if (!making && r >= 0) out_str(" cal'ed");
        if (any) out_crlf();
        return;
    }
    if (argc == 1) {
        const char *why = 0;
        for (int k = 0; k < CAL_STANDARDS; k++)
            if (strcmp(argv[0], cal_words[k]) == 0) {
                if (k >= CAL_THRU && !MODEL_S21) {
                    out_line("only Port 1 measures on this model");
                    return;
                }
                why = host_standard(k);
                if (why) out_line(why);
                return;
            }
        if (strcmp(argv[0], "done") == 0) {
            why = app.c.busy ? BUSY : cal_finish();
            if (why) out_line(why);
            return;
        }
        if (strcmp(argv[0], "reset") == 0) {
            if (host_making()) cal_abandon();
            cal_host_reset(true);
            return;
        }
        if (strcmp(argv[0], "on") == 0) {
            cal_host_reset(false);
            return;
        }
        if (strcmp(argv[0], "off") == 0) {
            cal_enable(false);
            return;
        }
    }
    out_line("usage: cal [load|open|short|thru|isoln|done|reset|on|off]");
}

/* `save {0-6}` and `recall {0-6}`: taken without a word, as in the stock firmware. Every finished
 * calibration is already kept, one per range, and the right one is used by itself; `recall` only
 * switches correction on again. */
static bool slot_arg(int argc, char **argv, const char *usage)
{
    uint32_t n;
    if (argc == 1 && number(argv[0], 0, 6, &n)) return true;
    out_line(usage);
    return false;
}

static void cmd_save(int argc, char **argv) { slot_arg(argc, argv, "usage: save {id}"); }

static void cmd_recall(int argc, char **argv)
{
    if (slot_arg(argc, argv, "usage: recall {id}")) cal_host_reset(false);
}

/* `flash test`: erases, writes and reads back the last page of flash, which no slot uses, then
 * erases it again. The first thing to run on a new unit, before any `save`. */
static void cmd_flash(int argc, char **argv)
{
    if (argc != 1 || strcmp(argv[0], "test") != 0) {
        out_line("usage: flash test");
        return;
    }
    uint8_t *pattern = work.page;
    work_taken();
    for (uint32_t i = 0; i < FLASH_PAGE; i++) pattern[i] = (uint8_t)(i * 7 + 0x5A);
    const char *why = engine_flash_write_page(FLASH_TEST_PAGE, pattern);
    const uint8_t *back = engine_flash_map(FLASH_TEST_PAGE);
    if (!why && (!back || memcmp(back, pattern, FLASH_PAGE) != 0)) why = "the page didn't read back as written";
    for (uint32_t i = 0; i < FLASH_PAGE; i++) pattern[i] = 0xFF;
    const char *erase = engine_flash_write_page(FLASH_TEST_PAGE, pattern);
    if (why || erase) {
        out_str("flash test: ");
        out_line(why ? why : erase);
        return;
    }
    out_line("flash test: ok, page " FLASH_TEST_TEXT " erased, written, read back and erased again");
}

static void cmd_vbat(int argc, char **argv)
{
    out_u32(engine_battery_mv());
    out_line(" mV");
}

static void print_ratio(const char *name, struct cplx v)
{
    out_str(name);
    out_fixed(v.re, 6);
    out_char(' ');
    out_fixed(v.im, 6);
    out_str("  |");
    out_fixed(sqrt(v.re * v.re + v.im * v.im), 6);
    out_line("|");
}

static void cmd_ratios(int argc, char **argv)
{
    uint32_t f;
    if (argc != 1 || !number(argv[0], ENGINE_MIN_HZ, ENGINE_MAX_HZ, &f)) {
        out_line("usage: ratios {frequency(Hz)}");
        return;
    }
    struct reading r;
    if (engine_measure(f, true, &r) != 0) {
        out_line("measurement failed");
        return;
    }
    print_ratio("A1/A2 ", c_div(r.a1, r.a2));
    print_ratio("A3/A2 ", c_div(r.a3, r.a2));
    print_ratio("A4/A2 ", c_div(r.a4, r.a2));
    struct cplx p, q;
    sweep_raw(&r, &p, &q);
    print_ratio("S11   ", p);
    print_ratio("S21   ", q);
    out_str("|A2|   ");
    out_fixed(sqrt(r.a2.re * r.a2.re + r.a2.im * r.a2.im), 0);
    out_crlf();
    out_str("gain   band ");
    out_u32(r.gain_band);
    out_str(", port 2 ");
    out_u32(r.gain_used);
    out_line(r.clipped ? ", clipped" : "");
}

static void cmd_gains(int argc, char **argv)
{
    double g[4];
    if (engine_gains(g, true) != 0) {
        out_line("gain measurement failed");
        return;
    }
    for (int i = 0; i < 4; i++) {
        out_str("gain ");
        out_u32((uint32_t)i);
        out_str(": |A2| ");
        out_fixed(g[i] / 1e6, 3);  /* in millions: the number printer stops at 4e9 */
        out_str(" M  ");
        out_fixed(g[1] > 0 ? 20 * log10(g[i] / g[1]) : 0, 2);
        out_line(" dB from step 1");
    }
}

/* `settle [us]`: the receiver's settling waits (after a change of frequency, before port 2), 100 to
 * 5000 microseconds; without a number it prints them. For measuring how short they may be. */
static void cmd_settle(int argc, char **argv)
{
    uint32_t us;
    if (argc == 1 && number(argv[0], 100, 5000, &us)) {
        engine_settle_us(us);
        return;
    }
    if (argc != 0) {
        out_line("usage: settle [100-5000] (microseconds)");
        return;
    }
    out_u32(engine_settle_us(0));
    out_crlf();
}

static void cmd_ifsign(int argc, char **argv)
{
    if (argc == 1 && (strcmp(argv[0], "1") == 0 || strcmp(argv[0], "-1") == 0)) {
        detector_init(argv[0][0] == '-' ? -1 : 1);
        return;
    }
    out_str("usage: ifsign [1|-1], now ");
    out_i32(detector_sign());
    out_crlf();
}


/* `pause` and `resume`, as in the stock firmware: the analyser stops or starts sweeping by itself
 * (while a host is talking it waits in any case). */
static void cmd_pause(int argc, char **argv) { app_host_run(false); }
static void cmd_resume(int argc, char **argv) { app_host_run(true); }

/* `touch`: the touch calibration's coefficients; `touch cal` puts the four crosses on the screen. */
static void cmd_touch(int argc, char **argv)
{
    if (argc == 1 && strcmp(argv[0], "cal") == 0) {
        app_do(A_TOUCH_SETUP, 0);
        return;
    }
    if (argc != 0) {
        out_line("usage: touch [cal]");
        return;
    }
    uint16_t x, y;
    out_str(app.k.touch_ok ? "calibrated" : "not calibrated, using");
    for (int i = 0; i < 6; i++) {
        out_char(' ');
        out_i32(app.k.touch[i]);
    }
    out_crlf();
    if (!engine_touch(&x, &y)) return;
    out_str("down raw ");
    out_u32(x);
    out_char(' ');
    out_u32(y);
    out_crlf();
}

/* `tap {x} {y}` and `key left|ok|right|back`: as a finger or a key would, for testing the screens
 * from a computer. */
static void cmd_tap(int argc, char **argv)
{
    uint32_t x, y;
    if (argc != 2 || !number(argv[0], 0, GFX_W - 1, &x) || !number(argv[1], 0, GFX_H - 1, &y)) {
        out_line("usage: tap {x} {y}");
        return;
    }
    app_draw();  /* the buttons of the screen as it is now */
    app_tap((int)x, (int)y);
}

static void cmd_key(int argc, char **argv)
{
    static const char *const names[] = {"left", "ok", "right", "back"};
    for (int k = 0; argc == 1 && k < 4; k++)
        if (strcmp(argv[0], names[k]) == 0) {
            app_draw();
            app_key((enum key)k);
            return;
        }
    out_line("usage: key left|ok|right|back");
}

/* `marker`: Full VNA's markers that are on, as "n index frequency". `marker n` makes it the active
 * one; `marker n on|off`, `marker n {index}`, `marker n freq {Hz}`, `marker n swr` (it follows the
 * lowest SWR). */
static void cmd_marker(int argc, char **argv)
{
    static const char *const usage = "usage: marker [1-4] [on|off|swr|{index}|freq {Hz}]";
    struct setup *s = &app.k.set[T_VNA];
    uint32_t n, v;
    if (argc == 0) {
        for (int k = 0; k < 4; k++) {
            if (!s->mk[k].on) continue;
            uint32_t f = s->mk[k].f;
            out_u32((uint32_t)k + 1);
            out_char(' ');
            out_u32(f <= s->a ? 0 : f >= s->b ? s->n - 1u : (uint32_t)(((uint64_t)(f - s->a) * (s->n - 1u) + (s->b - s->a) / 2) / (s->b - s->a)));
            out_char(' ');
            out_u32(f);
            out_crlf();
        }
        return;
    }
    if (!number(argv[0], 1, 4, &n)) {
        out_line(usage);
        return;
    }
    struct marker *m = &s->mk[n - 1];
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "on") == 0)) {
        m->on = 1;
        s->active = (uint8_t)(n - 1);
    } else if (argc == 2 && strcmp(argv[1], "off") == 0) {
        int other = -1;
        for (int k = 3; k >= 0; k--)
            if (k != (int)n - 1 && s->mk[k].on) other = k;
        if (other < 0) {
            out_line("marker: one stays on");
            return;
        }
        m->on = 0;
        if (s->active == n - 1) s->active = (uint8_t)other;
    } else if (argc == 2 && strcmp(argv[1], "swr") == 0) {
        m->on = m->follow = 1;
    } else if (argc == 3 && strcmp(argv[1], "freq") == 0 && number(argv[2], s->a, s->b, &v)) {
        *m = (struct marker){v, 1, 0};
    } else if (argc == 2 && number(argv[1], 0, s->n - 1u, &v)) {
        *m = (struct marker){sweep_frequency(s->a, s->b, s->n, (uint16_t)v), 1, 0};
    } else {
        out_line(usage);
        return;
    }
    app_changed();
}

/* `trace`: Full VNA's four traces as "n format channel"; `trace n logmag|phase|smith|delay|swr
 * [channel]`, `trace n on|off`, `trace n channel 0|1`. */
static void cmd_trace(int argc, char **argv)
{
    static const char *const usage = "usage: trace [0|1|2|3] [logmag|phase|smith|delay|swr|on|off|channel] [{channel}]";
    static const char *const words[FORMATS] = {"swr", "logmag", "smith", "phase", "r", "x", "z", "delay", "logmag", "phase", "delay"};
    struct setup *s = &app.k.set[T_VNA];
    uint32_t t, ch;
    if (argc == 0) {
        for (int k = 0; k < 4; k++) {
            if (!s->tr[k].on) continue;
            out_u32((uint32_t)k);
            out_char(' ');
            out_str(words[s->tr[k].format]);
            out_line(s->tr[k].format >= F_S21 ? " 1" : " 0");
        }
        return;
    }
    if (argc < 2 || argc > 3 || !number(argv[0], 0, 3, &t) || (argc == 3 && !number(argv[2], 0, 1, &ch))) {
        out_line(usage);
        return;
    }
    struct trace_set *q = &s->tr[t];
    const char *w = argv[1];
    if (strcmp(w, "channel") == 0 && argc == 3) w = words[q->format];
    if (argc < 3) ch = q->format >= F_S21;
    if (strcmp(w, "on") == 0 || strcmp(w, "off") == 0) {
        q->on = w[1] == 'n';
        app_changed();
        return;
    }
    int f = -1;
    for (int k = 0; k < FORMATS; k++)
        if (strcmp(w, words[k]) == 0 && (f < 0 || (ch && k >= F_S21))) f = k;
    if (f < 0) {
        out_line(usage);
        return;
    }
    for (int k = 0; f == F_SMITH && k < 4; k++)
        if (k != (int)t && s->tr[k].format == F_SMITH) s->tr[k] = (struct trace_set){s->tr[k].on, F_SWR, 0};
    *q = (struct trace_set){1, (uint8_t)f, 0};
    app_changed();
}

/* `saveconfig`: keeps the settings now (they are kept by themselves once left alone a while).
 * Nothing printed when it worked. */
static void cmd_saveconfig(int argc, char **argv)
{
    const char *why = app_save_settings();
    if (why) {
        out_str("saveconfig: ");
        out_line(why);
    }
}

/* `beep on|off`, as in the stock firmware: the click on each touch; without a word it prints it. */
static void cmd_beep(int argc, char **argv)
{
    if (argc == 1 && (strcmp(argv[0], "on") == 0 || strcmp(argv[0], "off") == 0)) {
        app.k.beep = argv[0][1] == 'n';
        return;
    }
    if (argc == 0) {
        out_line(app.k.beep ? "on" : "off");
        return;
    }
    out_line("usage: beep on/off");
}

/* `cwfreq {Hz}`: one frequency, measured over and over (a sweep that starts and stops there). */
static void cmd_cwfreq(int argc, char **argv)
{
    uint32_t f;
    if (argc != 1 || !number(argv[0], ENGINE_MIN_HZ, ENGINE_MAX_HZ, &f)) {
        out_line("usage: cwfreq {frequency(Hz)}");
        return;
    }
    if (!app_host_range(f, f, sweep_now.points)) out_line(BUSY);
}

/* `drive`: the SPI flash's FAT volume (the bootloader's drive): the chip's ID, the
 * layout, and the root directory as "name size". `drive read {sector} {count}`: count sectors (1 to
 * 2048) as raw bytes, framed as `capture`: the echo and a line end, count x 512 bytes, the prompt. */
static void list_one(const char *name, uint32_t size, uint8_t attributes, uint16_t cluster, void *ctx)
{
    (void)cluster;
    (void)ctx;
    out_str(name);
    out_str(attributes & 0x10 ? " folder" : " ");
    if (!(attributes & 0x10)) out_u32(size);
    out_crlf();
}

static void cmd_drive(int argc, char **argv)
{
    uint32_t first, n;
    if (argc == 3 && strcmp(argv[0], "read") == 0 && number(argv[1], 0, 32767, &first) && number(argv[2], 1, 2048, &n)) {
        static uint8_t buf[512];
        for (uint32_t s = first; s < first + n; s++) {
            if (!engine_drive_read(s, buf)) memset(buf, 0xFF, sizeof buf);
            out_write((const char *)buf, sizeof buf);
        }
        return;
    }
    if (argc != 0) {
        out_line("usage: drive [read {sector} {count}]");
        return;
    }
    out_str("id ");
    out_hex(engine_drive_id(), 4);
    out_crlf();
    struct drive_info d;
    const char *why = drive_info(&d);
    if (why) {
        out_str("drive: ");
        out_line(why);
        return;
    }
    out_str("fat");
    out_u32(d.fat_bits);
    out_str(", ");
    out_u32(d.sectors);
    out_str(" sectors, ");
    out_u32(d.per_cluster);
    out_str(" a cluster, ");
    out_u32(d.clusters);
    out_str(" clusters, ");
    out_u32(d.fats);
    out_str(" FATs of ");
    out_u32(d.fat_sectors);
    out_str(", root at ");
    out_u32(d.root_sector);
    out_str(" (");
    out_u32(d.root_entries);
    out_str(" entries), data at ");
    out_u32(d.data_sector);
    out_crlf();
    drive_list(list_one, 0);
}

/* `files`: the plain files in the drive's root as "NAME size", then "free {bytes}": what saved
 * sweeps can still take (what is kept free for updates left out). `file read NAME`: its bytes,
 * framed as `capture` (the echo, exactly its size in bytes, the prompt); the size is the one
 * `files` gave. `file delete NAME`: one this firmware wrote. `file save`: the sweep on the screen as
 * the next SWEEPnnn.S1P or .S2P, and its name. A refusal is "file ...: why". */
static void list_plain(const char *name, uint32_t size, uint8_t attributes, uint16_t cluster, void *ctx)
{
    (void)cluster;
    (void)ctx;
    if (attributes & 0x1E) return;  /* hidden, system, label, folder */
    out_str(name);
    out_char(' ');
    out_u32(size);
    out_crlf();
}

static void cmd_files(int argc, char **argv)
{
    if (argc != 0) {
        out_line("usage: files");
        return;
    }
    if (drive_list(list_plain, 0) < 0) {
        out_line("files: the drive can't be read");
        return;
    }
    int32_t room = drive_free_bytes();
    out_str("free ");
    out_u32(room > (int32_t)SAVED_KEEP_FREE ? (uint32_t)room - SAVED_KEEP_FREE : 0);
    out_crlf();
}

static void file_out(const uint8_t *p, uint32_t n) { out_write((const char *)p, n); }

static void cmd_file(int argc, char **argv)
{
    const char *why = 0;
    if (argc == 2 && strcmp(argv[0], "read") == 0) {
        if (drive_read_file(argv[1], file_out) < 0) out_line("file read: no such file");
        return;
    }
    if (argc == 2 && strcmp(argv[0], "delete") == 0) {
        /* Itself it may go (its entry goes first); nothing else while it waits. */
        char want[13];
        size_t k = 0;
        for (; argv[1][k] && k < 12; k++) want[k] = (char)(argv[1][k] >= 'a' && argv[1][k] <= 'z' ? argv[1][k] - 32 : argv[1][k]);
        want[k] = 0;
        why = strcmp(want, "UPDATE.BIN") != 0 && drive_has("UPDATE.BIN") ? "a firmware update is waiting: restart first" : drive_delete(argv[1]);
    } else if (argc == 1 && strcmp(argv[0], "save") == 0) {
        struct saved q;
        memset(&q, 0, sizeof q);
        app_describe(&q);
        app_host_data();
        why = saved_write(&q);
        if (!why) {
            char name[13] = "SWEEP000.S1P";
            for (int k = 7, v = q.number; k > 4; k--, v /= 10) name[k] = (char)('0' + v % 10);
            if (q.s2p) name[10] = '2';
            out_line(name);
        }
    } else {
        out_line("usage: file read|delete {NAME} | file save");
        return;
    }
    if (why) {
        out_str("file ");
        out_str(argv[0]);
        out_str(": ");
        out_line(why);
    }
}

/* `update {size} {crc32}`: a new firmware for the bootloader, written as update.bin on its drive;
 * it takes it at the next start (`restart`). size bytes follow in pieces of UPDATE_PIECE: the
 * analyser answers "ready" once it has checked what it can, then "ok" after each piece, so the host
 * never sends more than the receive buffer holds; the CRC-32 is storage_crc32's, in hex. Before a
 * byte goes to the drive: the size (1 KB up to the stock firmware's limit), and in the first piece
 * the stack pointer inside RAM and the reset vector inside the image, as tools/check_image.py does.
 * No byte for UPDATE_WAIT_MS ends it. A refusal is "update: why"; the end, "update: written". */
#ifdef BOARD_H4
#define MODE_NAME "update mode (DFU)"
#else
#define MODE_NAME "bootloader"
#endif
#if MODEL_UPDATE_MODE
static void cmd_update(int argc, char **argv) { out_line("update: this model takes new firmware in its " MODE_NAME "; `dfu` starts that"); }
static void cmd_dfu(int argc, char **argv)
{
    out_line("starting the " MODE_NAME);
    engine_dfu();
}
#endif
#ifdef BOARD_H4
static void cmd_generator(int argc, char **argv)
{
    uint32_t n;
    if (argc == 1 && number(argv[0], 0, GENERATORS - 1, &n)) {
        app.k.generator = (uint8_t)n;
        engine_generator((int)n);
        app_changed();
    }
    out_str("generator [0|1|2], now ");
    out_u32(app.k.generator);
    out_char(' ');
    out_line(generator_names[app.k.generator]);
}
#endif
#if !MODEL_UPDATE_MODE
#define UPDATE_PIECE 256u
#define UPDATE_MAX 229376u
#define UPDATE_WAIT_MS 3000u

static const char *update_receive(uint8_t *buf, uint32_t n)
{
    uint32_t last = engine_millis();
    for (uint32_t got = 0; got < n;) {
        int c = engine_getc();
        if (c >= 0) {
            buf[got++] = (uint8_t)c;
            last = engine_millis();
        } else if (engine_millis() - last > UPDATE_WAIT_MS) {
            return "the bytes stopped coming";
        }
    }
    return 0;
}

static void cmd_update(int argc, char **argv)
{
    uint32_t size, crc;
    char *end = 0;
    if (argc != 2 || !number(argv[0], 1024, UPDATE_MAX, &size) || !*argv[1] ||
        (crc = (uint32_t)strtoul(argv[1], &end, 16), *end)) {
        out_line("usage: update {size, 1024 to 229376} {crc32, hex}");
        return;
    }
    const char *why = drive_create_begin("UPDATE.BIN", size, 0);
    if (why) {
        out_str("update: ");
        out_line(why);
        return;
    }
    out_line("ready");
    app_updating(0, size);
    static uint8_t piece[UPDATE_PIECE];
    for (uint32_t done = 0; done < size && !why; done += UPDATE_PIECE) {
        uint32_t n = size - done < UPDATE_PIECE ? size - done : UPDATE_PIECE;
        why = update_receive(piece, n);
        if (!why && done == 0) {
            uint32_t sp = (uint32_t)piece[0] | (uint32_t)piece[1] << 8 | (uint32_t)piece[2] << 16 | (uint32_t)piece[3] << 24;
            uint32_t pc = (uint32_t)piece[4] | (uint32_t)piece[5] << 8 | (uint32_t)piece[6] << 16 | (uint32_t)piece[7] << 24;
            if (sp < 0x20000400u || sp > 0x20010000u) why = "not a firmware for this analyser (its stack isn't in RAM)";
            else if (!(pc & 1) || pc < 0x08010000u || pc >= 0x08010000u + size) why = "not a firmware for this analyser (its start isn't inside it)";
        }
        if (!why) why = drive_create_write(piece, n);
        if (!why) {
            out_line("ok");
            app_updating(done + n, size);
        }
    }
    if (!why) why = drive_create_finish(crc);
    app_update_ended(why);
    if (why) {
        drive_create_abandon();
        out_str("update: ");
        out_line(why);
        return;
    }
    out_line("update: written; `restart` installs it");
}

#endif

/* `restart`: the analyser starts again, through the bootloader (which installs update.bin). */
static void cmd_restart(int argc, char **argv)
{
    if (argc != 0) {
        out_line("usage: restart");
        return;
    }
    out_line("restarting");
    engine_restart();
}

/* `capture`: the screen as the stock firmware sends it: 800 x 480 pixels, RGB565 low byte first.
 * It is drawn again row by row rather than read back from the display. */
static void cmd_capture(int argc, char **argv)
{
    uint16_t row[SCREEN_W];
    app_draw();
    for (int y = 0; y < SCREEN_H; y++) {
        gfx_row(y, row);
        out_write((const char *)row, SCREEN_W * 2);
    }
}

const struct shell_cmd commands[] = {
    {"help", "lists all the registered commands", cmd_help},
    {"version", "usage: Show firmware version", cmd_version},
    {"info", "usage: firmware and board info", cmd_info},
    {"SN", "usage: MCU unique ID", cmd_sn},
    {"LCD_ID", "usage: LCD ID", cmd_lcd_id},
    {"resolution", "usage: LCD resolution", cmd_resolution},
    {"lcd", "usage: lcd regs|id|rd|reg|cmd|data|bcr|btr|bwtr|reset|init|fill|pix (display bring-up)", cmd_lcd},
    {"pwm", "usage: pwm {0.0-1.0}", cmd_pwm},
    {"sweep", "usage: sweep [start(Hz)] [stop(Hz)] [points]", cmd_sweep},
    {"cal", "usage: cal [load|open|short|thru|isoln|done|reset|on|off]", cmd_cal},
    {"frequencies", "usage: frequencies", cmd_frequencies},
    {"scan", "usage: scan {start(Hz)} {stop(Hz)} [points] [outmask]", cmd_scan},
    {"vbat", "usage: show battery level", cmd_vbat},
    {"ratios", "usage: ratios {frequency(Hz)}: the receiver states as ratios", cmd_ratios},
    {"gains", "usage: gains: measure the four gain steps at 2.6 GHz", cmd_gains},
    {"ifsign", "usage: ifsign [1|-1]: direction of the detector's rotation", cmd_ifsign},
    {"settle", "usage: settle [100-5000]: the receiver's settling waits, microseconds", cmd_settle},
    {"data", "usage: data [array]", cmd_data},
    {"avg", "usage: avg [1-16]: measurements averaged per point", cmd_avg},
    {"capture", "usage: capture", cmd_capture},
    {"drive", "usage: drive [read {sector} {count}]: the SPI flash's FAT volume", cmd_drive},
    {"update", "usage: update {size} {crc32}: a new firmware, written as update.bin on the drive", cmd_update},
    {"files", "usage: files: the files on the drive, and the room left", cmd_files},
    {"file", "usage: file read|delete {NAME} | file save: a file on the drive", cmd_file},
#if MODEL_UPDATE_MODE
    {"dfu", "usage: dfu: the update mode, as with the jog held while switching on", cmd_dfu},
#endif
#ifdef BOARD_H4
    {"generator", "usage: generator [0-2]: which signal chip is fitted: Si5351, MS5351 or SWC5351", cmd_generator},
#endif
    {"restart", "usage: restart: start again through the bootloader (it installs update.bin)", cmd_restart},
    {"marker", "usage: marker [1-4] [on|off|swr|{index}|freq {Hz}]", cmd_marker},
    {"trace", "usage: trace [0|1|2|3] [logmag|phase|smith|delay|swr|on|off|channel] [{channel}]", cmd_trace},
    {"cwfreq", "usage: cwfreq {frequency(Hz)}", cmd_cwfreq},
    {"beep", "usage: beep on/off", cmd_beep},
    {"saveconfig", "usage: saveconfig: keep the settings for the next power-on", cmd_saveconfig},
    {"pause", "usage: pause: stop sweeping by itself", cmd_pause},
    {"resume", "usage: resume: sweep by itself when no host is talking", cmd_resume},
    {"touch", "usage: touch [cal]: the touch calibration", cmd_touch},
    {"tap", "usage: tap {x} {y}: as a finger on the screen", cmd_tap},
    {"key", "usage: key left|ok|right|back: as a key on the case", cmd_key},
    {"save", "usage: save {id}", cmd_save},
    {"recall", "usage: recall {id}", cmd_recall},
    {"flash", "usage: flash test", cmd_flash},
    {NULL, NULL, NULL},
};
