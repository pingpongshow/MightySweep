/* The analyser on a computer: the firmware's own code (src/common) on a simulated receiver, flash,
 * drive, touch panel and keys. It reads commands from its standard input, a line each:
 *
 *   dut NAME       what is on the ports: ant load open short coax coaxs coaxf thru amp ind cap chk fil none
 *   len PERCENT    the antenna's length against the one tuned to 14.175 MHz; cab METRES the cable's
 *   fixture 0|1    ind, cap and chk between the ports instead of on port 1; pad DB after the part
 *   tap X Y | drag X Y X Y | key left|ok|right|back | hold MS key   through the panel and the keys
 *   wait MS | settle   time goes by; settle: until a whole sweep is in and drawn
 *   find TEXT      taps the button that says TEXT (exactly, the first of its lines)
 *   shot FILE.png | raw FILE   the display; send TEXT   a line from a computer on USB
 *   text           everything written on the display, in one line
 *   state          one line about the app; flash FILE | drive FILE   kept in that file from here on
 *   serve PATH     a serial port at PATH (a link to a pseudo-terminal), in real time, until killed
 *
 * Time is simulated, and goes by as the analyser's would. */
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <util.h>

#include "app.h"
#include "calibration.h"
#include "commands.h"
#include "drive_window.h"
#include "engine.h"
#include "flash_window.h"
#include "gfx.h"
#include "out.h"
#include "shell.h"
#include "storage.h"
#include "tools.h"
#include "v2_protocol.h"

#define M 1e6
#define PI M_PI

static uint64_t now_us;
static int master = -1;       /* serving: real time */
static uint32_t started_ms;
static uint64_t real_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static void spend(uint32_t us)
{
    now_us += us;
    if (master >= 0) usleep(us);
}
uint32_t engine_micros(void) { return (uint32_t)(master >= 0 ? real_us() : now_us); }
uint32_t engine_millis(void) { return master >= 0 ? started_ms + (uint32_t)(real_us() / 1000) : (uint32_t)(now_us / 1000); }

/* ---- what is on the ports (the mockup's parts) ---- */

static char dut[16] = "ant";
static double len, cab_m = 20.3, pad;
static bool series;

static struct cplx pol(double r, double t) { return (struct cplx){r * cos(t), r * sin(t)}; }
static struct cplx one = {1, 0};
static struct cplx times(struct cplx a, double k) { return (struct cplx){a.re * k, a.im * k}; }
static bool is(const char *s) { return strcmp(dut, s) == 0; }

static struct cplx coax(double f, double x)
{
    return pol(pow(10, -2 * x / 100 * (1.42 * sqrt(f / M) + .018 * f / M) / 20), -4 * PI * f * x / (.66 * 299792458.0));
}

static void truth(double f, struct cplx *g, struct cplx *t)
{
    const double w = 2 * PI * f;
    struct cplx z = {0, 0};
    bool part = true;
    *t = (struct cplx){1e-4, 0};
    if (is("load")) { *g = (struct cplx){0, 0}; return; }
    if (is("open") || is("none")) { *g = one; return; }
    if (is("short")) { *g = (struct cplx){-1, 0}; return; }
    if (is("coax")) { *g = times(coax(f, cab_m), .99); return; }
    if (is("coaxs")) { *g = times(coax(f, cab_m), -.99); return; }
    if (is("coaxf")) { *g = c_add(times(coax(f, cab_m * .6), .32), times(coax(f, cab_m), .99 * .9)); return; }
    if (is("thru")) { *g = (struct cplx){0, 0}; *t = one; return; }
    if (is("amp")) {
        *g = (struct cplx){.16, -.1};
        *t = pol(7.95 / sqrt(1 + pow(f / (90 * M), 2)) / sqrt(1 + pow(.4 * M / f, 2)), PI - f / (90 * M));
        return;
    }
    if (is("fil")) {
        double x = 14.2 / 1.1 * (f / (14.2 * M) - 14.2 * M / f);
        struct cplx s = {0, x}, s2 = c_mul(s, s), d = c_mul((struct cplx){1, x}, (struct cplx){s2.re + 1, s2.im + x});
        *g = times(c_div(c_mul(s2, s), d), .985);
        *t = c_add(times(c_div(one, d), .93), (struct cplx){6e-5, 0});
        return;
    }
    if (is("ind")) z = c_div(one, c_add(c_div(one, (struct cplx){w * 15e-6 / 85, w * 15e-6}), (struct cplx){0, w * 4e-12}));
    else if (is("cap")) z = (struct cplx){.45, w * 40e-9 - 1 / (w * 1e-9)};
    else if (is("chk")) {
        double l = 48e-6, c = 1 / (pow(2 * PI * 12 * M, 2) * l);
        z = c_div(one, (struct cplx){1.0 / 4000, w * c - 1 / (w * l)});
    } else part = false;
    if (part && series) {
        struct cplx q = c_add(z, (struct cplx){100, 0});
        *g = c_div(z, q);
        *t = c_div((struct cplx){100, 0}, q);
        return;
    }
    if (!part) {
        static const double res[][3] = {{7.15, 46, 20}, {14.175, 52, 22}, {21.2, 48, 20}, {28.5, 54, 18}, {146, 49, 20}, {435, 50, 17}};
        struct cplx y = {0, 0};
        for (int i = 0; i < 6; i++) {
            double c = res[i][0] * M / (1 + len / 100);
            y = c_add(y, c_div(one, (struct cplx){res[i][1], res[i][1] * res[i][2] * (f / c - c / f)}));
        }
        z = c_div(one, y);
    }
    *g = c_div(c_sub(z, (struct cplx){50, 0}), c_add(z, (struct cplx){50, 0}));
}

