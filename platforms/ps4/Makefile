ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO := $(abspath $(ROOT)/../..)
BUILD_DIR ?= $(REPO)/build-ps4
DOCKER_IMAGE ?= hamoopi-ps4
CMAKE_BUILD_TYPE ?= Release
JOBS ?=
PACKAGE := $(ROOT)/out/HAMOOPI.pkg
ZIP := $(ROOT)/out/HAMOOPI-ps4-$(CMAKE_BUILD_TYPE).zip

.PHONY: compile image elf package

compile: image
	docker run --platform linux/amd64 --rm --user "$$(id -u):$$(id -g)" \
		-e HOME=/tmp \
		-e DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 \
		-e CMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -e JOBS="$(JOBS)" \
		-v "$(REPO):/src" -w /src "$(DOCKER_IMAGE)"

image:
	docker build --platform linux/amd64 -t "$(DOCKER_IMAGE)" - < "$(ROOT)/Dockerfile.ps4"

elf:
	@test -n "$(OO_PS4_TOOLCHAIN)" && test -f "$(OO_PS4_TOOLCHAIN)/link.x" || \
		{ echo "Set OO_PS4_TOOLCHAIN to the OpenOrbis toolchain" >&2; exit 1; }
	cmake -S "$(REPO)" -B "$(BUILD_DIR)" -G "Unix Makefiles" \
		-DCMAKE_TOOLCHAIN_FILE="$(REPO)/platforms/ps4/ps4dev.cmake" \
		-DCMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -DHAMOOPI_PS4=ON -DHAMOOPI_LIBRETRO=ON \
		-ULINKER_SUPPORTS_VERSION_SCRIPT -UHAVE_WL_VERSION_SCRIPT \
		-ULINKER_SUPPORTS_WL_NO_UNDEFINED $(CMAKE_ARGS)
	cmake --build "$(BUILD_DIR)" --target HAMOOPI hamoopi_libretro --parallel $(JOBS)
	cmake --install "$(BUILD_DIR)" --component HAMOOPI_Libretro --prefix "$(BUILD_DIR)/libretro"
		test -s "$(BUILD_DIR)/HAMOOPI.elf"; \
		python3 "$(ROOT)/patch-libc-init.py" "$(BUILD_DIR)/HAMOOPI.elf"

package: elf
	@set -eu; \
		. "$(ROOT)/pkg.env"; \
		test -n "$$OO_PS4_TOOLCHAIN"; \
		oo_bin=""; \
		for cand in "$$OO_PS4_TOOLCHAIN/bin/linux" "$$OO_PS4_TOOLCHAIN/bin"; do \
			if [ -d "$$cand" ]; then oo_bin="$$cand"; break; fi; \
		done; \
		test -n "$$oo_bin"; \
		create_fself=""; \
		for cand in "$$oo_bin/create-fself" create-fself; do \
			if [ -x "$$cand" ] || command -v "$$cand" >/dev/null 2>&1; then create_fself="$$cand"; break; fi; \
		done; \
		pkgtool=""; \
		for cand in "$$oo_bin/PkgTool.Core" PkgTool.Core; do \
			if [ -x "$$cand" ] || command -v "$$cand" >/dev/null 2>&1; then pkgtool="$$cand"; break; fi; \
		done; \
		test -n "$$create_fself"; \
		test -n "$$pkgtool"; \
		mkdir -p "$(ROOT)/out"; \
		work=$$(mktemp -d "$(ROOT)/out/.package.XXXXXX"); \
		trap 'rm -rf "$$work"' EXIT; \
		mkdir -p "$$work/sce_sys/about" "$$work/sce_module"; \
		cp "$(BUILD_DIR)/HAMOOPI.elf" "$$work/HAMOOPI.elf"; \
		"$$create_fself" -in="$$work/HAMOOPI.elf" -out="$$work/HAMOOPI.oelf" --eboot "$$work/eboot.bin" --paid 0x3800000000000011; \
		test -s "$$work/eboot.bin"; \
		cp -aL "$(REPO)/data" "$$work/data"; \
		font="$$work/data/system/font_30.ttf"; \
		test -f "$$font"; \
		test ! -L "$$font"; \
		test $$(wc -c < "$$font") -gt 100000; \
		cp "$(REPO)/SETUP.lua" "$(REPO)/README.md" "$(REPO)/LICENSE" "$$work/"; \
		cp "$(REPO)/platforms/ps5/sce_sys/icon0.png" "$$work/sce_sys/icon0.png"; \
		for sample in "$$OO_PS4_TOOLCHAIN/samples/hello_world" "$$OO_PS4_TOOLCHAIN/samples/input"; do \
			if [ -d "$$sample/sce_module" ]; then cp -a "$$sample/sce_module/." "$$work/sce_module/"; fi; \
			if [ -f "$$sample/sce_sys/about/right.sprx" ]; then cp "$$sample/sce_sys/about/right.sprx" "$$work/sce_sys/about/right.sprx"; fi; \
		done; \
		for required_prx in libc.prx libSceFios2.prx; do \
			test -s "$$work/sce_module/$$required_prx"; \
		done; \
		"$$pkgtool" sfo_new "$$work/sce_sys/param.sfo"; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" APP_TYPE --type Integer --maxsize 4 --value 1; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" APP_VER --type Utf8 --maxsize 8 --value "$$VERSION"; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" ATTRIBUTE --type Integer --maxsize 4 --value 0; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" CATEGORY --type Utf8 --maxsize 4 --value gd; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" CONTENT_ID --type Utf8 --maxsize 48 --value "$$CONTENT_ID"; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" SYSTEM_VER --type Integer --maxsize 4 --value 0; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" TITLE --type Utf8 --maxsize 128 --value "$$TITLE"; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" TITLE_ID --type Utf8 --maxsize 12 --value "$$TITLE_ID"; \
		"$$pkgtool" sfo_setentry "$$work/sce_sys/param.sfo" VERSION --type Utf8 --maxsize 8 --value "$$VERSION"; \
		python3 "$(ROOT)/write-gp4.py" "$$work" "$$CONTENT_ID" "$$work/pkg.gp4"; \
		( cd "$$work" && "$$pkgtool" pkg_build pkg.gp4 . ); \
		pkg_out=""; \
		for cand in "$$work/$$CONTENT_ID.pkg" "$$work"/*.pkg; do \
			if [ -f "$$cand" ]; then pkg_out="$$cand"; break; fi; \
		done; \
		test -n "$$pkg_out"; \
		test -s "$$pkg_out"; \
		magic=$$(od -An -tx1 -N4 "$$pkg_out" | tr -d ' \n'); \
		test "$$magic" = "7f434e54"; \
		rm -f "$(PACKAGE)" "$(ZIP)"; \
		cp "$$pkg_out" "$(PACKAGE)"; \
		( cd "$(ROOT)/out" && zip -q -j "$$(basename "$(ZIP)")" "$$(basename "$(PACKAGE)")" ); \
		test -s "$(PACKAGE)"; \
		test -s "$(ZIP)"
