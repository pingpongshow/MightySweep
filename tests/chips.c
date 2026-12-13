/* What the drivers for the other analysers would send to their chips, one write a line, for
 * tests/chips.py to compare with DipStick's drivers.
 *   chips hmc HZ... | f HZ... | v3 0|1 HZ... | v3init 0|1 | finit
 *   | litevna HZ... | v2 HZ...
 *   | h4init | h4 KIND HZ... (one after the other) | h4each KIND HZ... (each from the start) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/common/adf4350.h"
#include "../src/common/f_synth.h"
#include "../src/common/h4_synth.h"
#include "../src/common/hmc830.h"
#include "../src/common/litevna_synth.h"
#include "../src/common/v3_synth.h"

static void i2c(const char *bus, int addr, const struct si5351_write *w, int n)
{
    for (int i = 0; i < n; i++) {
        printf("%s %02x %02x", bus, addr, w[i].reg);
        for (int k = 0; k < w[i].len; k++) printf(" %02x", w[i].data[k]);
        printf("\n");
    }
}
static void pairs(uint8_t w[4][2])
{
    for (int i = 0; i < 4; i++) printf("i2c 18 %02x %02x\n", w[i][0], w[i][1]);
}

int main(int argc, char **argv)
{
    struct si5351_write w[20];
    uint32_t x[16];
    if (argc < 2) return 1;
    const char *what = argv[1];
    if (!strcmp(what, "hmc"))
        for (int i = 2; i < argc; i++) {
            uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
            struct hmc830_write h[HMC830_TUNE_WRITES];
            for (int chip = 0; chip < 2; chip++) {
                int n = hmc830_tune(f + (chip ? 150000 : 0), h);   /* DipStick's IF */
                for (int k = 0; k < n; k++) printf("hmc%d %02x %06x\n", chip, h[k].reg, (unsigned)h[k].value);
            }
        }
    else if (!strcmp(what, "finit")) {
        uint8_t r, v, p[4][2];
        i2c("i2c", 0x60, w, f_si_init(w));
        for (int i = 0; f_codec_init(i, &r, &v); i++) {
            if (r == F_CODEC_PAUSE) printf("wait 40\n");
            else printf("i2c 18 %02x %02x\n", r, v);
        }
        f_codec_input(false, p);
        pairs(p);
        f_codec_input(true, p);
        pairs(p);
    } else if (!strcmp(what, "f")) {
        struct f_bands band = {-1, -1};
        uint8_t r0 = 0, m0 = 0;
        for (int i = 2; i < argc; i++) {
            uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
            bool changed;
            uint8_t r, m, p[4][2];
            printf("# %u\n", f);
            int n = f_si_tune(f, &band, w, &changed);
            if (n > F_TUNE_WRITES) return 2;
            i2c("i2c", 0x60, w, n);
            if (changed) printf("wait 40\n");
            f_gains(f, &r, &m);
            if (r != r0 || m != m0) {
                f_codec_gain(r, m, p);
                pairs(p);
                printf("wait 40\n");
            }
            r0 = r;
            m0 = m;
        }
    } else if (!strcmp(what, "litevna")) {
        uint32_t last = 0;
        int div = -1;
        i2c("i2c", 0x60, w, litevna_ms_off(w));
        for (int c = 0; c < 2; c++) for (int i = 0; i < 5; i++) printf("mx%d %08x\n", c, (unsigned)litevna_mx_init[i]);
        for (int c = 0; c < 2; c++) for (int i = 0; i < 2; i++) printf("mx%d %08x\n", c, (unsigned)litevna_mx_off[i]);
        i2c("i2c", 0x60, w, litevna_ms_on(w));
        for (int i = 2; i < argc; i++) {
            uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
            if (f < LITEVNA_HIGH_HZ) {
                int n = litevna_ms_tune(f, &last, w);
                if (n < 3 || n > LITEVNA_MS_WRITES) return 2;
                i2c("i2c", 0x60, w, n);
                continue;
            }
            struct litevna_mx m = litevna_mx_tune(f, &div);
            for (int c = 0; c < 2 && m.new_divider; c++) printf("mx%d %08x\n", c, (unsigned)m.r4);
            for (int c = 0; c < 2; c++) printf("mx%d %08x\n", c, (unsigned)m.r0[c]);
        }
    } else if (!strcmp(what, "v2")) {
        for (int i = 2; i < argc; i++)
            for (int c = 0; c < 2; c++) {
                if (adf4350_v2_words((uint32_t)(strtoul(argv[i], 0, 10) / 1000 + (c ? 12 : 0)), c, x) != 0) return 2;
                for (int k = 0; k < 6; k++) printf("adf%d %08x\n", c, (unsigned)x[k]);
            }
    } else if (!strcmp(what, "h4init")) {
        uint8_t r, v, p[4];
        i2c("i2c", 0x60, w, h4_si_init(w));
        for (int i = 0; h4_codec_init(i, &r, &v); i++) printf("i2c 18 %02x %02x\n", r, v);
        for (int k = 0; k < 2; k++) {
            h4_codec_input(k, p);
            printf("i2c 18 %02x %02x %02x %02x %02x\n", H4_CODEC_INPUT, p[0], p[1], p[2], p[3]);
        }
    } else if (!strcmp(what, "h4") || !strcmp(what, "h4each")) {
        struct h4_state s = {(uint8_t)atoi(argv[2]), -1};
        for (int i = 3; i < argc; i++) {
            uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
            bool changed;
            printf("# %u\n", f);
            if (what[2]) s.band = -1;
            int n = h4_si_tune(f, &s, w, &changed);
            if (n > H4_TUNE_WRITES) return 2;
            if (changed) printf("i2c 18 %02x %02x %02x\n", H4_CODEC_GAIN, h4_gain(&s), h4_gain(&s));
            i2c("i2c", 0x60, w, n);
            if (changed) {
                printf("wait 4000\n");
                w[0] = h4_si_reset();
                i2c("i2c", 0x60, w, 1);
            }
            printf("settle %d\n", changed ? 2000 : s.band ? 120 : 100);
        }
    } else if (!strcmp(what, "v3init") || !strcmp(what, "v3")) {
        bool lmx = atoi(argv[2]);
        if (what[2]) {
            int n = v3_si_init(w);
            i2c("i2c-A", 0xc0, w, n);
            i2c("i2c-B", 0xc0, w, n);
            if (lmx) for (int i = 0; i < V3_LMX_INIT_WRITES; i++) printf("lmx 3 %06x\n", (unsigned)v3_lmx_init(i));
            else for (int c = 0; c < 2; c++) for (int i = 0; i < V3_MAX_INIT_WRITES; i++) printf("max%d: %08x\n", c + 1, (unsigned)v3_max_init(i));
            i2c("i2c-B", 0xc0, w, v3_si_lo2(w));
        }
        for (int i = 3; i < argc; i++) {
            uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
            bool low = f < V3_LOW_TOP_HZ;
            printf("# %u\n", f);
            if (low && lmx) for (int k = 0, n = v3_lmx_off(x); k < n; k++) printf("lmx 3 %06x\n", (unsigned)x[k]);
            i2c("i2c-A", 0xc0, w, v3_si_off(w));
            if (low) {
                i2c("i2c-A", 0xc0, w, v3_si_low(f, w));
                printf("wait 3\n");
            }
            for (int c = low; c < 2; c++) {
                uint32_t to = f + (c ? V3_IF1_HZ : 0);
                int n = lmx ? v3_lmx_tune(to, x) : v3_max_tune(c, to, x);
                for (int k = 0; k < n; k++) {
                    if (lmx) printf("lmx %d %06x\n", c + 1, (unsigned)x[k]);
                    else printf("max%d: %08x\n", c + 1, (unsigned)x[k]);
                }
            }
        }
    } else if (!strcmp(what, "errors")) {
        for (int i = 2; i < argc; i++) {
            uint32_t f = (uint32_t)strtoul(argv[i], 0, 10);
            printf("%u hmc %.6f v3 %.6f grid %u\n", f, hmc830_error(f), v3_if_error(f), v3_max_grid(f));
        }
    } else return 1;
    return 0;
}
