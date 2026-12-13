/* The original NanoVNA-F's maker's drivers, as DipStick carries them (NANOVNA_F/si5351_f.c, aic3204_f.c). */
#include <stdlib.h>
#include <string.h>
#include "si5351_f.c"
#include "aic3204_f.c"
#undef XTALFREQ
void delay_ms(uint32_t ms) { printf("wait %u\n", (unsigned)ms); }
int i2c_write_regs(uint8_t addr, uint8_t r, uint8_t *d, uint8_t n)
{
    printf("i2c %02x %02x", addr, r);
    while (n--) printf(" %02x", *d++);
    printf("\n");
    return 0;
}
int i2c_write_reg(uint8_t addr, uint8_t r, uint8_t d) { return i2c_write_regs(addr, r, &d, 1); }
int main(int argc, char **argv)
{
    if (!strcmp(argv[1], "init")) {
        si5351_init();
        tlv320aic3204_init_slave();
        tlv320aic3204_select_in3();
        tlv320aic3204_select_in1();
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
        printf("# %u\n", f);
        si5351_set_frequency_with_offset_expand((int)f, 5000, f <= BASE_MAX ? 0 : 3);
        int band = f > BASE_MAX * 3u ? 3 : f > BASE_MAX * 2u ? 2 : f > BASE_MAX ? 1 : 0;
        static const uint8_t lg[4] = {0, 40, 48, 68}, rg[4] = {10, 47, 55, 75};  /* rf_f1.c */
        tlv320aic3204_set_gain(lg[band], rg[band]);
    }
    return 0;
}
