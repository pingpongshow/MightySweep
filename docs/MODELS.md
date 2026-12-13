# Which analysers, and how sure is it?

| Model | File | Range | State |
|---|---|---|---|
| **NanoVNA-F V2, ADF4350-type signal chips** (Rev.C) | `build/update.bin` | 50 kHz–3 GHz, S11 and S21 | Runs on one unit: LCD ID 008000, bootloader V2.0 |
| **NanoVNA-F V2, HMC830-type signal chips** (Rev.D) | the same file | 50 kHz–3 GHz, S11 and S21 | **Never run on one** |
| **NanoVNA-F V3** | `build/f-v3/update.bin` | 50 kHz–3 GHz of its 6, S11 only | **Never run on one** |
| **NanoVNA-F**, the original | `build/f/update.bin` | 50 kHz–1.3 GHz, S11 and S21 | **Never run on one** |
| **NanoVNA-H4** (STM32F303, 4" 480 × 320 screen) | `build/h4/update.bin` | 50 kHz–1.5 GHz, S11 and S21 | **Never run on one** |
| NanoVNA V2 family, LiteVNA | | | Later |
| NanoVNA-H (2.8") | | | Not possible: 16 KB of working memory |

"Never run on one" means it has only been tested on a computer. What was tested there:

- The commands to the signal chips and the codec are the same, write for write, as those of
  [DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick)'s drivers, which run on their owners' units. The H4's
  are those of [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D).
- The image starts, fits, and can't write the bootloader.
- The screens, calibration and tools work on a simulated analyser with that model's limits.

Not tested: the display, touch panel, receiver, USB and battery gauge of those models. Expect something to be wrong.

## If you own one and want to try

1. **Make sure of your way back first.** Get your model's stock `update.bin`, install it once, and see that the analyser
   still starts.
   On a NanoVNA-H4, [copy out what is in it now](INSTALL.md#nanovna-h4) instead.
2. Build the file for your model ([BUILD.md](BUILD.md)) and install it like any other ([INSTALL.md](INSTALL.md); the H4
   has [its own way](INSTALL.md#nanovna-h4)). Never install one model's file on another.
3. Look at *Display*, *About*: the line *Signal chips* says what was found.
4. Calibrate, then try these and report them in an [issue](https://github.com/pingpongshow/MightySweep/issues), with your
   hardware revision and LCD ID but without the serial number:

| Try | It should show |
|---|---|
| The 50 Ω load again, after calibrating | SWR below about 1.05 |
| A cable of known length, its far end open, with *Cable* | Its length, and *Open* |
| The same cable, about 1 m, in *Full VNA* near 14 MHz | A negative reactance, such as 5 − j100 Ω |
| An antenna you know | What another analyser shows |
| Port 1 to Port 2 with a cable (not the F V3) | S21 near 0 dB after the S21 steps |

If the cable reads as length 0 or its reactance is positive, the phase is mirrored on your board. Please report that
above all. From a computer, the command `ifsign` says which way it is, and `ifsign 1` or `ifsign -1` turns it round until
the next start; calibrate again after it.

## What differs

**F V2, Rev.D.** The two kinds of signal chip can't be asked what they are, so at the start the firmware tries the Rev.C
commands, listens for a signal above 135 MHz, and tries the Rev.D ones if there is none. A Rev.D therefore takes about a
second longer to start. Its backlight was found on the pin that sounds the buzzer on a Rev.C, so there is no beep.

**F V3.** How its receiver is switched to Port 2 isn't confirmed, so *Filter / Amp*, the S21 traces and the S21
calibration steps are left out. The range stops at 3 GHz.

**Original F.** Above 270 MHz it measures with harmonics, so it gets noisier there. Its stock firmware keeps its settings
in the memory MightySweep uses for calibrations: calibrate again after going back.

**NanoVNA-H4.**

- A sweep has up to 401 points, and a calibration 201.
- Above 300 MHz it measures with harmonics, so it gets noisier there.
- H4s are made with one of three signal chips that can't be told apart by asking them. The firmware starts with the
  Si5351. If readings are wrong or jump about, try the others: *Display*, *Hardware*, *Signal chip kind*, then calibrate
  again.
- It has no beeper. The jog switch works as the three keys.
- Its calibrations go where NanoVNA-D keeps its own: calibrate again after going back.
- The memory card is not used, and the larger NanoVNA-H 4 clones with other screens are not covered.

On the F V3, the original F and the H4, **Save** is refused: on the first two, sweeps would go on the update drive, and
nobody has looked at how theirs are laid out; the H4 has only its card. A computer can still read and save sweeps over USB.