static uint32_t seed = 1;
static double noise(void)  /* about a triangle, -1 to 1 */
{
    double v = 0;
    for (int i = 0; i < 2; i++) {
        seed = seed * 1664525u + 1013904223u;
        v += (seed >> 8) / 16777216.0;
    }
    return v - 1;
}

int engine_measure(uint32_t f, bool with_s21, struct reading *r)
{
    struct cplx g, t, a2 = times(pol(1, 1 + f * 2e-9), 4e6);
    truth(f, &g, &t);
    t = times(t, pow(10, -pad / 20));
    /* The analyser's own errors: directivity, source match, tracking, the paths' delays. */
    struct cplx e00 = pol(.06 + f * 2e-11, -f * 3e-9), e11 = pol(.05 + f * 3e-11, 1 - f * 4e-9), e10 = pol(.93, -2 * PI * f * .35e-9),
                et = pol(.9 * pow(10, port2_typical(f) / 20), -2 * PI * f * .5e-9), ex = {2e-5, 1e-5};
    struct cplx m = c_add(e00, c_div(c_mul(e10, g), c_sub(one, c_mul(e11, g))));
    struct cplx n = c_add(ex, c_div(c_mul(et, t), c_sub(one, c_mul(e11, g))));
    m = c_add(m, (struct cplx){noise() * .0012, noise() * .0012});
    n = c_add(n, (struct cplx){noise() * .00004, noise() * .00004});
    memset(r, 0, sizeof *r);
    r->a3 = times(a2, .1);
    r->a1 = c_add(c_mul(m, a2), r->a3);
    r->a2 = a2;
    double size = c_abs(n) / c_abs(et);
    if (size > 1.4) {
        n = times(n, (1.4 + fmin(.5, (size - 1.4) * .08)) / size);
        r->clipped = with_s21;
    }
    r->a4 = c_mul(n, a2);
    if (!MODEL_S21) r->a4 = (struct cplx){0, 0};
    spend(with_s21 ? 13000 : 7000);  /* as measured on the analyser */
    return 0;
}

int engine_gains(double g[4], bool again)
{
    for (int i = 0; i < 4; i++) g[i] = 1e6 * pow(3, i);
    return 0;
}
uint32_t engine_settle_us(uint32_t set)
{
    static uint32_t us = 500;
    if (set) us = set;
    return us;
}

/* ---- identity ---- */

