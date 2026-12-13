#!/bin/sh
# make test: everything that can be tested without the analyser.
#   DIPSTICK=path/to/NanoVNA-DipStick    compares the other models' chip commands with that project's drivers
#   MIGHTYVNA=path/to/MightyVNA make test     also runs that app's own driver against the simulator
set -e
cd "$(dirname "$0")/.."
OUT=build/screens
rm -rf "$OUT" && mkdir -p "$OUT"
sed "s#OUT#$OUT#" tests/screens.txt | build/sim > build/screens.log || { echo "FAIL screens"; exit 1; }
! grep -q "over=1" build/screens.log || { echo "FAIL a screen had more on it than fits"; exit 1; }
echo "ok   screens: $(ls "$OUT" | wc -l | tr -d ' ') pictures in $OUT"
python3 tests/values.py build/sim
python3 tests/apps.py build/sim build/update.bin
cc -std=c11 -Wall -Wextra -o build/si5351_dump tests/si5351_dump.c src/common/si5351.c
python3 tests/si5351_ref.py build/si5351_dump
cc -std=c11 -Wall -Wextra -o build/chips tests/chips.c src/common/hmc830.c src/common/v3_synth.c src/common/f_synth.c src/common/si5351.c -lm
python3 tests/chips.py build/chips $DIPSTICK
python3 tests/models.py build/f-v3/sim build/f/sim
tests/qemu_smoke.sh
tests/qemu_smoke.sh build/f-v3
tests/qemu_smoke.sh build/f
if [ -n "$MIGHTYVNA" ]; then
    export MIGHTYVNA
    SCRATCH=$PWD/build/app-driver
    swift build --package-path tests/app-driver --scratch-path "$SCRATCH" >build/app-driver.log 2>&1 || { tail -20 build/app-driver.log; exit 1; }
    BIN=$(swift build --package-path tests/app-driver --scratch-path "$SCRATCH" --show-bin-path)
    rm -f build/port
    printf 'dut ant\nserve build/port\n' > build/serve.txt
    build/sim < build/serve.txt > /dev/null &
    SIM=$!
    trap 'kill $SIM 2>/dev/null' EXIT
    sleep 1
    "$BIN/Check" "$PWD/build/port"
fi
echo "all tests passed"
