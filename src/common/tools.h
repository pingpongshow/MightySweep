/* What each tool works out from a sweep, and the number formats they share. */
#ifndef TOOLS_H
#define TOOLS_H
#include "app.h"

/* %s, %d, %u and %.Nf (a minus is drawn as a real minus sign); returns the length. */
int fmt(char *b, const char *f, ...);

float g_swr(struct fcplx g);
float g_db(struct fcplx g);
struct fcplx g_z(struct fcplx g);
float c_mag(struct fcplx c);
/* A format's value at point i of the sweep in memory. */
float value(enum format f, int i);

/* Into b: "14.175 MHz", "14.2 MHz" without idle zeros, "350 kHz" as a difference, "52.3 + j4.1 Ω". */
void fq(char *b, uint32_t f);
void fs(char *b, uint32_t f);
void df(char *b, double f);
void mhz(char *b, uint32_t f, int digits /* -1: as needed */);
void swr_text(char *b, float s);
void z_text(char *b, struct fcplx z);
void show(char *b, enum format f, float v);
void eng(char *b, float v, char unit);      /* "15.0 µH" */
void length_text(char *b, float metres);    /* in the unit chosen */

struct antenna { int at; float best; uint32_t f, l, r; bool below, above, edge, flat, none; };
extern struct antenna ant;

#define TD 481
struct cable {
    int16_t td[TD];            /* reflection along twice the range, 1.0 = 16384 */
    struct { float x, m; bool open; } top[3];
    int tops, fault, end;      /* indexes in top, -1 none */
    bool far;
};
extern struct cable cab;
float cable_vf(void);
int cable_points(void);        /* of td on the graph */
void cable_sweep(void);        /* sets the tool's range from the cable's */
float cable_x(int i);
/* The comparison's graph into out[]. */
void cable_compare(int16_t out[TD]);

enum kind { K_NONE, K_OVER, K_AMP, K_FLAT, K_LOW, K_HIGH, K_BAND };
struct filter { enum kind kind; float peak, lowest, worst, rejection, ripple; uint32_t fl, fh; bool le, re, has_pass, has_stop, ok; };
extern struct filter fil;
float filter_y(int i);          /* dB, the pad and the through allowed for */
bool zero_set(void);            /* takes this sweep as the through; false: it isn't one */
bool zero_on(void);
void zero_clear(void);

struct part { char kind; float r, x, q, peak, value_; uint32_t f, resonance, peak_f, k1, k2; char text[12], unit[6]; };
extern struct part prt;
struct fcplx part_z(int i);
float part_y(int i, struct fcplx z);  /* what the graph shows; NaN where it means nothing */

struct element { char kind; float value; };  /* 'L' or 'C' */
struct match { bool at_load; struct element series, shunt; };
void match_network(struct fcplx z, uint32_t f, struct match m[2]);

struct hint { char head[48], text[100]; enum { H_PLAIN, H_OK, H_WARN, H_BAD } level; };
void antenna_hint(struct hint *h);
void tools_update(void);        /* after a sweep */

/* saved.c: sweeps on the drive, and the one compared with. */
#define REF_POINTS (MODEL_DRIVE ? 401 : 2)  /* of a saved sweep */
struct ref {
    uint16_t number, n;
    uint8_t tool;
    uint32_t a, b;
    int16_t g[REF_POINTS][2];  /* 1.0 = 16384 */
    int16_t t[REF_POINTS][2];  /* hundredths of a dB, 1/10000 rad */
};
extern struct ref ref;
static inline bool ref_shown(void) { return cur()->compare && ref.number == cur()->compare && ref.n > 1; }
struct fcplx ref_g(int i);
struct fcplx ref_t(int i);
struct saved { uint16_t number; uint8_t tool, band, coax, pad, fixture; uint16_t range, n; uint32_t a, b; bool s2p; char title[32], result[32]; };
int saved_list(struct saved *s, int max);      /* newest first */
int saved_count(void);
const char *saved_write(struct saved *s);      /* the sweep on the screen, as the next file */
bool saved_read(uint16_t number, struct saved *s);
bool saved_load(uint16_t number);              /* into ref */
const char *saved_delete_all(void);
#endif
