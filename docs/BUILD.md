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

For the other models, which nobody has run yet ([MODELS.md](MODELS.md)):

```sh
make BOARD=f-v3   # build/f-v3/update.bin, NanoVNA-F V3
make BOARD=f      # build/f/update.bin, the original NanoVNA-F
make BOARD=h4     # build/h4/update.bin, NanoVNA-H4
make BOARD=v2     # build/v2/update.bin, NanoVNA V2 with the 4" screen
make BOARD=litevna64  # build/litevna64/update.bin, LiteVNA 64
make boards       # all six
```

`make` gives `build/update.bin` and `build/update.bin.sha256`. The build ends with two checks, and deletes an image that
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
| `tests/chips.py` | What the other models' signal chips and codec are sent, against DipStick's, NanoVNA-D's, the V2's and AetherVNA's drivers |
| `tests/h4_receiver.c` | The H4's receiver code, fed by a made-up codec |
| `tests/v2_usb.py` | The V2's and the LiteVNA's binary USB commands, as NanoVNA-Saver sends them |
| `tests/models.py` | The other models' firmware on the simulator |
| `tests/qemu_smoke.sh` | The image starts, behind a bootloader or (H4) by itself (needs `qemu-system-arm`, otherwise skipped) |

`MIGHTYVNA=path/to/MightyVNA make test` adds [MightyVNA](https://github.com/pingpongshow/MightyVNA)'s own driver
(macOS, with Swift). `DIPSTICK=path/to/NanoVNA-DipStick make test` runs the chip comparison against
[DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick)'s files themselves instead of recorded results; `V2` and
`MCULIB`, and `AETHERVNA`, do the same for the last two (`tests/chips.py`). The tests have only been run on macOS.

None of this can show how a real display, touch panel, receiver or USB port behaves.

`make screenshots` redraws the pictures in the documentation, and `make release` packs the files for every model.

## Where things are

| Folder | |
|---|---|
| `src/common` | Screens, tools, maths, commands and files: no hardware |
| `src/common/model.h` | What differs between the models |
| `src/target` | The hardware; one `receiver_*.c` for each model with the F's processor |
| `src/target/h4` | The NanoVNA-H4's own hardware |
| `src/target/v2` | The NanoVNA V2's and the LiteVNA 64's |
| `src/common/v2_protocol.c` | Their binary commands on USB |
| `src/common/engine.h` | The line between the two |
| `sim` | The simulated analyser behind the same line |
| `tools` | Image checks, font converter |

Comments that point to `docs/firmware-hardware.md` or `docs/device-protocol.md` mean
[VMAT's notes](https://github.com/matsvandamme/vmat-vna/tree/main/docs) on this analyser, which the hardware code
comes from.