static uint32_t battery = 3960;
uint32_t engine_battery_mv(void) { return battery; }
void engine_uid(char out[25]) { strcpy(out, "000000000000000000000000"); }
#ifdef BOARD_H4
uint32_t engine_mcu_idcode(void) { return 0x10016422; }
uint32_t engine_flash_size_kb(void) { return 256; }
#elif defined(BOARD_V2)
uint32_t engine_mcu_idcode(void) { return 0x13030414; }
uint32_t engine_flash_size_kb(void) { return 256; }
#elif defined(BOARD_LITEVNA64)
uint32_t engine_mcu_idcode(void) { return 0x70050346; }
uint32_t engine_flash_size_kb(void) { return 1024; }
#else
uint32_t engine_mcu_idcode(void) { return 0x70050344; }
uint32_t engine_flash_size_kb(void) { return 1024; }
#endif
#ifdef BOARD_LITEVNA64
uint32_t engine_lcd_id(void) { return 0; }
#else
uint32_t engine_lcd_id(void) { return 0x008000; }
#endif
void engine_lcd_probe(int argc, char **argv) { out_line("lcd: simulated"); }
bool engine_host_connected(void) { return master >= 0; }
bool engine_si5351_ok(void) { return true; }
const char *engine_chips(void) { return "Si5351, simulated"; }
bool engine_crystal_ok(void) { return true; }
void engine_restart(void) { fprintf(stderr, "sim: restart\n"); }
static double duty = .7;
void engine_backlight(double d) { duty = d; }
double engine_backlight_duty(void) { return duty; }
#ifdef BOARD_H4
const char *const generator_names[GENERATORS] = {"Si5351", "MS5351", "SWC5351"};
void engine_generator(int kind) { (void)kind; }
#endif
#ifdef MODEL_TURNED
static bool turned;
void engine_screen_turn(bool t) { turned = t; }
#endif
#if MODEL_UPDATE_MODE
void engine_dfu(void) { fprintf(stderr, "sim: update mode\n"); }
#endif
static int beeps;
void engine_beep(bool on) { beeps += on; }

/* ---- flash and drive ---- */

static uint8_t flash[FLASH_WINDOW_END - FLASH_WINDOW_START] __attribute__((aligned(8)));
static uint8_t drive[DRIVE_CHIP_SECTORS * 512];
static char flash_file[300], drive_file[300];
static int flash_writes, drive_writes;

static void keep(const char *file, const void *p, size_t n)
{
    if (!*file) return;
    FILE *f = fopen(file, "wb");
    if (f) {
        fwrite(p, 1, n, f);
        fclose(f);
    }
}
static void bring(char *name, const char *file, void *p, size_t n)
{
    snprintf(name, 300, "%s", file);
    FILE *f = fopen(file, "rb");
    if (!f) return;
    if (fread(p, 1, n, f) != n) fprintf(stderr, "sim: %s is short\n", file);
    fclose(f);
}

const uint8_t *engine_flash_map(uint32_t a) { return a >= FLASH_WINDOW_START && a < FLASH_WINDOW_END ? flash + (a - FLASH_WINDOW_START) : 0; }
const char *engine_flash_write_page(uint32_t a, const uint8_t *data)
{
    if (!flash_page_allowed(a)) return "refused: outside the calibration area";
    memcpy(flash + (a - FLASH_WINDOW_START), data, FLASH_PAGE);
    flash_writes++;
    keep(flash_file, flash, sizeof flash);
    spend(40000);
    return 0;
}

static void format_drive(void)  /* as the analyser's: FAT16, one FAT, "16 MB" on a 2 MB chip */
{
    static const uint8_t boot[] = {0xEB, 0x3C, 0x90, 'M', 'S', 'D', 'O', 'S', '5', '.', '0', 0, 2, 1, 1, 0, 1, 0, 2, 0, 0x80, 0xF8, 135, 0};
    memset(drive, 0, sizeof drive);
    memcpy(drive, boot, sizeof boot);
    drive[510] = 0x55;
    drive[511] = 0xAA;
    memcpy(drive + 512, "\xF8\xFF\xFF\xFF", 4);
}
uint16_t engine_drive_id(void) { return DRIVE_KNOWN_ID; }
bool engine_drive_read(uint32_t s, uint8_t *buf)
{
    memcpy(buf, drive + s % DRIVE_CHIP_SECTORS * 512, 512);
    return true;
}
const char *engine_drive_write_block(uint32_t b, const uint8_t *data)
{
#ifndef BOARD_F_V2
    return "Saving to the drive is not on this model yet";  /* as target/engine_board.c */
#endif
    if (!drive_block_allowed(b)) return "refused: outside the drive's window";
    memcpy(drive + b * DRIVE_BLOCK, data, DRIVE_BLOCK);
    drive_writes++;
    keep(drive_file, drive, sizeof drive);
    spend(60000);
    return 0;
}

/* ---- display, touch, keys ---- */

