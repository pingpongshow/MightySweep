/* The start: board, USB serial port with the shell, display, receiver, then the analyser's loop.
 * Licensed GPL-3.0-or-later (LICENSE). */

#include "../common/app.h"
#include "../common/commands.h"
#include "../common/engine.h"
#include "../common/out.h"
#include "../common/shell.h"
#include "../common/v2_protocol.h"
#include "board.h"
#include "lcd.h"
#include "receiver.h"
#include "touch.h"
#include "usb_cdc.h"

int main(void)
{
    board_init();
    backlight_init();
    /* USB first: whatever the display or the receiver does, the shell is there. */
    usb_cdc_init();
    out_set(usb_cdc_write);
    shell_init(commands);
#ifdef BOARD_F_V3
    lcd_init(true);  /* its stock firmware always sets the panel up */
#else
    lcd_init((board_buttons() & BUTTON_RIGHT) != 0);
#endif
    receiver_init();
    double g[4];
    engine_gains(g, true);
    touch_init();
#ifdef BOARD_F_V2
    /* DipStick found the backlight on the beeper's pin on a Rev.D (Rev.C has it on PA2): held high there. */
    if (receiver_rev_d()) light_not_beeper();
    else
#endif
    beeper_init();
    app_init();
    for (;;) {
        int c = usb_cdc_getc();
        if (c >= 0) {
            app_host_byte(millis());
            host_input((uint8_t)c);
            app_host_byte(millis());
        } else {
            app_poll(millis());
        }
    }
}
