/* Time, from the 1 ms tick: the NanoVNA-H4, V2 and LiteVNA (the NanoVNA-F's is in board.c). */
#include <libopencm3/cm3/nvic.h>
#include <libopencm3/cm3/systick.h>

#include "board.h"

static volatile uint32_t ticks;

void sys_tick_handler(void)
{
    if (++ticks % 500 == 0) board_heartbeat();
}

uint32_t millis(void) { return ticks; }

uint32_t micros(void)
{
    uint32_t t, v;
    do {
        t = ticks;
        v = STK_CVR;
    } while (t != ticks);
    uint32_t reload = STK_RVR + 1;
    return t * 1000u + (reload - 1 - v) * 1000u / reload;
}

void delay_ms(uint32_t ms)
{
    uint32_t start = ticks;
    while (ticks - start < ms) {
    }
}

void delay_exact_us(uint32_t us)
{
    uint32_t reload = STK_RVR + 1, needed = us * ((reload + 999) / 1000);
    uint32_t t0 = ticks, v0 = STK_CVR;
    for (;;) {
        uint32_t t = ticks, v = STK_CVR;
        if (t != ticks) continue;
        if ((t - t0) * reload + v0 - v >= needed) return;
    }
}
void delay_us(uint32_t us) { delay_exact_us(us); }
