UID := $(shell id -u)
GID := $(shell id -g)
DOCKER_IMAGE ?= hamoopi-sgdk:2.11
ROOT := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
REPO := $(abspath $(ROOT)/../..)
PACK_DIR ?= out/packed
include $(REPO)/platforms/rom/sources.mk
UNAME_S := $(shell uname -s)
RETROARCH ?= $(shell which retroarch 2>/dev/null)
CORE := blastem

ifeq ($(UNAME_S),Darwin)
    RETROARCH := /Applications/RetroArch.app/Contents/MacOS/RetroArch
	CORE := genesis_plus_gx
    RETROARCH_CONFIG ?= $(ROOT)/retroarch-macos.cfg
    ifeq ($(notdir $(CORE)),genesis_plus_gx)
        # Genesis Plus GX libretro device ID for an MD Joypad 6 Button.
        RETROARCH_DEVICE_ARGS ?= --device 1:513 --device 2:513
    endif
endif

.PHONY: compile image rom pack clean run

pack:
	python3 "$(REPO)/tools/catalog/pack.py" genesis "$(PACK_DIR)"

compile: image
	docker run --rm --platform linux/amd64 --user $(UID):$(GID) \
		-v "$(REPO):/workdir" "$(DOCKER_IMAGE)"

image:
	docker build --platform linux/amd64 -t "$(DOCKER_IMAGE)" - < "$(ROOT)/Dockerfile.genesis"

rom:
	mkdir -p out
	@set -eu; \
	work=out/.build; \
	mkdir "$$work" || { echo "Genesis build directory is already in use: $$work" >&2; exit 1; }; \
	trap 'rm -rf "$$work"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	$(MAKE) pack PACK_DIR="$$work"; \
	cp src/*.[ch] $(ROM_SOURCES) "$$work/src/"; \
	$(MAKE) -C "$$work" -f "$(GDK)/makefile.gen" EXTRA_FLAGS='$(ROM_INCLUDES)'; \
	mv "$$work/out/rom.bin" "$$work/out/rom.out" "$$work/out/symbol.txt" out/

clean:
	rm -rf "$(ROOT)/out"

run:
	"$(RETROARCH)" $(if $(RETROARCH_CONFIG),--appendconfig="$(RETROARCH_CONFIG)") $(RETROARCH_DEVICE_ARGS) -L "$(CORE)" "$(ROOT)/out/rom.bin"
