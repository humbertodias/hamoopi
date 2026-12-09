ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO := $(abspath $(ROOT)/../..)
BUILD_DIR ?= $(REPO)/build-libretro
OUT_DIR := $(ROOT)/out
CMAKE_BUILD_TYPE ?= Release
JOBS ?=
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
CORE_EXT := dylib
RETROARCH ?= $(or $(wildcard /Applications/RetroArch.app/Contents/MacOS/RetroArch),retroarch)
else ifeq ($(OS),Windows_NT)
CORE_EXT := dll
RETROARCH ?= retroarch
else
CORE_EXT := so
RETROARCH ?= retroarch
endif

.PHONY: compile run

compile:
	cmake -S "$(REPO)" -B "$(BUILD_DIR)" \
		-DHAMOOPI_LIBRETRO=ON -DCMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" $(CMAKE_ARGS)
	+cmake --build "$(BUILD_DIR)" --config "$(CMAKE_BUILD_TYPE)" \
		--target hamoopi_libretro $(if $(JOBS),--parallel $(JOBS))
	cmake --install "$(BUILD_DIR)" --config "$(CMAKE_BUILD_TYPE)" \
		--component HAMOOPI_Libretro --prefix "$(OUT_DIR)"

run: compile
	@printf 'system_directory = "%s"\nlibretro_info_path = "%s"\nconfig_save_on_exit = "false"\n' \
		"$(OUT_DIR)/system" "$(OUT_DIR)/info" > "$(OUT_DIR)/retroarch.cfg"
	"$(RETROARCH)" --appendconfig "$(OUT_DIR)/retroarch.cfg" \
		-L "$(OUT_DIR)/cores/hamoopi_libretro.$(CORE_EXT)" $(RETROARCH_ARGS)
