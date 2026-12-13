/* The receivers' ear: PA0 sampled at 300 kS/s, round and round, and the detector run on it at 12 kHz. */
#ifndef SAMPLES_H
#define SAMPLES_H

#include <stdbool.h>
#include <stdint.h>

#include "../../common/engine.h"

#define SAMPLES_MAX 28
void samples_init(void);
/* One receiver state: `skip` cycles of the IF (1/12 ms each) to settle, then `blocks` measured. `fade`: those in the
 * middle count more, which keeps tones near the IF out. The result is in the units of 14 equal blocks. */
struct cplx samples_take(int skip, int blocks, bool fade, bool *clip);
/* When the last ones ended, in microseconds. */
uint32_t samples_at(void);
#endif
