ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO := $(abspath $(ROOT)/../..)
DOCKER_IMAGE ?= hamoopi-ngdevkit:noble
include $(REPO)/platforms/rom/sources.mk

ifeq ($(shell uname -s),Darwin)
RETROARCH ?= /Applications/RetroArch.app/Contents/MacOS/RetroArch
CORE ?= $(HOME)/Library/Application Support/RetroArch/cores/geolith_libretro.dylib
else
RETROARCH ?= retroarch
CORE ?= geolith
endif

.PHONY: compile image rom clean run

compile: image
	docker run --rm --platform linux/amd64 --user "$$(id -u):$$(id -g)" \
		-v "$(REPO):/workdir" "$(DOCKER_IMAGE)"

image:
	docker build --platform linux/amd64 -t "$(DOCKER_IMAGE)" - < "$(ROOT)/Dockerfile.neogeo"

rom:
	pkg-config --exists ngdevkit
	mkdir -p out
	@set -eu; \
		work=out/.build; \
		mkdir "$$work" || { echo "Neo Geo build directory is already in use: $$work" >&2; exit 1; }; \
		trap 'rm -rf "$$work"' EXIT; \
		trap 'exit 1' HUP INT TERM; \
		python3 "$(REPO)/tools/catalog/pack.py" neogeo "$$work"; \
		python3 tools/pack.py "$$work"; \
		python3 tools/sound.py "$$work"; \
		cp src/*.[ch] $(ROM_SOURCES) "$$work/src/"; \
		$(MAKE) -C "$$work" -f ../../rom.mk REPO="$(REPO)"; \
		mv "$$work/HAMOOPI.neo" "$$work/hamoopi.elf" out/

clean:
	rm -rf "$(ROOT)/out"

run:
	"$(RETROARCH)" -L "$(CORE)" "$(ROOT)/out/HAMOOPI.neo"
