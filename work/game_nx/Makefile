#---------------------------------------------------------------------------------
# 9dragons_nx -- Nintendo Switch offline loader for 9Dragons Mobile (0.3.61)
# Unity 6000.3.27f1 / URP Mobile / IL2CPP / arm64-v8a + switch-mesa (GLES3)
# Adapted from LaLemniscata/sd2-nx & simplePsyduck/cwkingdom_nx (MIT)
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO in your environment. (export DEVKITPRO=/c/devkitPro)")
endif
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := 9dragons_nx
APP_TITLE   := 9Dragons NX
APP_AUTHOR  := Bánh Mì
APP_VERSION := 1.0.2
APP_ICON    := $(TOPDIR)/icon.jpg
export APP_TITLE APP_AUTHOR APP_VERSION APP_ICON

BUILD    := build
SOURCES  := source
INCLUDES := source

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS   := -g -Wall -Wno-unused-function -Wno-format-truncation -Wno-misleading-indentation -Wno-unused-variable -Wno-comment -O2 -ffunction-sections $(ARCH) $(DEFINES) \
            -DCRASH_LOG_PRINTF=stallPrintf -DLOAD_ADDRESS=0xC0000000 \
            $(INCLUDE) -D__SWITCH__
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS  := -g $(ARCH)

LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map) \
            -Wl,--wrap,malloc -Wl,--wrap,calloc -Wl,--wrap,realloc \
            -Wl,--wrap,memalign -Wl,--wrap,free \
            -Wl,--wrap,nvMapCreate -Wl,--wrap,nvMapClose -Wl,--wrap,nvAddressSpaceMap \
            -Wl,--wrap,nouveau_device_new

LIBS := -lSDL2 -lGLESv2 -lEGL -lglapi -ldrm_nouveau -lz -lnx -lm

LIBDIRS := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

export LD      := $(CXX)
export OFILES  := $(SFILES:.s=.o) $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(PORTLIBS)/include/SDL2 -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean
all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
$(BUILD):
	@mkdir -p $@
clean:
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
else
DEPENDS := $(OFILES:.o=.d)
NROFLAGS := --icon=$(APP_ICON) --nacp=$(OUTPUT).nacp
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
