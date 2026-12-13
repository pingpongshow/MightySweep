# MightySweep

Open-source firmware for the **SYSJOINT NanoVNA-F V2**, built around the job you are doing: trimming an antenna, finding
a cable fault, checking a filter, measuring a part. A full VNA is still there when you want one.

**[Download](https://github.com/pingpongshow/MightySweep/releases)** ·
**[Install](docs/INSTALL.md)** · **[Manual](docs/MANUAL.md)** · **[Build](docs/BUILD.md)**

| | |
|---|---|
| ![Home](docs/screenshots/home.png) | ![Antenna](docs/screenshots/antenna.png) |
| ![Full VNA](docs/screenshots/full-vna.png) | ![Cable](docs/screenshots/cable.png) |
| ![Filter / Amp](docs/screenshots/filter.png) | ![Component](docs/screenshots/component.png) |

*Pictures from the simulator, with simulated parts. [More pictures](docs/screenshots).*

> **Status: 0.5.0, an early release.** Development builds have been used on **one** NanoVNA-F V2 (Rev.C, LCD ID 008000, bootloader V2.0).
> On that unit it calibrates, sweeps and measures from 50 kHz to 3 GHz, but its accuracy has not been compared with
> another analyser. Keep the stock firmware at hand: going back is copying one file.

## What it does

- **Antenna**: the SWR in large figures, how much to lengthen or shorten, a scan of all bands, an L-match, and an Expert
  view with the Smith chart.
- **Full VNA**: four traces in eleven formats, four markers, up to 801 points, averaging.
- **Cable**: length, faults, loss per band, impedance and velocity factor.
- **Filter / Amp**: loss or gain, −3 dB points, ripple, rejection, pass or fail limits, overload warning.
- **Component**: inductance, capacitance, resistance, Q and self-resonance.
- **Calibration** that notices the wrong part, does every range with one fitting of each, and picks the right one later.
- **Sweeps saved** as Touchstone files, and a saved curve to compare with while you work.
- **Dark, daylight and night red** displays. Everything works by touch or with the three keys.

| | | |
|---|---|---|
| ![Calibration](docs/screenshots/calibrate-isolation.png) | ![Daylight](docs/screenshots/daylight.png) | ![Night red](docs/screenshots/night-red.png) |

## MightyVNA, the companion app

**[MightyVNA](https://github.com/pingpongshow/MightyVNA)** is a native macOS app for NanoVNA-class analysers and the
LibreVNA: live charts, calibration, limits and export, with no Python to install. The two are tested together, in the
simulator and on the analyser.

MightySweep answers the stock firmware's USB commands, so other programs written for these analysers should keep working.
NanoVNA-Saver's command sequences are part of the tests.

## Supported hardware

| Model | State |
|---|---|
| NanoVNA-F V2, LCD ID 008000, ADF4350/ADF4351-type signal chips (some Rev.C units) | Runs on one unit |
| NanoVNA-F V2 with HMC830-type signal chips (Rev.D) or other screens | Experimental: never run on one |
| NanoVNA-F V3 (Port 1 only, up to 3 GHz); the original NanoVNA-F (up to 1.3 GHz) | Experimental: never run on one |
| NanoVNA-H4 (50 kHz to 1.5 GHz), with the same screens redrawn for its 480 × 320 display | Experimental: never run on one |
| NanoVNA V2 with the 4-inch display, SAA-2N (to 3 GHz); LiteVNA 64 (to 4 GHz) | Experimental: never run on one |

**Never install one model's file on another**, and read [docs/MODELS.md](docs/MODELS.md) before trying an experimental
one. Units sold under the same name and revision differ inside. Owners who can test are very welcome.

| | | |
|---|---|---|
| ![Antenna on the H4](docs/screenshots/h4/antenna.png) | ![Full VNA on the H4](docs/screenshots/h4/full-vna.png) | ![Cable on the H4](docs/screenshots/h4/cable.png) |

*The screens on the NanoVNA-H4, V2 and LiteVNA 64, from the simulator.*

## Install, and go back

1. Get the stock firmware from [SYSJOINT](https://www.sysjoint.com/) first, as your way back.
2. Hold the **middle key** while switching on. A small drive appears on the computer.
3. Copy `update.bin` to it, wait for the copy to finish, eject it, and switch off and on.
4. Touch the four crosses, then calibrate.

Going back is the same with the stock `update.bin`. MightySweep never writes the bootloader, so update mode stays
available. Please read the [full guide](docs/INSTALL.md) first: it covers checking your unit and what to do when
something goes wrong.

## Build

```sh
make              # build/update.bin (needs the Arm GNU Toolchain)
make sim          # build/sim, the same firmware on a simulated analyser
make boards       # the files for the other models
make test         # the tests
```

Details are in [docs/BUILD.md](docs/BUILD.md).

## Help out

Reports from other units are the most useful thing: open an
[issue](https://github.com/pingpongshow/MightySweep/issues) with the LCD ID, hardware revision and bootloader version
from the stock *About* page. Leave out the serial number. Readings of known parts, compared with another analyser, are
just as welcome.

## Licence and credits

GPL-3.0-or-later, see [LICENSE](LICENSE). It is built on VMAT's firmware by Matthieu Van Damme, with ideas from several
others: see [CREDITS.md](CREDITS.md) and [FONTS.md](FONTS.md). No warranty. Not made or endorsed by SYSJOINT or the
NanoVNA projects.
