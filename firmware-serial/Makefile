# Name: Makefile
# Project: PDK-Digital-Clock-Serial
# Author: serisman <github@serisman.com>
# Creation Date: 2025-07-17
# License: GPLv3

# NOTE:  If easypdkprog can't find the hardware, use Device Manager to force it to 'USB Serial Device', possibly COM2 (or other low #).
#        Version 10.0.26100.9278 (6/21/2006) seems to work fine.
# ---------------------------------------------------------------------

#DEVICE = PMS152
DEVICE = PFS154
#DEVICE = PFS173
F_CPU = 524288
TARGET_VDD_MV = 3300
TARGET_VDD = 3.3
#LAYOUT = 1
#DEBUG = 1

# LAYOUT 0 is the original 0.39" display/pcb
# LAYOUT 1 is a 0.56" display/pcb with alternate pin layout
# LAYOUT 2 is a 0.80" display/pcb with alternate pin layout, and separate blink segment pins

# ---------------------------------------------------------------------

OUTPUT_NAME = DigitalClockSerial_$(DEVICE)
LAYOUT ?= 0
DEBUG ?= 0

ifeq ($(DEVICE), PFS154)
	ARCH = pdk14
else ifeq ($(DEVICE), PFS173)
	ARCH = pdk15
else ifeq ($(DEVICE), PMS152)
	ARCH = pdk14
else ifeq ($(DEVICE), PMS154C)
	ARCH = pdk14
endif

BUILD_DIR = .build
OUTPUT_DIR = .output

OUTPUT = $(OUTPUT_DIR)/$(OUTPUT_NAME)

SOURCES = main.c
OBJECTS = $(patsubst %.c,$(BUILD_DIR)/%.rel,$(SOURCES))

# http://sdcc.sourceforge.net/doc/sdccman.pdf
COMPILE = sdcc -m$(ARCH) -c --std-sdcc11 --opt-code-size -D$(DEVICE) -DF_CPU=$(F_CPU) -DTARGET_VDD_MV=$(TARGET_VDD_MV) -DLAYOUT=$(LAYOUT) -DDEBUG=$(DEBUG) -I.
LINK = sdcc -m$(ARCH)
EASYPDKPROG = easypdkprog

# symbolic targets:
all: size

print-%: ; @echo $* = $($*)

$(BUILD_DIR)/%.rel: %.c
	-mkdir -p $(dir $@)
	$(COMPILE) -o $@ $<

$(OUTPUT).ihx: $(OBJECTS)
	-mkdir -p $(dir $(OUTPUT))
	$(LINK) --out-fmt-ihx -o $(OUTPUT).ihx $(OBJECTS)

$(OUTPUT).bin: $(OUTPUT).ihx
	makebin -p $(OUTPUT).ihx $(OUTPUT).bin

build: $(OUTPUT).bin

size: build
	@echo '---------- Segments ----------'
	@egrep '(ABS|REL),CON' $(OUTPUT).map | grep -v '\.ABS\.' | gawk '{print strtonum("0x" $$2) " " $$0}' | /usr/bin/sort -n -k1 | cut -f2- -d' '
	@echo '------------------------------'
	@gawk '/^:......00/ {n += strtonum("0x" substr($$0,2,2))} END {print "Size of $(OUTPUT_NAME): " n/2 " words"}' $(OUTPUT).ihx

program: size
	$(EASYPDKPROG) -n $(DEVICE) write $(OUTPUT).ihx
erase:
	$(EASYPDKPROG) -n $(DEVICE) erase
probe:
	$(EASYPDKPROG) probe
run:
	$(EASYPDKPROG) -r $(TARGET_VDD) start

clean:
	rm -r -f $(BUILD_DIR) $(OUTPUT_DIR)
