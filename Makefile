#------------------------------------------------------------------------
#  XFX Chain
#  Copyright (C) 2026  Blamsoft, Inc.
#------------------------------------------------------------------------

# If RACK_DIR is not defined when calling the Makefile, default to two directories above
RACK_DIR ?= ../..

# FLAGS will be passed to both the C and C++ compiler
FLAGS +=
CFLAGS +=
CXXFLAGS +=

# Careful about linking to shared libraries, since you can't assume much about the user's environment and library search path.
# Static libraries are fine, but they should be added to this plugin's build system.
LDFLAGS +=

# Add .cpp and .c files to the build
SOURCES += $(wildcard src/*.cpp)

# Add files to the ZIP package when running `make dist`
# The compiled plugin and "plugin.json" are automatically added.
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += $(wildcard presets)

# Include the Rack plugin Makefile framework
include $(RACK_DIR)/plugin.mk

FLAGS += -fno-strict-aliasing
# Rack's compile.mk passes -funsafe-math-optimizations, which does not include
# -ffinite-math-only or -ffast-math. Pin the finite-math switch off so
# comparisons used by the NaN guards cannot be deleted if a toolchain spec
# turns finite-math on. The guards themselves use a bit test (xfxFinite).
FLAGS += -fno-finite-math-only
ifdef ARCH_LIN
FLAGS += -I./src -include force_link_glibc_2.23.h
endif
ifdef ARCH_WIN
LDFLAGS += -static-libgcc
endif