static uint16_t screen[SCREEN_H][SCREEN_W];
void engine_screen_blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px)
{
    for (int j = 0; j < h; j++) memcpy(&screen[y + j][x], px + j * w, 2u * w);
    spend(w * h / 60);
}

static bool finger;
static int fx, fy;
bool engine_touch(uint16_t *rx, uint16_t *ry)
{
    if (!finger) return false;
    /* The panel the default coefficients are for, a little off. */
#ifdef MODEL_TURNED
    const double a = 0, b = -8640, c = 34071511, d = 6168, e = 0, g = -2319319, det = a * e - b * d;
#elif defined(BOARD_H4)
    const double a = 9098, b = 0, c = -2408664, d = 0, e = 6754, g = -3442834, det = a * e - b * d;
#else
    const double a = -13155, b = -83, c = 53115002, d = -117, e = 8285, g = -860808, det = a * e - b * d;
#endif
    int sx = fx, sy = fy;
    gfx_to_screen(&sx, &sy);
#ifdef MODEL_TURNED
    if (turned) {
        sx = SCREEN_W - 1 - sx;
        sy = SCREEN_H - 1 - sy;
    }
#endif
    double u = sx * 65536.0 - c, v = sy * 65536.0 - g;
    *rx = (uint16_t)((u * e - b * v) / det + 6 + noise() * 3);
    *ry = (uint16_t)((a * v - d * u) / det - 5 + noise() * 3);
    return true;
}
static uint8_t keys;
uint8_t engine_buttons(void) { return keys; }

/* ---- USB ---- */

static char pending[8192];
static size_t head, tail;
static void receive(int timeout_ms)
{
    if (head == tail) head = tail = 0;
    if (master < 0 || tail == sizeof pending) return;
    struct pollfd p = {master, POLLIN, 0};
    if (poll(&p, 1, timeout_ms) <= 0) return;
    ssize_t n = read(master, pending + tail, sizeof pending - tail);
    if (n > 0) tail += (size_t)n;
}
bool engine_stop_requested(void)
{
    if (head == tail) receive(0);
    if (head == tail || pending[head] != 0x03) return false;
    head++;
    return true;
}
int engine_getc(void)
{
    if (head == tail) receive(0);
    return head == tail ? -1 : (unsigned char)pending[head++];
}
static bool mute;
static void put(const char *s, size_t n)
{
    if (mute) return;
    if (master < 0) {
        fwrite(s, 1, n, stdout);
        return;
    }
    while (n) {
        ssize_t k = write(master, s, n);
        if (k <= 0) {
            usleep(500);
            continue;
        }
        s += k;
        n -= (size_t)k;
    }
}

/* ---- pictures ---- */

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) { return storage_crc32(c, p, (uint32_t)n); }
static void chunk(FILE *f, const char *type, const uint8_t *p, uint32_t n)
{
    uint8_t h[8] = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n};
    memcpy(h + 4, type, 4);
    uint32_t c = crc(crc(0, h + 4, 4), p, n);
    uint8_t e[4] = {(uint8_t)(c >> 24), (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c};
    fwrite(h, 1, 8, f);
    fwrite(p, 1, n, f);
    fwrite(e, 1, 4, f);
}
static void shot(const char *file)
{
    FILE *f = fopen(file, "wb");
    if (!f) {
        perror(file);
        exit(1);
    }
    enum { ROW = 1 + SCREEN_W * 3 };
    static uint8_t z[2 + SCREEN_H * (5 + ROW) + 4];
    size_t n = 0;
    uint32_t a = 1, b = 0;
    z[n++] = 0x78;
    z[n++] = 1;
    for (int y = 0; y < SCREEN_H; y++) {
        z[n++] = y == SCREEN_H - 1;
        z[n++] = ROW & 255;
        z[n++] = ROW >> 8;
        z[n++] = (uint8_t)~(ROW & 255);
        z[n++] = (uint8_t)~(ROW >> 8);
        uint8_t *row = z + n;
        z[n++] = 0;
        for (int x = 0; x < SCREEN_W; x++) {
            uint16_t c = screen[y][x];
            z[n++] = (uint8_t)((c >> 11) * 255 / 31);
            z[n++] = (uint8_t)((c >> 5 & 63) * 255 / 63);
            z[n++] = (uint8_t)((c & 31) * 255 / 31);
        }
        for (int i = 0; i < ROW; i++) {
            a = (a + row[i]) % 65521;
            b = (b + a) % 65521;
        }
    }
    z[n++] = (uint8_t)(b >> 8);
    z[n++] = (uint8_t)b;
    z[n++] = (uint8_t)(a >> 8);
    z[n++] = (uint8_t)a;
    static const uint8_t ihdr[13] = {0, 0, SCREEN_W >> 8, SCREEN_W & 255, 0, 0, SCREEN_H >> 8, SCREEN_H & 255, 8, 2, 0, 0, 0};
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)n);
    chunk(f, "IEND", 0, 0);
    fclose(f);
}

