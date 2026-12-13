/* The parts of the engine interface every image has: identity, display ID, backlight. */

#include <libopencm3/cm3/scb.h>
#include <libopencm3/stm32/desig.h>

#include "../common/engine.h"
#include "../common/out.h"
#include "board.h"
#include "lcd.h"
#include "usb_cdc.h"
#include "receiver.h"
#if !MODEL_UPDATE_MODE
#include "spiflash.h"
#endif
#include "touch.h"
#include "../common/flash_window.h"
#include "flash.h"

#define DBGMCU_IDCODE (*(volatile uint32_t *)0xE0042000u)

void engine_uid(char out[25])
{
    uint32_t id[3];
    desig_get_unique_id(id);
    for (int i = 0; i < 3; i++) fmt_hex(out + 8 * i, id[i], 8);
    out[24] = 0;
}

uint32_t engine_mcu_idcode(void) { return DBGMCU_IDCODE; }

uint32_t engine_lcd_id(void) { return lcd_id(); }

void engine_lcd_probe(int argc, char **argv) { lcd_probe(argc, argv); }

bool engine_stop_requested(void) { return usb_cdc_take(0x03); }

void engine_screen_blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px) { lcd_blit(x, y, w, h, px); }

uint32_t engine_millis(void) { return millis(); }
uint32_t engine_micros(void) { return micros(); }

bool engine_host_connected(void) { return usb_cdc_configured(); }

bool engine_touch(uint16_t *rx, uint16_t *ry) { return touch_read(rx, ry); }

#if MODEL_UPDATE_MODE
/* The H4 and the LiteVNA have a slot for a memory card in place of a drive, not used yet; the V2 has neither. */
uint16_t engine_drive_id(void) { return 0; }
bool engine_drive_read(uint32_t sector, uint8_t *buf) { return false; }
const char *engine_drive_write_block(uint32_t block, const uint8_t *data) { return "Saving is not on this model yet"; }
#else
uint16_t engine_drive_id(void) { return spiflash_id(); }

bool engine_drive_read(uint32_t sector, uint8_t *buf)
{
    uint16_t id = spiflash_id();
    if (id == 0x0000 || id == 0xFFFF) return false;  /* nothing answers */
    if (sector >= 32768) return false;
    spiflash_read(sector * 512, buf, 512);
    return true;
}

const char *engine_drive_write_block(uint32_t block, const uint8_t *data)
{
#ifdef BOARD_F_V2
    return spiflash_write_block(block, data);
#else
    return "Saving to the drive is not on this model yet";  /* nobody has looked at how its drive is laid out */
#endif
}
#endif

int engine_getc(void) { return usb_cdc_getc(); }

uint8_t engine_buttons(void) { return board_buttons(); }  /* the same bits */
bool engine_si5351_ok(void) { return receiver_si5351_ok(); }
bool engine_crystal_ok(void) { return board_has_crystal(); }

void engine_restart(void)
{
    delay_ms(200);  /* the last reply on its way to the host */
#ifdef BOARD_LITEVNA64
    board_wait_release();
#endif
    scb_reset_system();
}

#if MODEL_UPDATE_MODE
void engine_dfu(void)
{
    delay_ms(200);
    board_dfu();
}
#endif

#ifdef MODEL_TURNED
void engine_screen_turn(bool turned) { lcd_turn(turned); }
#endif

void engine_backlight(double duty) { backlight_set(duty); }

void engine_beep(bool on) { beeper(on); }

double engine_backlight_duty(void) { return backlight_duty(); }

const uint8_t *engine_flash_map(uint32_t addr)
{
    return addr >= FLASH_WINDOW_START && addr < FLASH_WINDOW_END ? (const uint8_t *)addr : 0;
}

const char *engine_flash_write_page(uint32_t addr, const uint8_t *data) { return flash_write_page(addr, data); }

uint32_t engine_flash_size_kb(void) { return flash_size_kb(); }

