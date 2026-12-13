/* The V2 has the least flash: the rarer functions for floats by way of the ones for doubles, which are there anyway, in
 * place of the library's own (6 KB). */
#ifdef BOARD_V2
#include <math.h>

float sinf(float x) { return (float)sin((double)x); }
float cosf(float x) { return (float)cos((double)x); }
float powf(float x, float y) { return (float)pow((double)x, (double)y); }
float hypotf(float x, float y) { return (float)hypot((double)x, (double)y); }
#else
typedef int nothing_here;
#endif
