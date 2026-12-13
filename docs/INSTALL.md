# Install MightySweep, update it, or go back

This is for the NanoVNA-F V2. For the other models, which nobody has tried yet, read [MODELS.md](MODELS.md) first. The
[H4](#nanovna-h4) and the [V2 and LiteVNA 64](#nanovna-v2-and-litevna-64) are installed another way.

You need the analyser, a USB data cable and a computer. There is no installer: the analyser's own bootloader
takes one file, `update.bin`.

## Before you start

**Check the model.** Each released file is for one model, named in the file. The one for the **SYSJOINT NanoVNA-F V2** is the
only one that has run on an analyser. Open *About* (or watch the start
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

## NanoVNA-H4

**Experimental: never run on one.** The H4 has no update drive. It takes a new firmware through its processor's own
update mode (DFU), which no firmware can remove. You need [dfu-util](https://dfu-util.sourceforge.net) on the computer.

1. Download `MightySweep-<version>-EXPERIMENTAL-NanoVNA-H4.zip` from the
   [releases page](https://github.com/pingpongshow/MightySweep/releases) and unpack it.
   Switch off, hold the **jog switch pressed in**, and switch on. The screen stays dark: that is the update mode.
2. Copy out what is in the analyser now, settings and calibrations included, and keep that file:

   ```sh
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:262144 -U my-h4-backup.bin
   ```

   Check that the file is 262 144 bytes long. If this fails, get the H4's firmware from
   [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D/releases) first, so that you have a way back. Don't go on without one.
3. Install:

   ```sh
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D update.bin
   ```

4. Switch off and on, touch the four crosses, and calibrate.

To go back, do the same with your backup, or with NanoVNA-D's `.bin` file for the H4, in step 3. MightySweep can also
start the update mode itself: *Display*, *Hardware*, *Update mode*.

## NanoVNA V2 and LiteVNA 64

**Experimental: never run on one.** Only for the V2 with the **4-inch, 480 × 320 screen** (sold as SAA-2N) and for the
**LiteVNA 64**. Not for a V2 Plus, Plus4, or one with a smaller screen.

> **The V2 carries a real risk.** On some SAA-2Ns the bootloader doesn't connect when it is started with the jog, only
> when a running firmware starts it. If this firmware then fails to start, or the power goes off halfway, such a unit
> can only be repaired with an SWD programmer. Try it on yours first: hold the jog to the **left** while switching on,
> and see whether the computer finds a serial port. If it doesn't, don't install this unless you have that programmer.

1. **Have the way back ready.** What is inside can't be copied out. Get the firmware for your unit as a `.bin` file from
   its maker (Zeenko's, for the SAA-2N and the LiteVNA, are on [zeenko.tech](https://zeenko.tech/)).
2. Start the bootloader: *CONFIG*, *BOOTLOAD*, *RESET AND ENTER* in the stock firmware, or hold the jog while switching
   on: to the left on a V2, pushed in on a LiteVNA. The screen may stay white or as it was.
3. Install `update.bin` with a program for the V2:
   - Windows: NanoVNA-QT, as the [V2's manual](https://nanorfe.com/nanovna-v2-user-manual.html) describes
     under *Firmware Update*.
   - macOS and Linux: `bootload_firmware.py` from the
     [V2's firmware](https://github.com/nanovna-v2/NanoVNA2-firmware), with Python and `pyserial`, and your port's name:

     ```sh
     python3 bootload_firmware.py -s /dev/cu.usbmodem1 -f update.bin
     ```

   For the LiteVNA, use the program its maker recommends if there is one; it speaks the same commands.
4. Switch off and on. If the picture is upside down, press the jog left or right. Touch the four crosses, and calibrate.

To go back, do the same with the stock file, then switch off completely, USB cable out, before the first use, and calibrate
again. MightySweep starts the bootloader with *Display*, *Hardware*, *Update mode*, or the command `dfu` over USB. If
it won't start on a V2, hold the jog **in** or to the **right** while switching on.

## If something is wrong

| What you see | Try |
|---|---|
| No drive appears | Another USB cable: many only charge. Hold the middle key *before* switching on. |
| The old firmware still starts | The file must be called `update.bin`, not `update (1).bin`, and sit at the top level of the drive. |
| Black, white or scrambled screen | Switch off, hold the **right key**, switch on: the screen is reset completely. |
| Touch lands in the wrong place | With the keys: Home, *Display*, *Touch panel*. Then touch the four crosses. |
| It still does not work | Put the stock firmware back, and [open an issue](https://github.com/pingpongshow/MightySweep/issues) with the LCD ID, hardware revision, bootloader version and a photo. Leave out the serial number. |

There is no warranty. You install it at your own risk.
