/* The proportional fonts (font_data.c, made by tools/fontgen). */
#ifndef FONT_H
#define FONT_H
#include <stdint.h>

struct glyph {
    uint16_t off;   /* into the font's bits */
    uint8_t w, h;   /* bit 7 of w: run-length coded */
    int8_t x, y;    /* from the pen to the bitmap's top left */
    uint16_t adv;   /* sixteenths of a pixel */
};
struct font {
    const struct glyph *g;
    const uint8_t *bits;
    uint8_t px, digits;  /* size, in the display's pixels; 1: only the digit set "0123456789.>–~−" */
};
extern const struct font f15, f15b, f17, f18, f18b, f20b, f24b, f26b, f34b, f66b, f92b;
#endif
