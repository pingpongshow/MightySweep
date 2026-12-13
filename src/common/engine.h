/* What the shell commands ask of the hardware. The analyser's receiver implements it
 * (src/target/receiver.c); the host tests put a simulated one behind it. */
#ifndef ENGINE_H
#define ENGINE_H

#include <stdbool.h>
#include <stdint.h>

#include "model.h"

struct cplx {
    double re, im;
};

/* The four receiver states of one point (docs/firmware-hardware.md, section 1). */
struct reading {
    struct cplx a1, a2, a3, a4;   /* port 1 reflection, reference, the subtracted port-1 state, port 2 */
    uint8_t gain_band;            /* the gain index states 1 to 3 ran at */
    uint8_t gain_used;            /* the gain index state 4 ended at */
    bool clipped;                 /* state 4 still clipped at the lowest gain */
};

#define ENGINE_MIN_HZ 50000u
#define ENGINE_MAX_HZ MODEL_MAX_HZ

/* The receiver's settling waits after a change of frequency and before port 2, in microseconds:
 * sets them when `set` isn't 0; returns them. */
uint32_t engine_settle_us(uint32_t set);
/* Measures one point: returns 0, or -1 when the hardware can't. */
int engine_measure(uint32_t freq, bool with_s21, struct reading *r);
/* The relative gain of each of the four gain steps (reference state at 2.6 GHz), measured at
 * start-up and by the `gains` command; returns 0 when they are known. */
int engine_gains(double gain[4], bool measure_again);
uint32_t engine_battery_mv(void);
/* The MCU's 96-bit unique ID as 24 hex digits, and the core and revision ID registers. */
void engine_uid(char out[25]);
uint32_t engine_mcu_idcode(void);
/* The display's three ID bytes, packed 0x00XXYYZZ. */
uint32_t engine_lcd_id(void);
/* The `lcd` command: looks at the display bus and panel by hand. */
void engine_lcd_probe(int argc, char **argv);
/* Internal flash: where to read an address (NULL outside the calibration area), the
 * one writer (erases and programs a 2 KB page inside it; NULL, or why not), and the chip's size. */
const uint8_t *engine_flash_map(uint32_t addr);
const char *engine_flash_write_page(uint32_t addr, const uint8_t *data);
uint32_t engine_flash_size_kb(void);
/* True when the host has asked to stop the command running now: a Ctrl-C (0x03) is the next byte
 * received. That byte is taken; anything else stays for the shell. */
bool engine_stop_requested(void);
/* A rectangle of pixels (RGB565, row by row) to the display. */
void engine_screen_blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px);
/* The touch controller: true while touched, with the raw 12-bit readings. */
bool engine_touch(uint16_t *rx, uint16_t *ry);
/* Whether a host has the USB port open (configured). */
bool engine_host_connected(void);
/* Milliseconds since start, and microseconds (wrapping after 71 minutes; for timing). */
uint32_t engine_millis(void);
uint32_t engine_micros(void);
/* The SPI flash's FAT volume, read only: sector n (512 bytes) into buf; false when the
 * flash doesn't answer. And the chip's ID (0xMMDD). */
bool engine_drive_read(uint32_t sector, uint8_t *buf);
uint16_t engine_drive_id(void);
/* Erases and writes one 4 KB block (8 sectors) of it, then reads it back, inside the window in
 * drive_window.h only. Returns NULL, or why not. */
const char *engine_drive_write_block(uint32_t block, const uint8_t *data);
/* The three keys held now. */
#define ENGINE_KEY_RIGHT 1
#define ENGINE_KEY_MIDDLE 2
#define ENGINE_KEY_LEFT 4
uint8_t engine_buttons(void);
/* For the Hardware screen: whether the low-band signal chip answers, whether the crystal runs. */
bool engine_si5351_ok(void);
/* The signal chips found at the start, in words. */
const char *engine_chips(void);
bool engine_crystal_ok(void);
/* The next byte from the host, or -1 when none has come. */
int engine_getc(void);
/* Starts the analyser again through the bootloader, as switching it on does. */
void engine_restart(void);
#if MODEL_UPDATE_MODE
/* Into the bootloader's update mode: the processor's own on an H4 (DFU), the board's on a V2 or a LiteVNA. */
void engine_dfu(void);
#endif
#ifdef MODEL_TURNED
/* The picture the other way up; what is on the display has to be drawn again. */
void engine_screen_turn(bool turned);
#endif
#ifdef BOARD_H4
/* Which signal chip is fitted: they need other settings and can't be told apart. */
#define GENERATORS 3
extern const char *const generator_names[GENERATORS];
void engine_generator(int kind);
#endif
/* The beeper, on until switched off. */
void engine_beep(bool on);
/* Backlight duty 0..1. */
void engine_backlight(double duty);
double engine_backlight_duty(void);

#endif
