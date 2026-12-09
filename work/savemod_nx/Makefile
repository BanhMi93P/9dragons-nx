#---------------------------------------------------------------------------------
# 9d_admin -- Standalone Nintendo Switch Homebrew Admin & Save/Server Manager
# Title: 9Dragons Admin Tool | Dev: Bánh Mì | Version: 0.1
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO in your environment. (export DEVKITPRO=/c/devkitPro)")
endif
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := 9d_admin
APP_TITLE   := 9Dragons Admin Tool
APP_AUTHOR  := Banh Mi
APP_VERSION := 0.2
APP_ICON    := $(TOPDIR)/icon.jpg
export APP_TITLE APP_AUTHOR APP_VERSION APP_ICON

BUILD    := build
SOURCES  := source
INCLUDES := source

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS   := -g -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -O2 -ffunction-sections $(ARCH) $(DEFINES) \
            $(INCLUDE) -D__SWITCH__ -std=gnu11
ASFLAGS  := -g $(ARCH)

LDFLAGS  = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS     := -lz -lnx -lm
LIBDIRS  := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD      := $(CC)
export OFILES  := $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean
all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
$(BUILD):
	@mkdir -p $@
clean:
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
else
DEPENDS  := $(OFILES:.o=.d)
NROFLAGS := --icon=$(APP_ICON) --nacp=$(OUTPUT).nacp --romfsdir=$(TOPDIR)/romfs
all : $(OUTPUT).nro
$(OUTPUT).nacp : $(MAKEFILE_LIST)
	@nacptool --create "$(APP_TITLE)" "Banh Mi" "$(APP_VERSION)" $@ $(NACPFLAGS)
	@for i in 0 1 2 3 4 5 6 7 8 9 10 11; do \
	  off=$$((i * 768 + 512)); \
	  dd if=/dev/zero of="$@" bs=1 seek=$$off count=256 conv=notrunc 2>/dev/null; \
	  printf '\x42\xc3\xa1\x6e\x68\x20\x4d\xc3\xac' | dd of="$@" bs=1 seek=$$off conv=notrunc 2>/dev/null; \
	done
	@echo built ... $(notdir $@)
$(OUTPUT).nro : $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf : $(OFILES)
-include $(DEPENDS)
endif
