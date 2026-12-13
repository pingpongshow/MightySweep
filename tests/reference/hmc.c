/* DipStick's NANOVNA_F_V2/rf.c (Rev.D), its pins decoded back into register writes. */
#include <stdlib.h>
#include "rf.c"

static uint32_t reg;
volatile uint32_t *fake_reg(uint32_t a) { (void)a; return &reg; }
void pin_mode(uint32_t port, int pin, uint32_t mode) { (void)port; (void)pin; (void)mode; }
void delay_ms(uint32_t ms) { (void)ms; }
void udelay(uint32_t us) { (void)us; }
static int level[8], bits;
static uint32_t word;
void fake_pin(uint32_t port, int n, int v)
{
    if (port != GPIOE) return;
    int rose = v && !level[n], fell = !v && level[n];
    level[n] = v;
    for (int chip = 0; chip < 2; chip++) {
        int sen = chip ? 6 : 2, sck = chip ? 5 : 4;
        if (n == sen && rose) bits = 0, word = 0;
        if (n == sck && rose && level[sen] && bits++ < 31) word = word << 1 | (uint32_t)level[3];
        if (n == sen && fell) printf("hmc%d %02x %06x\n", chip, word >> 24 & 0x3F, word & 0xFFFFFF);
    }
}
int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
        hmc_set(0, f);
        hmc_set(1, f + IF_HZ);
    }
    return 0;
}
