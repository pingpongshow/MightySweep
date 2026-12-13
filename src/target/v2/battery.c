/* The LiteVNA 64's battery, through the touch controller's own input for it (a quarter of it, against 3.2 V): 4.07 V read
 * 1299 on AetherVNA's. */
#include "../../common/engine.h"
#include "../touch.h"

#ifdef BOARD_LITEVNA64
uint32_t engine_battery_mv(void)
{
    uint32_t sum = 0;
    touch_ask(0xA4);                                 /* the first one after the panel was read is off */
    for (int i = 0; i < 4; i++) sum += touch_ask(0xA4);
    return sum * 4070u / (4 * 1299u);
}
#else
uint32_t engine_battery_mv(void) { return 0; }
#endif
