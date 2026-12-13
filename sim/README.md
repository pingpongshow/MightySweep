# The simulator

`make sim` builds `build/sim`: the firmware's own screens, maths and commands on a simulated receiver, flash, drive,
touch panel and keys. It reads one command per line; the list is at the top of `sim.c`.

    printf 'dut ant\nserve /tmp/vna\n' | build/sim

gives a serial port at `/tmp/vna` for a computer program. `tests/screens.txt` draws every screen.

It can't show how the real display, touch panel, keys, USB or receiver behave.
