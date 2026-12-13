/* The NanoVNA V2's binary commands on USB (its user manual, appendix I; the LiteVNA's are the same and a few more): the
 * computer reads and writes registers, and reads the sweep from one of them as records of 32 bytes.
 *
 * They share the port with the shell. Between two lines a byte below 0x40 starts a binary command, and the letter a line
 * begins with never is one; a bare CR is the command "indicate", which those programs open with, and answers '2'. */
#include "v2_protocol.h"

#include "model.h"
#include "shell.h"

#if MODEL_V2_PROTOCOL
#include <stdbool.h>
#include <string.h>

#include "app.h"
#include "engine.h"
#include "gfx.h"
#include "out.h"
#include "sweep.h"

enum { INDICATE = 0x0D, READ = 0x10, READ_FIFO = 0x18, WRITE = 0x20, WRITE_FIFO = 0x28 };
enum {
    START = 0x00, STEP = 0x10, POINTS = 0x20, REPEATS = 0x22, FIFO = 0x30, AVERAGE = 0x40, MILLIVOLTS = 0x5C, UNIQUE = 0xD0,
    SCREENSHOT = 0xEE, REBOOT = 0xEF, VERSIONS = 0xF0,
};
#define REBOOT_MAGIC 0x5E
/* A record's forward wave. Readings without a calibration can be ten times that, and have to fit 32 bits. */
#define ONE (1 << 27)

static uint8_t regs[256];
static struct { uint8_t op, got, need, data[10]; uint8_t skip; } in;
static struct { uint16_t index, repeat; bool shown; int cal; } at;

static uint64_t number(uint8_t r, int n)
{
    uint64_t v = 0;
    while (n--) v = v << 8 | regs[(uint8_t)(r + n)];
    return v;
}

static void fill(void)
{
    static const uint8_t versions[5] = MODEL_V2_VERSION;
    memcpy(regs + VERSIONS, versions, sizeof versions);
    char id[25];
    engine_uid(id);
    for (int i = 0; i < 24; i += 2) {
        int v = 0;
        for (int k = 0; k < 2; k++) v = v << 4 | (id[i + k] >= 'A' ? (id[i + k] & ~32) - 'A' + 10 : id[i + k] - '0');
        regs[UNIQUE + (i / 8) * 4 + 3 - i / 2 % 4] = (uint8_t)v;   /* each word low byte first */
    }
    uint32_t mv = MODEL_BATTERY ? engine_battery_mv() : 0;
    regs[MILLIVOLTS] = (uint8_t)mv;
    regs[MILLIVOLTS + 1] = (uint8_t)(mv >> 8);
    regs[AVERAGE] = sweep_averaging();
}

static void put32(uint8_t *p, int32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)((uint32_t)v >> (8 * i));
}
static int32_t scaled(double v)
{
    v *= ONE;
    return v > 2147483000.0 ? 2147483000 : v < -2147483000.0 ? -2147483000 : (int32_t)v;
}

/* One record: the next of the sweep in the registers, which goes round and round. */
static void record(void)
{
    uint64_t start = number(START, 8), step = number(STEP, 8);
    uint16_t n = (uint16_t)number(POINTS, 2), repeats = (uint16_t)number(REPEATS, 2);
    if (!n) n = 1;
    if (at.index >= n) at.index = 0;
    if (at.index == 0 && at.repeat == 0) {
        uint64_t stop = start + step * (n - 1u);
        bool fits = start >= ENGINE_MIN_HZ && stop <= ENGINE_MAX_HZ && stop >= start && step <= ENGINE_MAX_HZ;
        /* A sweep the screen can hold is shown there, as the shell's `scan` is. */
        at.shown = fits && n >= SWEEP_MIN_POINTS && n <= SWEEP_MAX_POINTS && step > 0 && app_host_range((uint32_t)start, (uint32_t)stop, n);
        at.cal = fits && cal_enabled() ? cal_for((uint32_t)start, (uint32_t)stop, false) : -1;
    }
    uint64_t f = start + step * at.index;
    struct cplx p = {0, 0}, q = {0, 0};
    if (f >= ENGINE_MIN_HZ && f <= ENGINE_MAX_HZ && sweep_measure((uint32_t)f, true, &p, &q) == 0)
        cal_correct(at.cal, (uint32_t)f, p, q, &p, &q);
    uint8_t r[32] = {0};
    put32(r, ONE);
    put32(r + 8, scaled(p.re));
    put32(r + 12, scaled(p.im));
    put32(r + 16, scaled(q.re));
    put32(r + 20, scaled(q.im));
    r[24] = (uint8_t)at.index;
    r[25] = (uint8_t)(at.index >> 8);
    uint8_t sum = 0x46;
    for (int i = 0; i < 31; i++) sum = (uint8_t)((sum ^ ((sum << 1) | 1)) ^ r[i]);
    r[31] = sum;
    out_write((const char *)r, sizeof r);
    if (at.shown) sweep_store(at.index, n, p, q);
    if (++at.repeat < repeats) return;
    at.repeat = 0;
    if (++at.index < n) return;
    at.index = 0;
    if (at.shown) app_host_swept(true, at.cal);
}

