ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO := $(abspath $(ROOT)/../..)
BUILD_DIR ?= $(REPO)/build-switch
DOCKER_IMAGE ?= hamoopi-switch
CMAKE_BUILD_TYPE ?= Release
JOBS ?=

.PHONY: compile image nro

compile: image
	docker run --rm -v "$(REPO):/src" \
		-e CMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -e JOBS="$(JOBS)" "$(DOCKER_IMAGE)"

image:
	docker build -t "$(DOCKER_IMAGE)" - < "$(ROOT)/Dockerfile.switch"

nro:
	cmake -S "$(REPO)" -B "$(BUILD_DIR)" -G "Unix Makefiles" \
		-DCMAKE_BUILD_TYPE="$(CMAKE_BUILD_TYPE)" -DNINTENDO_SWITCH=ON \
		-DHAMOOPI_LIBRETRO=ON \
		-DCMAKE_TOOLCHAIN_FILE="$(ROOT)/DevkitA64Libnx.cmake" $(CMAKE_ARGS)
	cmake --build "$(BUILD_DIR)" --parallel $(JOBS)
	test -s "$(BUILD_DIR)/HAMOOPI.nro"
	cmake --install "$(BUILD_DIR)" --component HAMOOPI_Libretro --prefix "$(BUILD_DIR)/libretro"
