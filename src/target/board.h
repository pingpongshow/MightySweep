/* The board: clocks, time, pins shared by every image (docs/firmware-hardware.md, sections 0 and 8). */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

#include "../common/model.h"

/* The processor's clock: six times the crystal (the NanoVNA-H4: nine times 8 MHz; the V2 family: three times 24). */
#ifdef BOARD_F
#define CPU_HZ 73728000u   /* 12.288 MHz x 6: its codec needs 256 x 48 kHz out of it */
#else
#define CPU_HZ 72000000u
#endif

/* Takes over from the bootloader: vector table, peripherals back to reset, CPU_HZ from the
 * crystal, a 1 kHz tick, the heartbeat on PA8, interrupts on. */
void board_init(void);
/* False when the crystal didn't start: the board then runs from the internal 8 MHz clock and
 * USB can't work. */
bool board_has_crystal(void);

/* The three buttons (the others: their jog switch, src/target/h4/board.c and v2/board.c), PC7, PC8 (the middle one) and PC9: bits 0 to 2, set while pressed. */
#define BUTTON_MIDDLE 2
/* The side buttons: PC9 is the left one, PC7 the right (found on the bench, 2026-12-12). */
#define BUTTON_LEFT 4
#define BUTTON_RIGHT 1
uint8_t board_buttons(void);
#ifdef BOARD_H4
/* Starts the processor again into its ROM bootloader (DFU). */
void board_dfu(void);
#elif MODEL_UPDATE_MODE
/* Starts the board's own bootloader, which then waits for new firmware on USB. */
void board_dfu(void);
#endif
#ifdef BOARD_LITEVNA64
/* A reset with the wheel pressed would start the processor's ROM bootloader, whose programs can erase all of the
 * flash, the board's own bootloader with it: waits until it is let go. */
void board_wait_release(void);
#endif
/* Every half second (ticks.c). */
void board_heartbeat(void);

uint32_t millis(void);
/* Microseconds since start (wraps after 71 minutes). */
uint32_t micros(void);
void delay_ms(uint32_t ms);
/* A wait of `us` microseconds, timed by the SysTick counter. */
void delay_exact_us(uint32_t us);
/* Busy wait of about `us` microseconds at 72 MHz (at least that long; a counted loop). */
void delay_us(uint32_t us);

#endif