/* ---- the script ---- */

static void run(uint32_t ms)
{
    uint32_t end = engine_millis() + ms;
    while ((int32_t)(engine_millis() - end) < 0) {
        app_poll(engine_millis());
        spend(200);
    }
}

static void settle(void)
{
    for (int i = 0; i < 3000; i++) {
        run(20);
        bool scan = app.view == V_SCAN && !app.scan.done, loss = false;
        if (app.view == V_LOSS) for (int k = 0; k < 14; k++) loss |= app.loss[k] < 0;
        if (app.c.busy || scan || app.zo.wait || (app.view <= V_PART && !app.full) || app.dirty) continue;
        if (loss && cab.end >= 0 && cab.fault < 0 && !cab.far) continue;
        return;
    }
    fprintf(stderr, "sim: it doesn't settle\n");
    exit(1);
}

static void tap(int x, int y)
{
    run(80);
    fx = x;
    fy = y;
    finger = true;
    run(60);
    finger = false;
    run(80);
}

/* For `find`: the strings drawn over each button. */
int gfx_string(int i, char *out, int size, int *x, int *y);
bool gfx_crowded(int k, int *a, int *b);
static void find(const char *text)
{
    char s[200];
    int x, y;
    run(100);
    for (int i = 0, k; (k = gfx_string(i, s, sizeof s, &x, &y)) >= 0; i++) {
        if (!k || strcmp(s, text) != 0) continue;
        for (int b = 0; b < button_count; b++) {
            const struct button *q = &buttons[b];
            if (x < q->x || x >= q->x + q->w || y < q->y || y >= q->y + q->h || (q->flags & B_OFF)) continue;
            tap(q->x + q->w / 2, q->y + q->h / 2);
            return;
        }
    }
    fprintf(stderr, "sim: no button says \"%s\"\n", text);
    exit(1);
}

/* While serving: the parts change by a command only the simulator has (`simdut NAME`). */
static char typed_line[64];
static size_t typed_n;
static bool simdut(char c)
{
    if (c >= 0 && c < ' ' && c != '\r') typed_n = 0;  /* a binary command, not a line */
    else if (c != '\r') {
        if (typed_n + 1 < sizeof typed_line) typed_line[typed_n++] = c;
    }
    if (c != '\r') return false;
    typed_line[typed_n] = 0;
    typed_n = 0;
    if (strncmp(typed_line, "simdut ", 7) != 0) return false;
    snprintf(dut, sizeof dut, "%s", typed_line + 7);
    return true;
}

static void serve(const char *path)
{
    struct termios t;
    int slave;
    char name[128];
    if (openpty(&master, &slave, name, 0, 0) != 0) {
        perror("openpty");
        exit(1);
    }
    tcgetattr(slave, &t);
    cfmakeraw(&t);
    tcsetattr(slave, TCSANOW, &t);
    unlink(path);
    if (symlink(name, path) != 0) {
        perror(path);
        exit(1);
    }
    started_ms = (uint32_t)(now_us / 1000) - (uint32_t)(real_us() / 1000);
    printf("serving %s\n", path);
    fflush(stdout);
    for (;;) {
        int c = engine_getc();
        if (c >= 0) {
            app_host_byte(engine_millis());
            if (simdut((char)c)) {
                mute = true;   /* the firmware's shell forgets the line */
                for (int i = 0; i < 64; i++) shell_input(8);
                mute = false;
                out_str("\r\nch> ");
            } else {
                host_input((uint8_t)c);
            }
            app_host_byte(engine_millis());
        } else {
            app_poll(engine_millis());
            receive(1);
        }
    }
}

