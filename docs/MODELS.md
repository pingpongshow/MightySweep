# Which analysers, and how sure is it?

| Model | File | Range | State |
|---|---|---|---|
| **NanoVNA-F V2, ADF4350-type signal chips** (Rev.C) | `build/update.bin` | 50 kHz–3 GHz, S11 and S21 | Runs on one unit: LCD ID 008000, bootloader V2.0 |
| **NanoVNA-F V2, HMC830-type signal chips** (Rev.D) | the same file | 50 kHz–3 GHz, S11 and S21 | **Never run on one** |
| **NanoVNA-F V3** | `build/f-v3/update.bin` | 50 kHz–3 GHz of its 6, S11 only | **Never run on one** |
| **NanoVNA-F**, the original | `build/f/update.bin` | 50 kHz–1.3 GHz, S11 and S21 | **Never run on one** |
| **NanoVNA-H4** (STM32F303, 4" 480 × 320 screen) | `build/h4/update.bin` | 50 kHz–1.5 GHz, S11 and S21 | **Never run on one** |
| **NanoVNA V2 with the 4" 480 × 320 screen** (SAA-2N, board V2_2) | `build/v2/update.bin` | 50 kHz–3 GHz, S11 and S21 | **Never run on one** |
| **LiteVNA 64** | `build/litevna64/update.bin` | 50 kHz–4 GHz of its 6.3, S11 and S21 | **Never run on one** |
| NanoVNA V2 with a 2.8" or 3" screen, LiteVNA 62 | | | No: the screens don't fit, or the panel is another one |
| NanoVNA V2 Plus and Plus4 | | | No: part of how they measure is in a closed program inside them |
| NanoVNA-H (2.8") | | | Not possible: 16 KB of working memory |

"Never run on one" means it has only been tested on a computer. What was tested there:

- The commands to the signal chips and the codec are the same, write for write, as those of
  [DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick)'s drivers, which run on their owners' units. The H4's
  are those of [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D). The V2's above 140 MHz are those of
  [its own firmware](https://github.com/nanovna-v2/NanoVNA2-firmware), and the LiteVNA's those of AetherVNA, which was
  measured out on one. The V2's below 140 MHz are the F V2's.
- The image starts, fits, and can't write the bootloader.
- The screens, calibration and tools work on a simulated analyser with that model's limits.

Not tested: the display, touch panel, receiver, USB and battery gauge of those models. Expect something to be wrong.

## If you own one and want to try

1. **Make sure of your way back first.** Get your model's stock `update.bin`, install it once, and see that the analyser
   still starts.
   On a NanoVNA V2 or a LiteVNA, have its firmware ready as a file. On a NanoVNA-H4, [copy out what is in it now](INSTALL.md#nanovna-h4) instead.
2. Build the file for your model ([BUILD.md](BUILD.md)) and install it like any other ([INSTALL.md](INSTALL.md); the
   [H4](INSTALL.md#nanovna-h4) and the [V2 and LiteVNA](INSTALL.md#nanovna-v2-and-litevna-64) have their own ways). Never install one model's file on another.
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

**NanoVNA V2 (4").**

- A sweep has up to 401 points, and a calibration 201. A computer can ask for more.
- Its processor can't read the battery or dim the screen: go by its lights.
- The display sits the other way up in some cases. If the picture is upside down, press the jog left or right on the
  first screen, or choose *Display*, *Hardware*, *Turn picture*.
- While one range is being calibrated again its old calibration is already gone: there is no room for both.

**LiteVNA 64.**

- The range stops at 4 GHz. Its own firmware and AetherVNA go to 6.3.
- A sweep has up to 801 points, and a calibration 401.
- Pushing the wheel in can't be read, so use the touch panel to select. *Turn picture* is there too.
- The memory card is not used.

**NanoVNA V2 and LiteVNA 64 on USB.** They answer the V2's binary commands as well as the shell's, and give themselves out
as a V2 with firmware 1.3 and a LiteVNA 64 with 2.2, because programs go by those numbers. MightyVNA's V2 driver and the
commands NanoVNA-Saver sends were tested against the simulator. What they get has been corrected with the
analyser's own calibration when it has one for that range.

On the F V3, the original F, the H4, the V2 and the LiteVNA, **Save** is refused: on the first two, sweeps would go on the update drive, and
nobody has looked at how theirs are laid out; the others have at most a card. A computer can still read and save sweeps over USB.
