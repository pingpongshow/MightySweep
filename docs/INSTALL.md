# Install MightySweep, update it, or go back

This is for the NanoVNA-F V2. For the F V3 and the original F, which nobody has tried yet, read [MODELS.md](MODELS.md)
first.

You need the analyser, a USB data cable and a computer. There is no installer: the analyser's own bootloader
takes one file, `update.bin`.

## Before you start

**Check the model.** The released file is for the **SYSJOINT NanoVNA-F V2** only. Open *About* (or watch the start
screen) in the stock firmware and compare:

| | The analyser it was developed on |
|---|---|
| Model | NanoVNA-F V2, 50 kHz to 3 GHz |
| Hardware | Rev.C |
| LCD ID | 008000 |
| Bootloader | V2.0 |
| Stock firmware before | 0.5.0 |

Units sold under the same name differ inside. If yours shows something else, it may not start properly, and nobody has
tried it yet, though it is meant to work on a Rev.D ([MODELS.md](MODELS.md)). Going back is then your way out, so have the next item ready first. **Never install it on another model.**

**Get the stock firmware.** Download the NanoVNA-F V2 firmware from [SYSJOINT](https://www.sysjoint.com/) and keep it.
It is not included here. Its zip holds an `update.bin` too, so keep the two files in separate folders.

**Know what is lost.** The calibrations saved in the stock firmware are replaced. Note anything you need from them.

**Charge the battery**, or leave the analyser plugged in throughout.

## Install

1. Download `MightySweep-<version>-NanoVNA-F-V2.zip` from the
   [releases page](https://github.com/pingpongshow/MightySweep/releases) and unpack it. Optionally check the file:

   ```sh
   shasum -a 256 -c update.bin.sha256
   ```

2. Switch the analyser off. Hold the **middle key** and switch it on. It shows its update screen, and a small drive
   appears on the computer.
3. Copy `update.bin` to that drive, with exactly that name.
   - Windows and Linux: copy it as usual.
   - macOS: copying in Finder works too, but Terminal avoids the extra hidden files (use the drive's own name):

     ```sh
     cp -X update.bin "/Volumes/NO NAME/"
     ```
4. **Wait until the copy has finished, then eject the drive.** Don't just pull the cable.
5. Switch the analyser off and on. The bootloader installs the file, then MightySweep starts.
6. The first start asks you to touch four crosses. Use something pointed: this sets up the touch panel.
7. [Calibrate](MANUAL.md#calibrate) before you trust any reading.

## Update

Do the same with the newer `update.bin`. Calibrations, settings and saved sweeps have stayed in place in every update
so far.

## Go back to the stock firmware

Do the same with the stock `update.bin`. Then calibrate again in the stock firmware, because MightySweep uses the same
memory for its own calibrations.

MightySweep never writes the bootloader or the processor's option bytes, and the build refuses an image that could. So
update mode (middle key while switching on) stays available even if a firmware does not start.

## If something is wrong

| What you see | Try |
|---|---|
| No drive appears | Another USB cable: many only charge. Hold the middle key *before* switching on. |
| The old firmware still starts | The file must be called `update.bin`, not `update (1).bin`, and sit at the top level of the drive. |
| Black, white or scrambled screen | Switch off, hold the **right key**, switch on: the screen is reset completely. |
| Touch lands in the wrong place | With the keys: Home, *Display*, *Touch panel*. Then touch the four crosses. |
| It still does not work | Put the stock firmware back, and [open an issue](https://github.com/pingpongshow/MightySweep/issues) with the LCD ID, hardware revision, bootloader version and a photo. Leave out the serial number. |

There is no warranty. You install it at your own risk.
