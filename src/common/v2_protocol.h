/* What a computer sends: lines for the shell, and on the V2 family the binary commands its programs use. */
#ifndef V2_PROTOCOL_H
#define V2_PROTOCOL_H
#include <stdint.h>

/* One received byte. A whole command or line is carried out before this returns. */
void host_input(uint8_t c);
#endif
