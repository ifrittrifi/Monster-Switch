ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO belum diset)
endif
include $(DEVKITPRO)/libnx/switch_rules

TARGET := monster-switch-probe
APP_TITLE := Monster-Switch Probe
APP_AUTHOR := ifrittrifi
APP_VERSION := 0.1.0

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS := -Wall -O2 -ffunction-sections $(ARCH) -D__SWITCH__ -I$(LIBNX)/include
LDFLAGS := -specs=$(DEVKITPRO)/libnx/switch.specs $(ARCH)

all: $(TARGET).nro

main.o: source/main.c
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: main.o
	$(CC) $(LDFLAGS) $< -L$(LIBNX)/lib -lnx -o $@

$(TARGET).nacp:
	nacptool --create "$(APP_TITLE)" "$(APP_AUTHOR)" "$(APP_VERSION)" $@

$(TARGET).nro: $(TARGET).elf $(TARGET).nacp
	elf2nro $< $@ --nacp=$(TARGET).nacp

clean:
	rm -f main.o $(TARGET).elf $(TARGET).nacp $(TARGET).nro
