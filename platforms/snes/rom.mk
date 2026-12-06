SRC := src
ROMNAME := HAMOOPI
FASTROM := 1
ROMBANKS := 64
ROMSIZE := 0B
CARTRIDGETYPE := 02
SRAMSIZE := 01

include $(PVSNESLIB_HOME)/devkitsnes/snes_rules

include $(REPO)/platforms/rom/sources.mk
CFLAGS += -Iinc -Isrc $(ROM_INCLUDES)
all: $(ROMNAME).sfc
