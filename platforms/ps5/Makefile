ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO := $(abspath $(ROOT)/../..)
BUILD_DIR ?= $(REPO)/build-ps5
DOCKER_IMAGE ?= hamoopi-ps5
CMAKE_BUILD_TYPE ?= Release
JOBS ?=
TITLE_ID := PPSA80211
FOLDER := $(ROOT)/out/$(TITLE_ID)
PACKAGE := $(ROOT)/out/HAMOOPI-ps5-$(CMAKE_BUILD_TYPE).zip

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
		-DCMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -DHAMOOPI_PS5=ON $(CMAKE_ARGS)
	cmake --build "$(BUILD_DIR)" --target HAMOOPI --parallel $(JOBS)
	test -s "$(BUILD_DIR)/HAMOOPI.elf"

package: elf
	@set -eu; \
		mkdir -p "$(ROOT)/out"; \
		work=$$(mktemp -d "$(ROOT)/out/.package.XXXXXX"); \
		trap 'rm -rf "$$work"' EXIT; \
		cmake --install "$(BUILD_DIR)" --prefix "$$work/$(TITLE_ID)" --component HAMOOPI_Runtime; \
		test -s "$$work/$(TITLE_ID)/HAMOOPI.elf"; \
		mv "$$work/$(TITLE_ID)/HAMOOPI.elf" "$$work/$(TITLE_ID)/eboot.bin"; \
		mkdir -p "$$work/$(TITLE_ID)/sce_sys"; \
		cp "$(ROOT)/sce_sys/icon0.png" "$$work/$(TITLE_ID)/sce_sys/icon0.png"; \
		cp "$(ROOT)/sce_sys/param.json" "$$work/$(TITLE_ID)/sce_sys/param.json"; \
		grep -q '"titleId": "$(TITLE_ID)"' "$$work/$(TITLE_ID)/sce_sys/param.json"; \
		test -s "$$work/$(TITLE_ID)/eboot.bin"; \
		test -s "$$work/$(TITLE_ID)/sce_sys/icon0.png"; \
		test -s "$$work/$(TITLE_ID)/sce_sys/param.json"; \
		test -f "$$work/$(TITLE_ID)/SETUP.lua"; \
		test -f "$$work/$(TITLE_ID)/data/catalog.lua"; \
		test ! -e "$$work/$(TITLE_ID)/HAMOOPI.elf"; \
		test ! -e "$$work/$(TITLE_ID)/eboot.elf"; \
		(cd "$$work" && zip -qr hamoopi.zip $(TITLE_ID)); \
		rm -rf "$(FOLDER)" "$(ROOT)/out/HAMOOPI"; \
		mv "$$work/$(TITLE_ID)" "$(FOLDER)"; \
		mv "$$work/hamoopi.zip" "$(PACKAGE)"
