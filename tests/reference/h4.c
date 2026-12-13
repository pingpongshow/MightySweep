/* The NanoVNA-H4's drivers as NanoVNA-D has them (si5351.c, tlv320aic3204.c). `init`, or KIND HZ...: each frequency
 * from a chip that was just started. */
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "si5351.c"
#include "tlv320aic3204.c"
bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn)
{
    printf("i2c %02x", addr);
    while (wn--) printf(" %02x", *w++);
    printf("\n");
    return true;
}
void chThdSleepMicroseconds(int us) { printf("wait %d\n", us); }
void chThdSleepMilliseconds(int ms) { printf("wait %d\n", ms * 1000); }
int main(int argc, char **argv)
{
    if (!strcmp(argv[1], "init")) {
        for (const uint8_t *p = si5351_configs; *p; p += *p + 1) si5351_bulk_write(p + 1, *p);
        tlv320aic3204_init();
        tlv320aic3204_select(0);
        tlv320aic3204_select(1);
        return 0;
    }
    si5351_set_band_mode(atoi(argv[1]));
    for (int i = 2; i < argc; i++) {
        uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
        printf("# %u\n", f);
        si5351_reset_cache();
        memset(clk_cache, 0, sizeof clk_cache);
        printf("settle %d\n", si5351_set_frequency(f, 255));
    }
    return 0;
}
