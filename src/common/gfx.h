/* The screen: a frame is a list of items (gfx_begin ... gfx_end), drawn in 160 x 16 tiles with
 * smooth edges. A tile is sent to the display only when something on it changed. */
#ifndef GFX_HEADER
#define GFX_HEADER
#include <stdbool.h>
#include <stdint.h>
#include "font.h"
#include "model.h"

enum color { C_B, C_P, C_P2, C_T, C_M, C_G, C_OK, C_WA, C_NO, C_AC, C_ON, C_T0, C_T1, C_T2, C_T3, C_COUNT };
enum { THEME_DARK, THEME_DAY, THEME_RED, THEMES };
enum align { LEFT, CENTER, RIGHT };

/* What everything here is given in: the F family's display. */
#define GFX_W 800
#define GFX_H 480
#define SUB 8            /* curves are in eighths of a pixel */
/* The display itself. On 480 x 320 all is drawn 0.6 times as big, as wide and as round as on the F's, which comes to
 * nearly the same size in millimetres; the height left over goes to the two bars, for the finger. */
#if MODEL_SMALL_SCREEN
#define SCREEN_W 480
#define SCREEN_H 320
#else
#define SCREEN_W GFX_W
#define SCREEN_H GFX_H
#endif
/* From the panel's pixels to those, and back (in place). */
void gfx_from_screen(int *x, int *y);
void gfx_to_screen(int *x, int *y);
#define GAP INT16_MIN    /* a trace's missing point */

void gfx_theme(int theme);
void gfx_begin(void);
void gfx_end(void);        /* draws what changed */
void gfx_invalidate(void); /* the next gfx_end draws everything */
void gfx_row(int y, uint16_t out[SCREEN_W]);  /* the last frame's row y (of the display), drawn again (for capture) */

void gfx_rect(int x, int y, int w, int h, enum color c, int radius, int alpha /* 0-32 */);
void gfx_frame(int x, int y, int w, int h, enum color c, int width, int radius);
int gfx_width(const struct font *f, const char *s);
int gfx_font(const struct font *f);  /* its size */
/* y is the baseline; returns the width. */
int gfx_text(const struct font *f, int x, int y, enum align a, enum color c, const char *s);
int gfx_text_alpha(const struct font *f, int x, int y, enum align a, enum color c, int alpha, const char *s);
/* Words wrapped to width w, at most `max` lines; returns the lines used. */
int gfx_para(const struct font *f, int x, int y, int w, int step, int max, enum color c, const char *s);
void gfx_dash_h(int x, int y, int w, enum color c, int width, int on, int off);
void gfx_dash_v(int x, int y, int h, enum color c, int width, int on, int off);
/* In eighths of a pixel, width too. */
void gfx_line(int x0, int y0, int x1, int y1, int width, enum color c);
void gfx_circle(int cx, int cy, int r, int width /* 0: filled */, enum color c, bool clipped);
void gfx_clip_circle(int cx, int cy, int r);  /* what `clipped` circles stay inside */
void gfx_flag(int x, int y, enum color c);    /* a marker's triangle, its tip at x, y */

/* Curves: points in a pool the caller fills. x NULL: y[0..n-1] spread evenly from x0 to x1 (eighths). */
void gfx_trace(const int16_t *y, int n, int x0, int x1, int width, enum color c, int alpha, bool dashed);
void gfx_curve(const int16_t *xy, int n, int width, enum color c, int alpha);  /* x, y pairs */
void gfx_area(const int16_t *y, int n, int x0, int x1, int bottom, enum color c, int alpha);

/* For tests: whether the last frame's list or strings overflowed, and the most used. */
bool gfx_overflowed(void);
void gfx_usage(int *items, int *chars);
uint32_t gfx_tiles_drawn(void);
#endif