static void records(uint32_t n)
{
    if (!n) n = (uint32_t)number(POINTS, 2) * (number(REPEATS, 2) ? (uint32_t)number(REPEATS, 2) : 1);
    while (n--) {
        uint32_t from = engine_millis();
        if (!engine_host_connected() || app_host_tick()) return;
        record();
        if (engine_millis() - from > 2000) return;   /* nobody takes them */
    }
}

static void screenshot(void)
{
    static const uint8_t head[5] = {SCREEN_W & 255, SCREEN_W >> 8, SCREEN_H & 255, SCREEN_H >> 8, 16};
    uint16_t row[SCREEN_W];
    app_draw();
    out_write((const char *)head, sizeof head);
    for (int y = 0; y < SCREEN_H; y++) {
        gfx_row(y, row);
        for (int x = 0; x < SCREEN_W; x++) row[x] = (uint16_t)(row[x] << 8 | row[x] >> 8);   /* high byte first */
        out_write((const char *)row, sizeof row);
    }
}

static void run(void)
{
    const uint8_t r = in.data[0];
    if (in.op == READ_FIFO) {
        if (r == FIFO) records(in.data[1]);
    } else if (in.op < READ_FIFO) {
        uint8_t v[8];
        int n = 1 << (in.op - READ);
        fill();
        for (int i = 0; i < n; i++) v[i] = regs[(uint8_t)(r + i)];
        out_write((const char *)v, (size_t)n);
    } else if (in.op == WRITE_FIFO) {
        in.skip = in.data[1];
    } else {
        for (int i = 0; i < 1 << (in.op - WRITE); i++) regs[(uint8_t)(r + i)] = in.data[1 + i];
        if (r < FIFO + 1) at.index = at.repeat = 0;
        if (r == AVERAGE) sweep_set_averaging(regs[AVERAGE]);
        if (r == SCREENSHOT) screenshot();
        if (r == REBOOT && regs[REBOOT] == REBOOT_MAGIC) {
            regs[REBOOT] = 0;
            engine_dfu();
        }
    }
}

/* True when the byte belonged to a binary command. */
static bool take(uint8_t c)
{
    if (in.skip) {
        in.skip--;
        return true;
    }
    if (in.op) {
        in.data[in.got++] = c;
        if (in.got < in.need) return true;
        run();
        in.op = 0;
        return true;
    }
    if (!shell_idle() || c >= 0x40) return false;
    in.got = 0;
    in.need = (c >= READ && c < READ + 4) ? 1 : c == READ_FIFO || c == WRITE_FIFO ? 2 : c >= WRITE && c < WRITE + 4 ? (uint8_t)(1 + (1 << (c - WRITE))) : 0;
    if (in.need) in.op = c;
    else if (c == INDICATE) out_char('2');
    return true;
}
#endif

void host_input(uint8_t c)
{
#if MODEL_V2_PROTOCOL
    if (take(c)) return;
#endif
    shell_input((char)c);
}
