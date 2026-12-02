# Build the chibi PIC16F877 example with MPLAB XC8.
#   make                      build examples/hello -> build/hello.hex
#   make XC8=/path/to/xc8-cc  use another compiler location
#   make APP=examples/foo     build another example folder
#   make XTAL=4000000         crystal frequency in Hz (default 20 MHz)
#   make VDD=3V3 XTAL=4000000 3.3 V build for a PIC16LF877 (default VDD=5V)

XC8     ?= /Applications/microchip/xc8/v3.00/bin/xc8-cc
MCU     ?= 16F877
APP     ?= examples/hello
OUT     ?= build
XTAL    ?= 20000000
VDD     ?= 5V

CFLAGS  = -mcpu=$(MCU) -O2 -std=c99 -I. -D_XTAL_FREQ=$(XTAL)UL

ifeq ($(VDD),3V3)
    CFLAGS += -DCHB_VDD_3V3=1
else ifneq ($(VDD),5V)
    $(error VDD must be 5V or 3V3, not '$(VDD)')
endif
SRCS    = chibi.c chb_hal.c $(wildcard $(APP)/*.c)
NAME    = $(notdir $(APP))

all: $(OUT)/$(NAME).hex

$(OUT)/$(NAME).hex: $(SRCS) chibi.h chibi_cfg.h chb_hal.h $(OUT)/$(NAME).flags
	$(XC8) $(CFLAGS) -o $(OUT)/$(NAME).elf $(SRCS)

# Records the compiler flags, so changing XTAL or VDD forces a rebuild
$(OUT)/$(NAME).flags: FORCE
	@mkdir -p $(OUT)
	@echo '$(CFLAGS)' | cmp -s - $@ || echo '$(CFLAGS)' > $@

clean:
	rm -rf $(OUT)

.PHONY: all clean FORCE
