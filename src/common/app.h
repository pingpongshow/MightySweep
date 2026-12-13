/* What the analyser does on its own: the five tools, their settings, the screens and the keys. */
#ifndef APP_H
#define APP_H
#include <stdbool.h>
#include <stdint.h>
#include "sweep.h"

enum tool { T_ANT, T_VNA, T_CABLE, T_FILTER, T_PART, TOOLS };
/* The first ones are the tools' own, in enum tool's order (V_VNA is also Antenna's Expert view). */
enum view { V_ANT, V_VNA, V_CABLE, V_FILTER, V_PART, V_HOME, V_SCAN, V_SAVED, V_LOSS, V_ZO, V_CAL, V_HARDWARE, V_TOUCH };
enum sheet { SH_NONE, SH_BAND, SH_DISPLAY, SH_RANGE, SH_MARKERS, SH_COAX, SH_LIMITS, SH_MATCH, SH_MORE, SH_TRACE, SH_KEYPAD };
enum format { F_SWR, F_LOG, F_SMITH, F_PH, F_R, F_X, F_Z, F_DL, F_S21, F_P21, F_D21, FORMATS };
enum key_field { K_START, K_STOP, K_CENTER, K_SPAN, K_M1, K_M2, K_M3, K_M4, K_PASS_A, K_PASS_B, K_LENGTH, K_VF };

enum action {
    A_NONE, A_HOME, A_TOOL, A_SIMPLE, A_EXPERT, A_CAL, A_SAVED, A_SHEET, A_CLOSE, A_BACK, A_THEME, A_BAND, A_BAND_STEP, A_OPEN_BAND,
    A_SMAX, A_SCAN, A_SAVE, A_COMPARE, A_LOAD, A_DELETE_ALL, A_KEYPAD, A_DIGIT, A_UNIT, A_CHIP, A_FORMAT, A_TRACE_OFF, A_SCALE,
    A_ZOOM, A_RANGE, A_MARKER, A_MARKER_ON, A_MARKER_AUTO, A_MARKER_CENTER, A_POINTS, A_AVERAGE, A_RUN, A_CABLE_RANGE, A_CABLE_UNIT,
    A_COAX, A_LOSS, A_ZO, A_CABLE_BACK, A_ZO_RESET, A_ZO_MEASURE, A_ZO_USE, A_LIMITS_ON, A_LIMIT_LOSS, A_LIMIT_REJ, A_PAD,
    A_ZERO, A_FIXTURE, A_PART_VIEW, A_CAL_START, A_CAL_CANCEL, A_CAL_REDO, A_CAL_MEASURE, A_CAL_USE, A_CAL_SKIP, A_CAL_MORE, A_CAL_FINISH, A_CAL_DONE,
    A_HARDWARE, A_TOUCH_SETUP, A_BRIGHTNESS, A_BEEP, A_GENERATOR, A_DFU, A_TURN,
};

#define BANDS 20
struct band { const char *name; uint32_t a, b; };
extern const struct band bands[BANDS];
#define COAXES 8
struct coax { const char *name; float vf, k1, k2; };
extern const struct coax coaxes[COAXES];
struct format_info { const char *name, *chip; float scale[3][2]; uint8_t scales; const char *unit; };
extern const struct format_info formats[FORMATS];

struct marker { uint32_t f; uint8_t on, follow; };
struct trace_set { uint8_t on, format, scale; };
struct setup {                 /* one per tool */
    uint32_t a, b;
    uint16_t n, compare;       /* compare: the saved sweep's number, 0 none */
    uint8_t avg, active, selected, spare;   /* the active marker, the selected trace */
    struct marker mk[4];
    struct trace_set tr[4];
};
struct keep {                  /* kept over power-off */
    struct setup set[TOOLS];
    uint8_t theme, band, smax, coax, feet, limits_on, loss_half_db, rejection, pad, fixture, part_view, brightness, beep, touch_ok;
#ifdef BOARD_H4
    uint8_t generator;
#endif
#ifdef MODEL_TURNED
    uint8_t turned;            /* the picture the other way up */
#endif
    uint16_t cable_range;
    float custom_vf, cursor;
    uint32_t pass_a, pass_b;
    int32_t touch[6];
};

struct button { int16_t x, y, w, h; uint8_t act; int16_t arg; uint8_t flags; };
#define B_HI 1        /* highlighted */
#define B_OFF 2       /* can't be pressed */
#define B_BAR 4       /* in the bottom bar */
#define MAX_BUTTONS 36

struct app {
    struct keep k;
    uint8_t tool, view, back, sheet, sheet_arg, running;
    char digits[12];
    const char *key_error;
    int8_t focus;              /* the button the keys are on, -1: the chart */
    bool keyed;                /* the keys were used last */
    int8_t pressed;            /* the button under the finger, -1 none */
    const char *toast;
    char toast_text[64];
    uint32_t toast_until;
    bool have, full, with_s21; /* the sweep: a first coarse pass is in; a whole one is; S21 in it */
    uint32_t data_gen;         /* goes up when the sweep in memory changes */
    int cal;                   /* the calibration used, -1 none */
    bool clipped;
    struct { int range; uint8_t step; bool active, ask, done, warn, busy, all, replaces, accept; uint8_t missing; const char *error; uint32_t a, b; uint16_t n; } c;  /* the wizard */
    struct { float best[10]; uint8_t band, point; bool done; } scan;
    struct { bool open_done, short_done, wait; float x, length; const char *error; } zo;
    float loss[14];            /* per band, in dB; negative: not measured yet */
    int8_t updating;           /* percent of a firmware update received, -1 none */
    bool dirty;
};
extern struct app app;
static inline struct setup *cur(void) { return &app.k.set[app.tool]; }
static inline bool on_chart(void) { return app.sheet == SH_NONE && app.view <= V_PART; }

void app_init(void);
/* One short piece of work: a point of a sweep, the touch panel, the keys, the screen if it changed. */
void app_poll(uint32_t now);
void app_do(enum action a, int arg);
enum key { KEY_LEFT, KEY_OK, KEY_RIGHT, KEY_BACK };
void app_key(enum key k);
void app_tap(int x, int y);             /* as a finger would (for tests and the shell) */
void app_drag(int x, int y);
void app_draw(void);                    /* now, whatever the time */
void app_toast(const char *s);
int app_battery(void);                  /* percent */
uint32_t app_f(int i);                  /* the frequency of point i */
int app_near(uint32_t f);               /* the point nearest f */
bool app_progress(int *percent);        /* of a slow sweep */

/* A host on USB. */
void app_host_byte(uint32_t now);
bool app_host_range(uint32_t a, uint32_t b, uint16_t n);  /* false: busy calibrating */
void app_host_swept(bool with_s21, int cal);  /* the whole sweep in memory is new, corrected with cal */
void app_host_spoiled(void);            /* the sweep in memory was overwritten */
void app_changed(void);                 /* settings changed from outside */
bool app_host_tick(void);               /* between points: true when the middle key asks to stop */
void app_host_data(void);               /* waits for a whole sweep of the range set */
void app_host_run(bool run);            /* resume, pause */
void app_updating(uint32_t done, uint32_t size);
void app_update_ended(const char *why);
struct saved;
void app_describe(struct saved *q);     /* the sweep on the screen: its title, result, settings */
const char *app_save_settings(void);

/* view.c */
extern struct button buttons[MAX_BUTTONS];
extern int button_count, focus_count;  /* the keys reach the first focus_count */
void view_draw(void);
bool view_plot(int x, int y, float *at);  /* a point on the chart: how far across, 0 to 1 */
int app_cal_ranges(void);
#endif
