#!/bin/sh
# Starts an image in QEMU (netduino2: a Cortex-M3 with flash at 0x08000000 and enough RAM) behind
# a stand-in for the bootloader's hand-over, and checks that it reaches main, points the vector
# table at 0x08010000 and gets through board_init (clocks, tick) without a fault.
#
# The emulated chip is an STM32F2, not the F1 of the analyser: its peripherals are elsewhere, so
# the display, USB and receiver set-up after board_init are not exercised. This proves the link
# address, the vectors, the hand-over and the C start-up, nothing about the hardware.
#
# The NanoVNA-H4's image has no bootloader before it: it starts by itself, on a Cortex-M4F (olimex-stm32-h405),
# and is followed as far as its first use of a pin: that chip has none where the STM32F303 has them.
#
#   tests/qemu_smoke.sh [build/f-v3 | build/f | build/h4 | build/v2 | build/litevna64]
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build}
TOOLCHAIN_BIN=$(ls -d "$HOME"/Applications/arm-gnu-toolchain/arm-gnu-toolchain-*/bin 2>/dev/null | head -1)
P=${TOOLCHAIN_BIN:+$TOOLCHAIN_BIN/}arm-none-eabi-
command -v qemu-system-arm >/dev/null || { echo "skip qemu_smoke: qemu-system-arm is not installed"; exit 0; }
mkdir -p "$OUT/qemu"
PORT=$((20000 + $$ % 10000))
case $OUT in
*h4)
    BASE=08000000 LAST=gpio_mode_setup
    qemu-system-arm -M olimex-stm32-h405 -nographic -monitor none -serial none -S -gdb tcp::$PORT -kernel "$OUT/firmware.elf" & ;;
*v2|*litevna64)
    # After the bootloader's 16 KB, whose place a stack and a jump take here. The STM32F2 has its ports elsewhere, so
    # it goes as far as the clocks.
    BASE=08004000 LAST=gpio_set
    "${P}gcc" -mcpu=cortex-m3 -mthumb -nostdlib -DIMAGE=0x08004000 -T tests/qemu_boot_stub.ld -o "$OUT/qemu/stub.elf" tests/qemu_boot_stub.S
    qemu-system-arm -M netduino2 -nographic -monitor none -serial none -S -gdb tcp::$PORT \
        -kernel "$OUT/qemu/stub.elf" -device loader,file="$OUT/update.bin",addr=0x08004000 & ;;
*)
    BASE=08010000 LAST=backlight_init
    "${P}gcc" -mcpu=cortex-m3 -mthumb -nostdlib -T tests/qemu_boot_stub.ld -o "$OUT/qemu/stub.elf" tests/qemu_boot_stub.S
    qemu-system-arm -M netduino2 -nographic -monitor none -serial none -S -gdb tcp::$PORT \
        -kernel "$OUT/qemu/stub.elf" -device loader,file="$OUT/update.bin",addr=0x08010000 & ;;
esac
QEMU=$!
trap 'kill $QEMU 2>/dev/null' EXIT
sleep 1
"${P}gdb" -q -batch -nx "$OUT/firmware.elf" \
    -ex "target remote :$PORT" \
    -ex "break main" -ex "break blocking_handler" -ex "break hard_fault_handler" -ex "break $LAST" \
    -ex "continue" -ex "printf \"STOP1 %s\\n\", \$_function ? \"\" : \"\"" -ex "info symbol \$pc" \
    -ex "continue" -ex "info symbol \$pc" \
    -ex "printf \"VTOR %08x\\n\", *(unsigned int *)0xE000ED08" \
    -ex "printf \"SP %08x\\n\", \$sp" > "$OUT/qemu/gdb.log" 2>&1 || true
log="$OUT/qemu/gdb.log"
stops=$(grep -E "^(main|backlight_init|gpio_mode_setup|gpio_set|blocking_handler|hard_fault_handler) in section" "$log" | awk '{print $1}' | tr '\n' ' ')
vtor=$(sed -n 's/^VTOR //p' "$log")
if [ "$stops" = "main $LAST " ] && [ "$vtor" = "$BASE" ]; then
    echo "ok   qemu_smoke $OUT: handed over, reached main, VTOR 0x$vtor, as far as $LAST without a fault"
else
    echo "FAIL qemu_smoke: stopped at: $stops VTOR: $vtor (see $log)"
    exit 1
fi
