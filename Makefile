# The firmware, and its simulator on this computer.
#
#   make                 build/update.bin for the NanoVNA-F V2, checked
#   make BOARD=f-v3      build/f-v3/update.bin for the NanoVNA-F V3      (never run on one: docs/MODELS.md)
#   make BOARD=f         build/f/update.bin for the original NanoVNA-F   (never run on one)
#   make boards          all three
#   make sim             build/sim, the same firmware on a simulated analyser (sim/README.md); BOARD= as above
#   make test            the tests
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
BOARD ?= f-v2
ifeq ($(BOARD),f-v2)
OUT := build
else
OUT := build/$(BOARD)
endif
BOARD_FILE := $(subst -,_,$(BOARD))
BOARD_DEF := -DBOARD_$(shell echo $(BOARD_FILE) | tr a-z A-Z)
ifeq ($(wildcard src/target/receiver_$(BOARD_FILE).c),)
$(error BOARD is f-v2, f-v3 or f)
endif
OPENCM3 := third_party/libopencm3
# The build date the image carries is the last commit's, so the same sources give the same bytes.
export SOURCE_DATE_EPOCH ?= $(shell git log -1 --format=%ct 2>/dev/null || date +%s)

# USB identity: the stock strings by default, so the programs that look for them find the analyser.
ifeq ($(BOARD),f)
USB_VENDOR ?= DEEPELEC
else
USB_VENDOR ?= SYSJOINT
endif

WARN := -Wall -Wextra -Wshadow -Wno-unused-parameter
ARCH := -mcpu=cortex-m3 -mthumb -msoft-float
CFLAGS := $(ARCH) -Os -g -std=c11 $(WARN) -ffunction-sections -fdata-sections -fno-common -D_DEFAULT_SOURCE -DSTM32F1 \
	-I$(OPENCM3)/include $(BOARD_DEF) -DUSB_VENDOR='"$(USB_VENDOR)"' -fstack-usage
LDFLAGS := $(ARCH) -nostartfiles --specs=nano.specs -Wl,--gc-sections -Tld/nanovna-f-v2.ld \
	-L$(OPENCM3)/lib -L$(OPENCM3)/lib/stm32/f1 -Wl,-Map,$(OUT)/firmware.map
COMMON := $(wildcard src/common/*.c)
TARGET := $(filter-out src/target/receiver_%,$(wildcard src/target/*.c)) src/target/receiver_$(BOARD_FILE).c
HEADERS := $(wildcard src/common/*.h src/target/*.h)
OBJ := $(patsubst src/%.c,$(OUT)/obj/%.o,$(COMMON) $(TARGET))
# These are drawn and worked out for every frame: faster code where it counts.
$(OUT)/obj/common/gfx.o $(OUT)/obj/common/tools.o: CFLAGS += -O2

.PHONY: all boards sim test screenshots clean
all: $(OUT)/update.bin

boards:
	$(MAKE)
	$(MAKE) BOARD=f-v3
	$(MAKE) BOARD=f

$(OPENCM3)/lib/libopencm3_stm32f1.a:
	PREFIX=$(PREFIX) TOOLCHAIN_BIN=$(TOOLCHAIN_BIN) tools/fetch-libopencm3.sh

$(OUT)/obj/%.o: src/%.c $(HEADERS) Makefile | $(OPENCM3)/lib/libopencm3_stm32f1.a
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/firmware.elf: $(OBJ) ld/nanovna-f-v2.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJ) -lopencm3_stm32f1 -lm

$(OUT)/update.bin: $(OUT)/firmware.elf tools/check_image.py tools/check_sources.py
	@python3 tools/check_sources.py
	$(PREFIX)objcopy -O binary $< $@
	@python3 tools/check_image.py $@ $< $(PREFIX)nm || (rm -f $@; exit 1)
	@$(PREFIX)size $<
	@cd $(OUT) && shasum -a 256 update.bin > update.bin.sha256 && cat update.bin.sha256

sim: $(OUT)/sim
$(OUT)/sim: $(COMMON) $(wildcard sim/*.c) $(HEADERS) Makefile
	@mkdir -p $(OUT)
	cc -O1 -g -std=gnu11 $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=undefined -DSIM $(BOARD_DEF) -Isrc/common -o $@ $(COMMON) $(wildcard sim/*.c) -lm

test:
	$(MAKE) boards
	$(MAKE) sim
	$(MAKE) BOARD=f-v3 sim
	$(MAKE) BOARD=f sim
	tests/run.sh

screenshots: build/sim
	@mkdir -p docs/screenshots
	sed 's#OUT#docs/screenshots#' docs/screenshots.txt | build/sim
	@python3 tools/shrink_png.py docs/screenshots/*.png

clean:
	rm -rf build
