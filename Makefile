# The firmware, and its simulator on this computer.
#
#   make                 build/update.bin for the NanoVNA-F V2, checked
#   make BOARD=f-v3      build/f-v3/update.bin for the NanoVNA-F V3      (never run on one: docs/MODELS.md)
#   make BOARD=f         build/f/update.bin for the original NanoVNA-F   (never run on one)
#   make BOARD=h4        build/h4/update.bin for the NanoVNA-H4          (never run on one)
#   make BOARD=v2        build/v2/update.bin for the NanoVNA V2, 4 inch  (never run on one)
#   make BOARD=litevna64 build/litevna64/update.bin for the LiteVNA 64   (never run on one)
#   make boards          all six
#   make sim             build/sim, the same firmware on a simulated analyser (sim/README.md); BOARD= as above
#   make test            the tests
#   make screenshots  the pictures in docs/screenshots
#   make release      a zip for every model in build/release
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
ifeq ($(filter $(BOARD),f-v2 f-v3 f h4 v2 litevna64),)
$(error BOARD is f-v2, f-v3, f, h4, v2 or litevna64)
endif
OPENCM3 := third_party/libopencm3
# The build date the image carries is the last commit's, so the same sources give the same bytes.
export SOURCE_DATE_EPOCH ?= $(shell git log -1 --format=%ct 2>/dev/null || date +%s)

# USB identity: the stock strings by default, so the programs that look for them find the analyser.
ifeq ($(BOARD),f)
USB_VENDOR ?= DEEPELEC
else ifeq ($(BOARD),h4)
USB_VENDOR ?= nanovna.com
else ifneq ($(filter $(BOARD),v2 litevna64),)
USB_VENDOR ?= MightySweep
else
USB_VENDOR ?= SYSJOINT
endif

WARN := -Wall -Wextra -Wshadow -Wno-unused-parameter
ifeq ($(BOARD),h4)
ARCH := -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
CHIP := f3
LD := ld/nanovna-h4.ld
else
ARCH := -mcpu=cortex-m3 -mthumb -msoft-float
CHIP := f1
LD := $(if $(filter $(BOARD),v2),ld/nanovna-v2.ld,$(if $(filter $(BOARD),litevna64),ld/litevna64.ld,ld/nanovna-f-v2.ld))
endif

CFLAGS := $(ARCH) -Os -g -std=c11 $(WARN) -ffunction-sections -fdata-sections -fno-common -D_DEFAULT_SOURCE -DSTM32$(shell echo $(CHIP) | tr a-z A-Z) \
	-I$(OPENCM3)/include $(BOARD_DEF) -DUSB_VENDOR='"$(USB_VENDOR)"' -fstack-usage
LDFLAGS := $(ARCH) -nostartfiles --specs=nano.specs -Wl,--gc-sections -Lld -T$(LD) \
	-L$(OPENCM3)/lib -L$(OPENCM3)/lib/stm32/$(CHIP) -Wl,-Map,$(OUT)/firmware.map
COMMON := $(wildcard src/common/*.c)
ifeq ($(BOARD),h4)
TARGET := $(wildcard src/target/h4/*.c) $(addprefix src/target/,main.c ticks.c engine_board.c flash.c usb_cdc.c syscalls.c)
else ifneq ($(filter $(BOARD),v2 litevna64),)
TARGET := $(filter-out src/target/v2/receiver_%,$(wildcard src/target/v2/*.c)) src/target/v2/receiver_$(BOARD).c \
	$(addprefix src/target/,main.c ticks.c engine_board.c flash.c usb_cdc.c syscalls.c i2c.c touch.c)
else
TARGET := $(filter-out src/target/receiver_% src/target/ticks.c,$(wildcard src/target/*.c)) src/target/receiver_$(BOARD_FILE).c
endif
HEADERS := $(wildcard src/common/*.h src/target/*.h src/target/v2/*.h)
OBJ := $(patsubst src/%.c,$(OUT)/obj/%.o,$(COMMON) $(TARGET))
# These are drawn and worked out for every frame: faster code where it counts, and where there is room.
ifeq ($(filter $(BOARD),h4 v2),)
$(OUT)/obj/common/gfx.o $(OUT)/obj/common/tools.o: CFLAGS += -O2
endif

.PHONY: all boards sim test screenshots release clean
all: $(OUT)/update.bin

boards:
	$(MAKE)
	$(MAKE) BOARD=f-v3
	$(MAKE) BOARD=f
	$(MAKE) BOARD=h4
	$(MAKE) BOARD=v2
	$(MAKE) BOARD=litevna64

$(OPENCM3)/lib/libopencm3_stm32$(CHIP).a:
	PREFIX=$(PREFIX) TOOLCHAIN_BIN=$(TOOLCHAIN_BIN) tools/fetch-libopencm3.sh

$(OUT)/obj/%.o: src/%.c $(HEADERS) Makefile | $(OPENCM3)/lib/libopencm3_stm32$(CHIP).a
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/firmware.elf: $(OBJ) $(LD)
	$(CC) $(LDFLAGS) -o $@ $(OBJ) -lopencm3_stm32$(CHIP) -lm

$(OUT)/update.bin: $(OUT)/firmware.elf tools/check_image.py tools/check_sources.py
	@python3 tools/check_sources.py
	$(PREFIX)objcopy -O binary $< $@
	@python3 tools/check_image.py $@ $< $(PREFIX)nm $(BOARD) || (rm -f $@; exit 1)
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
	$(MAKE) BOARD=h4 sim
	$(MAKE) BOARD=v2 sim
	$(MAKE) BOARD=litevna64 sim
	tests/run.sh

H4_PICTURES := home antenna full-vna cable filter component calibrate-isolation range
screenshots: build/sim
	@mkdir -p docs/screenshots
	sed 's#OUT#docs/screenshots#' docs/screenshots.txt | build/sim
	@python3 tools/shrink_png.py docs/screenshots/*.png
	$(MAKE) BOARD=h4 sim
	@mkdir -p build/h4/pictures docs/screenshots/h4
	sed -e '/^find Save$$/,/^find Stop compare$$/d' -e 's#OUT#build/h4/pictures#' docs/screenshots.txt | build/h4/sim
	cp $(H4_PICTURES:%=build/h4/pictures/%.png) docs/screenshots/h4
	@python3 tools/shrink_png.py docs/screenshots/h4/*.png

release:
	tools/release.sh

clean:
	rm -rf build
