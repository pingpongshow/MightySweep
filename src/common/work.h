/* One piece of memory three jobs share, never at once: the curves of the frame on the screen, a
 * block of the drive being written, a page of the flash being written. Whoever writes a block or a
 * page calls work_taken(), and the curves are worked out again for the next frame. */
#ifndef WORK_H
#define WORK_H
#include <stdint.h>
#include "drive_window.h"
#include "flash_window.h"
#include "model.h"

/* Three traces and a Smith curve (two numbers a point) of a whole sweep, and a comparison. */
#define WORK_POINTS (MODEL_POINTS > 401 ? 4900 : 2500)
union work {
    int16_t curves[WORK_POINTS];
    uint8_t block[DRIVE_BLOCK];
    uint8_t page[FLASH_PAGE];
};
extern union work work;
void work_taken(void);
#endif
