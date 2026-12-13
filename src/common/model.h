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

#elif defined(BOARD_H4)

/* Hugen's 4-inch NanoVNA-H4; the hardware code follows NanoVNA-D's, which runs on it. Never run with this one. */
#define MODEL_NAME "NanoVNA-H4"
#define MODEL_ID "NanoVNA-H4"
#define MODEL_BOARD "NanoVNA-H 4"          /* as its own firmware's `info` has it, for the programs that look for that */
#define MODEL_MAX_HZ 1500000000u
#define MODEL_MAX_TEXT "1.5 GHz"
#define MODEL_MAX_INFO "1.5GHz"
#define MODEL_S21 1
#define MODEL_CRYSTAL "8 MHz"
#define MODEL_BREAKS {100000001u, 300000101u, 600000001u, 900000301u}  /* other PLLs, harmonics or gains from each */
#define MODEL_EXPERIMENTAL 1
/* 48 KB of memory and 256 KB of flash, where the others have 64 and 512 or more. */
#define MODEL_POINTS 401
#define MODEL_POINTS_TEXT "401"
#define MODEL_CAL_POINTS 201
#define MODEL_DRIVE 0                       /* nowhere to save to yet */
#define MODEL_SMALL_SCREEN 1
#define MODEL_UPDATE_MODE 1

#elif defined(BOARD_V2)

/* OwO's NanoVNA V2 (board V2_2) with the 4-inch 480 x 320 display: sold as SAA-2N. The hardware code follows the V2's own
 * firmware and V2-DipStick, which runs on one. Never run with this one. */
#define MODEL_NAME "NanoVNA V2"
#define MODEL_ID "NanoVNA-V2"
#define MODEL_BOARD "NanoVNA V2_2, 4 inch (SAA-2N)"
#define MODEL_MAX_HZ 3000000000u
#define MODEL_MAX_TEXT "3 GHz"
#define MODEL_MAX_INFO "3GHz"
#define MODEL_S21 1
#define MODEL_CRYSTAL "24 MHz"
#define MODEL_BREAKS {140000000u}
#define MODEL_EXPERIMENTAL 1
/* 48 KB of memory, 256 KB of flash. */
#define MODEL_POINTS 401
#define MODEL_POINTS_TEXT "401"
#define MODEL_CAL_POINTS 201
#define MODEL_CAL_SLOTS 6
#define MODEL_DRIVE 0
#define MODEL_SMALL_SCREEN 1
#define MODEL_UPDATE_MODE 1
#define MODEL_BATTERY 0                     /* its lights show the battery; the processor can't read it */
#define MODEL_BACKLIGHT 0                   /* always on */
#define MODEL_TURNED 1                      /* the SAA-2N's display sits the other way up in its case */
/* The V2 family's binary commands on USB, and what its registers F0 to F4 say: the numbers its own firmware gives, which
 * the programs go by. */
#define MODEL_V2_PROTOCOL 1
#define MODEL_V2_VERSION {2, 1, 2, 1, 3}

#elif defined(BOARD_LITEVNA64)

/* Zeenko's LiteVNA 64. The hardware code follows AetherVNA's measurements and driver. Never run with this one. The
 * hardware goes to 6.3 GHz; frequencies are 32 bits here, and the screens were made for no more than this. */
#define MODEL_NAME "LiteVNA 64"
#define MODEL_ID "LiteVNA64"
#define MODEL_MAX_HZ 4000000000u
#define MODEL_MAX_TEXT "4 GHz"
#define MODEL_MAX_INFO "4GHz"
#define MODEL_S21 1
#define MODEL_CRYSTAL "24 MHz"
#define MODEL_BREAKS {100000000u}
#define MODEL_EXPERIMENTAL 1
#define MODEL_DRIVE 0                       /* it has a slot for a memory card; not used yet */
#define MODEL_SMALL_SCREEN 1
#define MODEL_UPDATE_MODE 1
#define MODEL_MIDDLE_KEY 0                  /* pushing its wheel in can't be read */
#define MODEL_TURNED 0
#define MODEL_V2_PROTOCOL 1
#define MODEL_V2_VERSION {2, 1, 2, 2, 2}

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

#ifndef MODEL_POINTS
#define MODEL_POINTS 801                   /* the most in a sweep, and in a calibration */
#define MODEL_POINTS_TEXT "801"
#define MODEL_CAL_POINTS 401
#endif
#ifndef MODEL_DRIVE
#define MODEL_DRIVE 1                       /* its memory chip as a drive: saved sweeps, updates */
#endif
#ifndef MODEL_CAL_SLOTS
#define MODEL_CAL_SLOTS 7                   /* one more than there are ranges: the old calibration stays until the new one is whole */
#endif
#ifndef MODEL_SMALL_SCREEN
#define MODEL_SMALL_SCREEN 0                /* 480 x 320 in place of 800 x 480 */
#endif
#ifndef MODEL_UPDATE_MODE
#define MODEL_UPDATE_MODE 0                 /* new firmware goes in through a bootloader on USB, not over the drive */
#endif
#ifndef MODEL_BATTERY
#define MODEL_BATTERY 1
#endif
#ifndef MODEL_BACKLIGHT
#define MODEL_BACKLIGHT 1
#endif
#ifndef MODEL_MIDDLE_KEY
#define MODEL_MIDDLE_KEY 1
#endif
#ifndef MODEL_V2_PROTOCOL
#define MODEL_V2_PROTOCOL 0
#endif
/* The NanoVNA-H4 has 8 KB that only the processor itself can reach, zero at the start: for what no DMA touches. */
#if defined(BOARD_H4) && !defined(SIM)
#define OWN_RAM __attribute__((section(".ccm")))
#else
#define OWN_RAM
#endif
#endif
