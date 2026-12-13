/* AetherVNA's tuning of the LiteVNA's signal chips (the part of its fw/vna.c between ms_params and mx_tune, unchanged, as
 * vna-part.h), printing what it writes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { P_LE_STIM = 1, P_LE_LO = 4, P_SYN_CLK = 2, P_SYN_DATA = 3 };
static struct { uint8_t txpower; } sweep_cfg;
static uint32_t word;
static int data;
static void delay_cycles(int n) { (void)n; }
static void pin_set(int p, int v)
{
    static int clk;
    if (p == P_SYN_DATA) data = v;
    if (p == P_SYN_CLK) {
        if (v && !clk) word = word << 1 | (uint32_t)data;
        clk = v;
    }
    if ((p == P_LE_STIM || p == P_LE_LO) && v) printf("mx%d %08x\n", p == P_LE_LO, (unsigned)word);
}
static int ms_write(uint8_t reg, const uint8_t *v, int n)
{
    printf("i2c 60 %02x", reg);
    for (int i = 0; i < n; i++) printf(" %02x", v[i]);
    printf("\n");
    return 1;
}
static int ms_w1(uint8_t reg, uint8_t v) { return ms_write(reg, &v, 1); }
#include "vna-part.h"

int main(int argc, char **argv)
{
    uint64_t t;
    ms_outputs_off();
    mx_init();
    mx_off();
    ms_outputs_on();
    for (int i = 1; i < argc; i++) {
        uint64_t f = strtoull(argv[i], 0, 10);
        if (f < 100000000) ms_tune(f, &t);
        else mx_tune(f, &t);
    }
    return 0;
}
