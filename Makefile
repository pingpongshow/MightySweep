# The firmware for the NanoVNA-F V2, and its simulator on this computer.
#
#   make            build/update.bin, checked
#   make sim        build/sim, the same firmware on a simulated analyser (sim/README.md)
#   make test       the tests
#   make screenshots  the pictures in docs/screenshots
#   make clean
#
# The ARM toolchain is taken from ~/Applications/arm-gnu-toolchain if it is there, otherwise from
# PATH. libopencm3 is fetched at a pinned commit by tools/fetch-libopencm3.sh.

TOOLCHAIN_BIN ?= $(firstword $(wildcard $(HOME)/Applications/arm-gnu-toolchain/arm-gnu-toolchain-*/bin))
ifneq ($(TOOLCHAIN_BIN),)
PREFIX := $(TOOLCHAIN_BIN)/arm-none-eabi-
else
PREFIX := arm-none-eabi-
endif
CC := $(PREFIX)gcc
OPENCM3 := third_party/libopencm3
# The build date the image carries is the last commit's, so the same sources give the same bytes.
export SOURCE_DATE_EPOCH ?= $(shell git log -1 --format=%ct 2>/dev/null || date +%s)

# USB identity: the stock strings by default, so the programs that look for them find the analyser.
USB_VENDOR ?= SYSJOINT

WARN := -Wall -Wextra -Wshadow -Wno-unused-parameter
ARCH := -mcpu=cortex-m3 -mthumb -msoft-float
CFLAGS := $(ARCH) -Os -g -std=c11 $(WARN) -ffunction-sections -fdata-sections -fno-common -D_DEFAULT_SOURCE -DSTM32F1 \
	-I$(OPENCM3)/include -DUSB_VENDOR='"$(USB_VENDOR)"' -fstack-usage
LDFLAGS := $(ARCH) -nostartfiles --specs=nano.specs -Wl,--gc-sections -Tld/nanovna-f-v2.ld \
	-L$(OPENCM3)/lib -L$(OPENCM3)/lib/stm32/f1 -Wl,-Map,build/firmware.map
COMMON := $(wildcard src/common/*.c)
TARGET := $(wildcard src/target/*.c)
HEADERS := $(wildcard src/common/*.h src/target/*.h)
OBJ := $(patsubst src/%.c,build/obj/%.o,$(COMMON) $(TARGET))
# These are drawn and worked out for every frame: faster code where it counts.
build/obj/common/gfx.o build/obj/common/tools.o: CFLAGS += -O2

.PHONY: all sim test screenshots clean
all: build/update.bin

$(OPENCM3)/lib/libopencm3_stm32f1.a:
	PREFIX=$(PREFIX) TOOLCHAIN_BIN=$(TOOLCHAIN_BIN) tools/fetch-libopencm3.sh

build/obj/%.o: src/%.c $(HEADERS) Makefile | $(OPENCM3)/lib/libopencm3_stm32f1.a
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/firmware.elf: $(OBJ) ld/nanovna-f-v2.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJ) -lopencm3_stm32f1 -lm

build/update.bin: build/firmware.elf tools/check_image.py tools/check_sources.py
	@python3 tools/check_sources.py
	$(PREFIX)objcopy -O binary $< $@
	@python3 tools/check_image.py $@ $< $(PREFIX)nm || (rm -f $@; exit 1)
	@$(PREFIX)size $<
	@cd build && shasum -a 256 update.bin > update.bin.sha256 && cat update.bin.sha256

sim: build/sim
build/sim: $(COMMON) $(wildcard sim/*.c) $(HEADERS) Makefile
	@mkdir -p build
	cc -O1 -g -std=gnu11 $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=undefined -DSIM -Isrc/common -o $@ $(COMMON) $(wildcard sim/*.c) -lm

test: build/sim build/update.bin
	tests/run.sh

screenshots: build/sim
	@mkdir -p docs/screenshots
	sed 's#OUT#docs/screenshots#' docs/screenshots.txt | build/sim
	@python3 tools/shrink_png.py docs/screenshots/*.png

clean:
	rm -rf build
