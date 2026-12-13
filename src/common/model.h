/* The analysers this firmware is built for: one image each (make BOARD=...). What differs in the screens, the
 * commands and the calibrations is here; the hardware is in src/target. */
#ifndef MODEL_H
#define MODEL_H

#if defined(BOARD_F_V3)

/* Measured by two owners with DipStick, whose driver the hardware code here follows; never run with this one.
 * How its port 2 is switched isn't known, so it measures Port 1 only. */
#define MODEL_NAME "NanoVNA-F V3"
#define MODEL_ID "NanoVNA-F_V3"            /* what `info` answers: programs tell the models apart by it */
#define MODEL_MAX_HZ 3000000000u
#define MODEL_MAX_TEXT "3 GHz"
#define MODEL_MAX_INFO "3GHz"
#define MODEL_S21 0
#define MODEL_CRYSTAL "12 MHz"
#define MODEL_BREAKS {23500000u}           /* the signal source changes at these: nothing is interpolated across them */
#define MODEL_EXPERIMENTAL 1

#elif defined(BOARD_F)

#define MODEL_NAME "NanoVNA-F"
#define MODEL_ID "NanoVNA-F"
#define MODEL_MAX_HZ 1300000000u
#define MODEL_MAX_TEXT "1.3 GHz"
#define MODEL_MAX_INFO "1.3GHz"
#define MODEL_S21 1
#define MODEL_CRYSTAL "12.288 MHz"
#define MODEL_BREAKS {270000001u, 540000001u, 810000001u}  /* another harmonic or receiver gain from each */
#define MODEL_EXPERIMENTAL 1

#else

#define BOARD_F_V2 1
#define MODEL_NAME "NanoVNA-F V2"
#define MODEL_ID "NanoVNA-F_V2"
#define MODEL_MAX_HZ 3000000000u
#define MODEL_MAX_TEXT "3 GHz"
#define MODEL_MAX_INFO "3GHz"
#define MODEL_S21 1
#define MODEL_CRYSTAL "12 MHz"
#define MODEL_BREAKS {135000000u}
#define MODEL_EXPERIMENTAL 0

#endif
#endif
