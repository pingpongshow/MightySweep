/* The start: board, USB serial port with the shell, display, receiver, then the analyser's loop.
 * Licensed GPL-3.0-or-later (LICENSE). */

#include "../common/app.h"
#include "../common/commands.h"
#include "../common/engine.h"
#include "../common/out.h"
#include "../common/shell.h"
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
    lcd_init((board_buttons() & BUTTON_RIGHT) != 0);
    receiver_init();
    double g[4];
    engine_gains(g, true);
    touch_init();
    beeper_init();
    app_init();
    for (;;) {
        int c = usb_cdc_getc();
        if (c >= 0) {
            app_host_byte(millis());
            shell_input((char)c);
            app_host_byte(millis());
        } else {
            app_poll(millis());
        }
    }
}
