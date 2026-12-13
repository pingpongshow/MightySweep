# Credits

MightySweep is copyright © 2026 pingpongshow and, for the parts taken from VMAT, Matthieu Van Damme. GPL-3.0-or-later.

- **VMAT** by Matthieu Van Damme, <https://github.com/matsvandamme/vmat-vna> (its firmware, GPL-3.0-or-later, taken at
  commit 892c0f5 and changed here from December 2026 on): the F V2's receiver, signal chips, calibration, USB, flash and
  drive code, and the safety checks.
- **DipStick**, <https://github.com/HamRadioDude/NanoVNA-DipStick> (GPL-3.0-or-later): how the F V2 Rev.D, the F V3 and
  the original F measure, their chip settings and the displays' register lists come from it, and its owners' test reports
  were a guide throughout. Its drivers are also what `tests/chips.py` compares with; they are not in this repository.
- **NanoVNA** by edy555 and **NanoVNA-D** by DiSlord, <https://github.com/DiSlord/NanoVNA-D> (GPL-3.0-or-later): the
  shell commands and the analyser this family descends from; and how the NanoVNA-H4 measures, its pins, its tuning plan
  and the settings of its chips and display.
- **NanoVNA V2** by OwO, <https://github.com/nanovna-v2/NanoVNA2-firmware>, and its library mculib,
  <https://github.com/gabriel-tenma-white/mculib> (GPL-2.0-or-later): how the V2 measures, its pins and the settings of its
  chips, and the family's USB commands.
- **V2-DipStick**, <https://github.com/ukbodypilot/NanoVNA-V2-DipStick>: the SAA-2N's display, and what its bootloader
  needs.
- **AetherVNA** by the AetherSDR project, <https://github.com/aethersdr/AetherVNA> (GPL-3.0-or-later): how the LiteVNA 64
  measures, its pins and the settings of
  its chips and display, all found out on the bench, and one unit's touch values.
- **NanoVNA-F** by BH5HNU, <https://github.com/flyoob/NanoVNA-F> (GPL-3.0, built on edy555's NanoVNA): the hardware, and the
  original F's tuning plan and codec settings.
- **SYSJOINT**: the F V2 and F V3 hardware.
- **Barlow Semi Condensed** and **Barlow Condensed** by The Barlow Project Authors: see [FONTS.md](FONTS.md).

Linked into the released `update.bin`, and fetched or supplied when building:

- **libopencm3**, <https://libopencm3.org> (LGPL-3.0-or-later), at the commit in `tools/fetch-libopencm3.sh`.
- **newlib**, <https://sourceware.org/newlib/> (BSD-style licences, see its COPYING.NEWLIB), and the GCC runtime library
  (GPL with the runtime exception), from the Arm GNU Toolchain.

Works with **[MightyVNA](https://github.com/pingpongshow/MightyVNA)**, a macOS app for these analysers.
