# The simulator

`make sim` builds `build/sim`: the firmware's own screens, maths and commands on a simulated receiver, flash, drive,
touch panel and keys. It reads one command per line; the list is at the top of `sim.c`.

    printf 'dut ant\nserve /tmp/vna\n' | build/sim

gives a serial port at `/tmp/vna` for a computer program. `tests/screens.txt` draws every screen.

`make BOARD=h4 sim` builds `build/h4/sim`, the NanoVNA-H4's; `f-v3`, `f`, `v2` and `litevna64` work the same way.

It can't show how the real display, touch panel, keys, USB or receiver behave.
