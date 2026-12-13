/* The 800 x 480 display: NT35510 on FSMC bank 1 (docs/firmware-hardware.md, section 5). */
#ifndef LCD_H
#define LCD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../common/model.h"

#if MODEL_SMALL_SCREEN
#define LCD_WIDTH 480
#define LCD_HEIGHT 320
#else
#define LCD_WIDTH 800
#define LCD_HEIGHT 480
#endif

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

/* Bus, panel ID, direction and colour depth; from_reset: the whole set-up for panel 00 80 00.
 * Returns the ID bytes packed 0x00XXYYZZ. */
uint32_t lcd_init(bool from_reset);
uint32_t lcd_id(void);
/* The picture the other way up (src/target/v2/lcd.c); what is on it has to be drawn again. */
void lcd_turn(bool turned);
void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
/* A rectangle of pixels, RGB565 row by row. */
void lcd_blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px);

/* The `lcd` shell command: bus and panel by hand (bring-up). */
void lcd_probe(int argc, char **argv);

/* The beeper on PA10: TIM1 channel 3, 1 kHz; beeper(true) sounds it until beeper(false). */
void beeper_init(void);
void beeper(bool on);
/* Instead of beeper_init: the pin high for good. */
void light_not_beeper(void);

/* Backlight on PA2: TIM2 channel 3, 500 Hz, duty 0 to 1. */
void backlight_init(void);
void backlight_set(double duty);
double backlight_duty(void);

#endif
