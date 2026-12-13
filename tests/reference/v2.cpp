/* The NanoVNA V2's own ADF4350 driver (mculib's adf4350.hpp and adf4350_set from its synthesizers.hpp, unchanged, as
 * v2-part.h), set as its main2.cpp does, printing what it writes. */
#include <mculib/adf4350.hpp>
#include <stdio.h>
#include <stdlib.h>
typedef int64_t freqHz_t;
namespace board { const uint32_t xtalFreqHz = 24000000; }
#include "v2-part.h"

struct send {
    int lo;
    void operator()(uint32_t w) { printf("adf%d %08x\n", lo, (unsigned)w); }
};
int main(int argc, char **argv)
{
    mculib::ADF4350::ADF4350Driver<send> tx(send{0}), rx(send{1});
    tx.cpCurrent = rx.cpCurrent = 6;
    rx.rfPower = 0;
    tx.rfPower = 3;
    for (int i = 1; i < argc; i++) {
        freqHz_t f = atoll(argv[i]) / 12000 * 12000;
        adf4350_set(tx, f, 12000);
        adf4350_set(rx, f + 12000, 12000);
    }
}
