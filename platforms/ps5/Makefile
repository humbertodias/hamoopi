ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO := $(abspath $(ROOT)/../..)
BUILD_DIR ?= $(REPO)/build-ps5
DOCKER_IMAGE ?= hamoopi-ps5
CMAKE_BUILD_TYPE ?= Release
JOBS ?=
TITLE_ID := PPSA80211
PS5_NATIVE_TOOLS ?= /opt/ps5-native
FOLDER := $(ROOT)/out/$(TITLE_ID)
PACKAGE := $(ROOT)/out/HAMOOPI-ps5-$(CMAKE_BUILD_TYPE).zip
LIBRETRO_PACKAGE := $(ROOT)/out/HAMOOPI-libretro-ps5-$(CMAKE_BUILD_TYPE).zip

.PHONY: compile image elf package

compile: image
	docker run --rm --user "$$(id -u):$$(id -g)" -v "$(REPO):/src" \
		-e CMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -e JOBS="$(JOBS)" "$(DOCKER_IMAGE)"

image:
	docker build -t "$(DOCKER_IMAGE)" - < "$(ROOT)/Dockerfile.ps5"

elf:
	@test -n "$(PS5_PAYLOAD_SDK)" && test -f "$(PS5_PAYLOAD_SDK)/toolchain/prospero.cmake" || \
		{ echo "Set PS5_PAYLOAD_SDK to the installed PS5 payload SDK" >&2; exit 1; }
	cmake -S "$(REPO)" -B "$(BUILD_DIR)" -G "Unix Makefiles" \
		-DCMAKE_TOOLCHAIN_FILE="$(PS5_PAYLOAD_SDK)/toolchain/prospero.cmake" \
		-DCMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -DHAMOOPI_PS5=ON -DHAMOOPI_LIBRETRO=ON $(CMAKE_ARGS)
	cmake --build "$(BUILD_DIR)" --target HAMOOPI hamoopi_libretro --parallel $(JOBS)
	cmake --install "$(BUILD_DIR)" --component HAMOOPI_Libretro --prefix "$(BUILD_DIR)/libretro"
	if [ -x "$(PS5_NATIVE_TOOLS)/ps5-native-tool" ]; then \
		set -e; \
		cmake --build "$(BUILD_DIR)" --target HAMOOPI_ps5_native --parallel $(JOBS); \
		test "$$(stat -c %s "$(BUILD_DIR)/HAMOOPI_ps5_native_pie.elf")" -gt 1000000; \
		llvm-nm-18 "$(BUILD_DIR)/HAMOOPI_ps5_native_pie.elf" | grep -q ' _start$$'; \
		test "$$(stat -c %s "$(BUILD_DIR)/eboot.bin")" -gt 100000; \
	fi
	test -s "$(BUILD_DIR)/HAMOOPI.elf"

package: elf
	@set -eu; \
		mkdir -p "$(ROOT)/out"; \
		work=$$(mktemp -d "$(ROOT)/out/.package.XXXXXX"); \
		trap 'rm -rf "$$work"' EXIT; \
		cmake --install "$(BUILD_DIR)" --prefix "$$work/$(TITLE_ID)" --component HAMOOPI_Runtime; \
		test -s "$$work/$(TITLE_ID)/HAMOOPI.elf"; \
		cp "$$work/$(TITLE_ID)/HAMOOPI.elf" "$$work/$(TITLE_ID)/eboot.elf"; \
		rm -f "$$work/$(TITLE_ID)/HAMOOPI.elf"; \
		if [ ! -s "$(BUILD_DIR)/eboot.bin" ] || [ ! -s "$(PS5_NATIVE_TOOLS)/libc.prx" ]; then \
			echo "Native eboot.bin requires $(PS5_NATIVE_TOOLS)" >&2; \
			exit 1; \
		fi; \
		cp "$(BUILD_DIR)/eboot.bin" "$$work/$(TITLE_ID)/eboot.bin"; \
		mkdir -p "$$work/$(TITLE_ID)/sce_sys" "$$work/$(TITLE_ID)/sce_module"; \
		cp "$(PS5_NATIVE_TOOLS)/libc.prx" "$$work/$(TITLE_ID)/sce_module/libc.prx"; \
		chmod 755 "$$work/$(TITLE_ID)/eboot.bin" "$$work/$(TITLE_ID)/sce_module/libc.prx"; \
		cp "$(PS5_NATIVE_TOOLS)/LICENSE" "$$work/$(TITLE_ID)/sce_module/libc.prx.LICENSE.txt"; \
		cp "$(ROOT)/sce_sys/icon0.png" "$$work/$(TITLE_ID)/sce_sys/icon0.png"; \
		cp "$(ROOT)/sce_sys/param.json" "$$work/$(TITLE_ID)/sce_sys/param.json"; \
		grep -q '"titleId": "$(TITLE_ID)"' "$$work/$(TITLE_ID)/sce_sys/param.json"; \
		magic=$$(od -An -tx1 -N4 "$$work/$(TITLE_ID)/eboot.bin" | tr -d ' \n'); \
		test "$$magic" = "4f153d1d"; \
		test -s "$$work/$(TITLE_ID)/eboot.bin"; \
		test -x "$$work/$(TITLE_ID)/eboot.bin"; \
		test -s "$$work/$(TITLE_ID)/eboot.elf"; \
		test -s "$$work/$(TITLE_ID)/sce_module/libc.prx"; \
		test -x "$$work/$(TITLE_ID)/sce_module/libc.prx"; \
		test -s "$$work/$(TITLE_ID)/sce_sys/icon0.png"; \
		test -s "$$work/$(TITLE_ID)/sce_sys/param.json"; \
		test -f "$$work/$(TITLE_ID)/SETUP.lua"; \
		test -f "$$work/$(TITLE_ID)/data/catalog.lua"; \
		test ! -e "$$work/$(TITLE_ID)/HAMOOPI.elf"; \
	test -s "$(BUILD_DIR)/libretro/cores/hamoopi_libretro.a"; \
	test -s "$(BUILD_DIR)/libretro/info/hamoopi_libretro.info"; \
	test -s "$(BUILD_DIR)/libretro/system/hamoopi/SETUP.lua"; \
	test -s "$(BUILD_DIR)/libretro/system/hamoopi/data/catalog.lua"; \
		(cd "$$work" && zip -qr hamoopi.zip $(TITLE_ID)); \
	(cd "$(BUILD_DIR)/libretro" && cmake -E tar cf "$$work/hamoopi-libretro.zip" \
		--format=zip cores info system LICENSE); \
	unzip -tq "$$work/hamoopi.zip"; \
	unzip -tq "$$work/hamoopi-libretro.zip"; \
		rm -rf "$(FOLDER)" "$(ROOT)/out/HAMOOPI"; \
		mv "$$work/$(TITLE_ID)" "$(FOLDER)"; \
	mv "$$work/hamoopi.zip" "$(PACKAGE)"; \
	mv "$$work/hamoopi-libretro.zip" "$(LIBRETRO_PACKAGE)"
