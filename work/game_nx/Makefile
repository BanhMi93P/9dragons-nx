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
APP_VERSION := 1.0.9
APP_ICON    := $(TOPDIR)/icon.jpg
export APP_TITLE APP_AUTHOR APP_VERSION APP_ICON

# Rendering backend:
#   make               / make BACKEND=deko3d  -> native deko3d dkgles3 (9dragons_nx.nro, default)
#   make BACKEND=mesa                         -> legacy switch-mesa GLES3 (9dragons_nx_mesa.nro, rollback)
BACKEND ?= deko3d
ifneq ($(BACKEND),mesa)
  ifneq ($(BACKEND),deko3d)
    $(error Invalid BACKEND=$(BACKEND); expected mesa or deko3d)
  endif
endif

# Build optimization modes:
#   make               -> LTO=1, PGO=none (default)
#   make LTO=0         -> plain -O2 build (no LTO)
#   make PGO=generate  -> instrumented NRO (9dragons_nx_pgo_gen.nro) writing pgo/nd_pgo_*.stream
#   make PGO=use       -> LTO=1 + PGO profile from $(PGO_DIR)/*.gcda
LTO     ?= 1
PGO     ?= none
ifeq ($(origin PGO_DIR), undefined)
  PGO_DIR := $(CURDIR)/pgo
endif

ifeq ($(BACKEND),deko3d)
  BUILD        := build-deko3d
  OUT_TARGET   := $(TARGET)
  DEFINES      += -DND_BACKEND_DEKO3D=1
  SOURCES      := source source/dkgles3
  INCLUDES     := source source/dkgles3
else ifeq ($(PGO),generate)
  override LTO := 0
  BUILD        := build-pgo-gen
  OUT_TARGET   := $(TARGET)_pgo_gen
  DEFINES      += -DND_PGO_GENERATE=1
  SOURCES      := source
  INCLUDES     := source
else ifeq ($(PGO),use)
  BUILD        := build-pgo-use
  OUT_TARGET   := $(TARGET)_mesa
  SOURCES      := source
  INCLUDES     := source
else ifeq ($(PGO),none)
  BUILD        := build-mesa
  OUT_TARGET   := $(TARGET)_mesa
  SOURCES      := source
  INCLUDES     := source
else
  $(error Invalid PGO=$(PGO); expected none, generate, or use)
endif

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

OPT_CFLAGS  :=
OPT_LDFLAGS :=

ifeq ($(LTO),1)
  OPT_CFLAGS  += -flto -fno-fat-lto-objects
  OPT_LDFLAGS += -flto=4 -flto-partition=balanced -fno-strict-aliasing
endif

ifneq ($(BUILD),$(notdir $(CURDIR)))
  WIN_PGO_DIR    := $(shell cygpath -w "$(PGO_DIR)")
  WIN_PGO_PREFIX := $(shell cygpath -w "$(CURDIR)/$(BUILD)")
  ifeq ($(PGO),use)
    ifeq ($(wildcard $(PGO_DIR)/*.gcda),)
      $(error PGO=use requires merged .gcda files in $(PGO_DIR); run tools/pgo_merge.py first)
    endif
  endif
  export PGO_DIR WIN_PGO_DIR WIN_PGO_PREFIX LTO PGO BUILD OUT_TARGET
endif

ifeq ($(PGO),generate)
  OPT_CFLAGS  += '-fprofile-generate=$(WIN_PGO_DIR)' '-fprofile-prefix-path=$(WIN_PGO_PREFIX)' \
                 -fno-profile-values -fprofile-update=single -fprofile-info-section=gcov_info
  OPT_LDFLAGS += '-fprofile-generate=$(WIN_PGO_DIR)'
else ifeq ($(PGO),use)
  OPT_CFLAGS  += '-fprofile-use=$(WIN_PGO_DIR)' '-fprofile-prefix-path=$(WIN_PGO_PREFIX)' \
                 -fprofile-correction -fno-profile-values -fprofile-partial-training \
                 -Wno-missing-profile -Wno-coverage-mismatch \
                 --param=max-inline-insns-auto=64 --param=inline-unit-growth=12
  OPT_LDFLAGS += '-fprofile-use=$(WIN_PGO_DIR)' -fprofile-correction -fno-profile-values \
                 -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch
endif

CFLAGS   := -g -Wall -Wno-unused-function -Wno-format-truncation -Wno-misleading-indentation -Wno-unused-variable -Wno-comment -O2 -ffunction-sections $(OPT_CFLAGS) $(ARCH) $(DEFINES) \
            -DCRASH_LOG_PRINTF=stallPrintf -DLOAD_ADDRESS=0xC0000000 \
            $(INCLUDE) -D__SWITCH__
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS  := -g $(ARCH)

ifeq ($(BACKEND),deko3d)
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) $(OPT_LDFLAGS) -Wl,-Map,$(notdir $*.map) \
            -Wl,--wrap,malloc -Wl,--wrap,calloc -Wl,--wrap,realloc \
            -Wl,--wrap,memalign -Wl,--wrap,free

LIBS := -lSDL2 -ldeko3d -lz -lnx -lm
else
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) $(OPT_LDFLAGS) -Wl,-Map,$(notdir $*.map) \
            -Wl,--wrap,malloc -Wl,--wrap,calloc -Wl,--wrap,realloc \
            -Wl,--wrap,memalign -Wl,--wrap,free \
            -Wl,--wrap,nvMapCreate -Wl,--wrap,nvMapClose -Wl,--wrap,nvAddressSpaceMap \
            -Wl,--wrap,nouveau_device_new

LIBS := -lSDL2 -lGLESv2 -lEGL -lglapi -ldrm_nouveau -lz -lnx -lm
endif

LIBDIRS := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT  := $(CURDIR)/$(OUT_TARGET)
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

.PHONY: all clean clean-pgo
all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
$(BUILD):
	@mkdir -p $@
clean:
	@rm -fr $(BUILD) $(OUT_TARGET).nro $(OUT_TARGET).nacp $(OUT_TARGET).elf $(OUT_TARGET).lst
clean-pgo:
	@rm -fr build-pgo-gen build-pgo-use $(TARGET)_pgo_gen.nro $(TARGET)_pgo_gen.nacp $(TARGET)_pgo_gen.elf
else
DEPENDS := $(OFILES:.o=.d)
NROFLAGS := --icon=$(APP_ICON) --nacp=$(OUTPUT).nacp
all : $(OUTPUT).nro
# Keep --wrap providers, top-level asm trampolines, and crash backtracing out of LTO
ifeq ($(LTO),1)
sd2_gpuarena.o:  CFLAGS += -fno-lto
nd_patches.o:    CFLAGS += -fno-lto
crash_handler.o: CFLAGS += -fno-lto
endif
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