static void state(void)
{
    const struct setup *s = cur();
    int items, chars;
    gfx_usage(&items, &chars);
    printf("state view=%d tool=%d sheet=%d focus=%d a=%u b=%u n=%u cal=%d full=%d s21=%d m=%u flash=%d drive=%d items=%d chars=%d over=%d toast=%s\n",
           app.view, app.tool, app.sheet, app.focus, s->a, s->b, s->n, app.cal, app.full, app.with_s21, s->mk[s->active].f, flash_writes,
           drive_writes, items, chars, gfx_overflowed(), app.toast ? app.toast : "");
}

int main(void)
{
    char line[512], *w, *v;
    setvbuf(stdout, 0, _IOLBF, 0);
    memset(flash, 0xFF, sizeof flash);
    format_drive();
    out_set(put);
    shell_init(commands);
    bool up = false;
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        w = line;
        v = strchr(line, ' ');
        if (v) *v++ = 0;
        else v = line + strlen(line);
        if (!*w || *w == '#') continue;
        if (!strcmp(w, "flash")) { bring(flash_file, v, flash, sizeof flash); continue; }
        if (!strcmp(w, "drive")) { bring(drive_file, v, drive, sizeof drive); continue; }
        if (!up || !strcmp(w, "restart")) app_init(), up = true;
        int a = 0, b = 0, c = 0, d = 0;
        if (!strcmp(w, "restart")) continue;
        else if (!strcmp(w, "dut")) snprintf(dut, sizeof dut, "%s", v);
        else if (!strcmp(w, "len")) len = atof(v);
        else if (!strcmp(w, "cab")) cab_m = atof(v);
        else if (!strcmp(w, "pad")) pad = atof(v);
        else if (!strcmp(w, "battery")) battery = (uint32_t)atoi(v);
        else if (!strcmp(w, "fixture")) series = *v == '1';
        else if (!strcmp(w, "wait")) run((uint32_t)atoi(v));
        else if (!strcmp(w, "settle")) settle();
        else if (!strcmp(w, "find")) find(v);
        else if (!strcmp(w, "tap") && sscanf(v, "%d %d", &a, &b) == 2) tap(a, b);
        else if (!strcmp(w, "drag") && sscanf(v, "%d %d %d %d", &a, &b, &c, &d) == 4) {
            finger = true;
            for (int i = 0; i <= 20; i++) {
                fx = a + (c - a) * i / 20;
                fy = b + (d - b) * i / 20;
                run(20);
            }
            finger = false;
            run(80);
        } else if (!strcmp(w, "key") || !strcmp(w, "hold")) {
            int ms = 60;
            if (*w == 'h') {
                ms = atoi(v);
                v = strchr(v, ' ') + 1;
            }
            bool back = !strcmp(v, "back");
            keys = !strcmp(v, "left") ? ENGINE_KEY_LEFT : !strcmp(v, "right") ? ENGINE_KEY_RIGHT : ENGINE_KEY_MIDDLE;
            run(back ? 700 : (uint32_t)ms);
            keys = 0;
            run(100);
        } else if (!strcmp(w, "shot")) {
            run(100);
            app_draw();
            shot(v);
            for (int k = 0; gfx_crowded(k, &a, &b); k++) {
                char t[200], u[200] = "its place";
                int x, y;
                gfx_string(a, t, sizeof t, &x, &y);
                if (b >= 0) gfx_string(b, u, sizeof u, &x, &y);
                printf("crowded in %s: \"%s\" and %s\n", strrchr(v, '/') ? strrchr(v, '/') + 1 : v, t, u);
            }
        } else if (!strcmp(w, "raw")) keep(v, screen, sizeof screen);
        else if (!strcmp(w, "send")) {
            for (; *v; v++) {
                app_host_byte(engine_millis());
                host_input((uint8_t)*v);
            }
            host_input('\r');
            app_host_byte(engine_millis());
            printf("\n");
        } else if (!strcmp(w, "text")) {
            char t[200];
            run(50);
            for (int i = 0, k; (k = gfx_string(i, t, sizeof t, &a, &b)) >= 0; i++) if (k) printf("%s%s", t, " | ");
            printf("\n");
        } else if (!strcmp(w, "state")) state();
        else if (!strcmp(w, "serve")) serve(v);
        else {
            fprintf(stderr, "sim: what is \"%s\"?\n", w);
            return 1;
        }
        if (gfx_overflowed()) {
            fprintf(stderr, "sim: a frame didn't fit its lists (view %d, sheet %d)\n", app.view, app.sheet);
            return 1;
        }
    }
    return 0;
}
