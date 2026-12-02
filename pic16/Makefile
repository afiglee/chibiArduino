# Build the chibi PIC16F877 example with MPLAB XC8.
#   make                      build examples/hello -> build/hello.hex
#   make XC8=/path/to/xc8-cc  use another compiler location
#   make APP=examples/foo     build another example folder
#   make XTAL=4000000         crystal frequency in Hz (default 20 MHz)

XC8     ?= /Applications/microchip/xc8/v3.00/bin/xc8-cc
MCU     ?= 16F877
APP     ?= examples/hello
OUT     ?= build
XTAL    ?= 20000000

CFLAGS  = -mcpu=$(MCU) -O2 -std=c99 -I. -D_XTAL_FREQ=$(XTAL)UL
SRCS    = chibi.c chb_hal.c $(wildcard $(APP)/*.c)
NAME    = $(notdir $(APP))

all: $(OUT)/$(NAME).hex

$(OUT)/$(NAME).hex: $(SRCS) chibi.h chibi_cfg.h chb_hal.h
	mkdir -p $(OUT)
	$(XC8) $(CFLAGS) -o $(OUT)/$(NAME).elf $(SRCS)

clean:
	rm -rf $(OUT)

.PHONY: all clean
