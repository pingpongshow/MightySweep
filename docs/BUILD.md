# Build MightySweep

## The firmware

You need:

- the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) for `arm-none-eabi`
  (releases are built with 16.2.rel1), in `PATH` or unpacked in `~/Applications/arm-gnu-toolchain/`
- `make`, `git` and Python 3
- an internet connection the first time: [libopencm3](https://libopencm3.org) is fetched at a fixed commit

```sh
git clone https://github.com/pingpongshow/MightySweep.git
cd MightySweep
make
```

This gives `build/update.bin` and `build/update.bin.sha256`. The build ends with two checks, and deletes an image that
fails them: that it fits its place in memory, and that only one function can write the flash, never the bootloader.

The build date inside is that of the last commit, so the same commit and compiler should give the same file.

[Install it](INSTALL.md) like a release.

## The simulator

```sh
make sim
```

builds `build/sim`, the same screens, maths and commands on a simulated analyser. It needs only a C compiler. See
[sim/README.md](../sim/README.md).

## The tests

```sh
make test
```

| Test | What it covers |
|---|---|
| Screens | Every screen is drawn, and nothing overflows |
| `tests/values.py` | Readings of simulated parts against their true values |
| `tests/apps.py` | The USB commands, as MightyVNA and NanoVNA-Saver send them, and the drive's file system |
| `tests/si5351_ref.py` | The low-band signal chip's settings against an independent calculation |
| `tests/qemu_smoke.sh` | The image starts behind a bootloader (needs `qemu-system-arm`, otherwise skipped) |

`MIGHTYVNA=path/to/MightyVNA make test` adds [MightyVNA](https://github.com/pingpongshow/MightyVNA)'s own driver
(macOS, with Swift). The tests have only been run on macOS.

None of this can show how a real display, touch panel, receiver or USB port behaves.

`make screenshots` redraws the pictures in the documentation.

## Where things are

| Folder | |
|---|---|
| `src/common` | Screens, tools, maths, commands and files: no hardware |
| `src/target` | The NanoVNA-F V2's hardware |
| `src/common/engine.h` | The line between the two |
| `sim` | The simulated analyser behind the same line |
| `tools` | Image checks, font converter |

Comments that point to `docs/firmware-hardware.md` or `docs/device-protocol.md` mean
[VMAT's notes](https://github.com/matsvandamme/vmat-vna/tree/main/docs) on this analyser, which the hardware code
comes from.
