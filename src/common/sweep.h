/* The sweep in memory, the receiver's raw readings turned into S11 and S21, and the calibrations.
 *
 * A calibration is kept in the internal flash, read there point by point and never copied to RAM:
 * the raw readings of open, short, load, through and isolation on its own grid, interpolated to any
 * sweep inside its range. Each has a range (HF, VHF/UHF, ...); a new one is written to a free slot
 * and replaces the old one of its range only once it is whole. */
#ifndef SWEEP_H
#define SWEEP_H
#include <stdbool.h>
#include <stdint.h>
#include "engine.h"

#define SWEEP_MAX_POINTS MODEL_POINTS
#define SWEEP_MIN_POINTS 11
#define SWEEP_MAX_AVERAGING 16

struct fcplx { float re, im; };
struct sweep_settings { uint32_t start, stop; uint16_t points; };
extern struct sweep_settings sweep_now;
extern struct fcplx s11[SWEEP_MAX_POINTS], s21[SWEEP_MAX_POINTS];
extern uint16_t sweep_count;   /* points held */

uint32_t sweep_frequency(uint32_t start, uint32_t stop, uint16_t points, uint16_t i);
/* For the shell: a changed range switches a correction switched off by `cal off` on again, as the
 * stock firmware does. */
void sweep_set(uint32_t start, uint32_t stop, uint16_t points);
void sweep_raw(const struct reading *r, struct cplx *a, struct cplx *b);
/* A point, averaged sweep_averaging() times, uncorrected. 0, or -1. sweep_clipped: the last one's
 * port 2 was too strong. */
int sweep_measure(uint32_t f, bool with_s21, struct cplx *a, struct cplx *b);
extern bool sweep_clipped;
void sweep_set_averaging(uint8_t n);
uint8_t sweep_averaging(void);
void sweep_store(uint16_t i, uint16_t count, struct cplx a, struct cplx b);
/* The stock `data` arrays: 0 S11, 1 S21, 2 to 6 the standards' raw readings. Returns the count. */
uint16_t sweep_data(int array, uint16_t i, struct cplx *v);

enum cal_standard { CAL_OPEN, CAL_SHORT, CAL_LOAD, CAL_THRU, CAL_ISOLN, CAL_STANDARDS };
extern const char *const cal_words[CAL_STANDARDS];

enum { CAL_HF, CAL_VHF, CAL_UHF, CAL_WHOLE, CAL_CABLE, CAL_THIS, CAL_RANGES };
struct cal_range { const char *name; uint32_t start, stop; };
/* The fixed ranges; CAL_THIS's start and stop are those of the calibration held, or 0. */
struct cal_range cal_range(int range);
#define CAL_MAX_POINTS MODEL_CAL_POINTS

void cal_init(void);              /* finds what the flash holds */
uint8_t cal_taken(int range);     /* bit per standard; 0: not calibrated */
/* The narrowest calibration that covers a to b, or -1. `cable`: CAL_CABLE counts too. */
int cal_for(uint32_t a, uint32_t b, bool cable);
/* Corrects a raw point with that range's calibration. False (raw values through) when it can't. */
bool cal_correct(int range, uint32_t f, struct cplx raw11, struct cplx raw21, struct cplx *a, struct cplx *b);
uint32_t cal_generation(void);    /* goes up with every change */

/* Making one: cal_new, then for each standard cal_begin and cal_step until it isn't 0, then
 * cal_finish. Measuring uses s11[] as its buffer. */
const char *cal_new(int range, uint32_t start, uint32_t stop, uint16_t points);
bool cal_making(int range, uint32_t start, uint32_t stop);
void cal_begin(enum cal_standard which, int times /* averaged per point */);
int cal_step(void);               /* 0 going on, 1 done, -1 failed (cal_error) */
const char *cal_error(void);
int cal_progress(void);           /* percent */
bool cal_unlikely(void);          /* the last standard doesn't read like itself */
uint8_t cal_new_taken(void);
const char *cal_finish(void);     /* NULL, or why not */
void cal_abandon(void);

/* All the fixed ranges in one go, so each part is fitted once: cal_all_new in place of cal_new, then
 * cal_all_select before the cal_begin or cal_finish of each range (0 to CAL_THIS - 1). There is
 * one slot more than there are ranges, so older calibrations give way as the new ones are measured. */
const char *cal_all_new(bool *replaces);  /* replaces: some will */
void cal_all_select(int range);
void cal_forget(enum cal_standard which);  /* leaves out one already measured */
void cal_abandon_step(void);       /* only the standard being measured */

/* Port 2's raw S21 with the ports joined, in dB, as an F V2 reads it: far from 0. Within a dB or two
 * it stands in for a through that hasn't been measured. */
double port2_typical(uint32_t f);

/* The shell's switch (`cal on|off`). */
void cal_enable(bool on);
bool cal_enabled(void);
void cal_host_reset(bool reset);   /* `cal reset`: off until `cal on`, a new one, or the screen is used */
#endif
