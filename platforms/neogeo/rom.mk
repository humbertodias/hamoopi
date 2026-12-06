include $(REPO)/platforms/rom/sources.mk

NG_CONFIG := pkg-config
NG_CFLAGS := $(shell $(NG_CONFIG) --cflags ngdevkit)
NG_LIBS := $(shell $(NG_CONFIG) --libs ngdevkit)
NG_Z80_INC := $(shell $(NG_CONFIG) --variable=z80includedir ngdevkit)
NG_Z80_LIB := $(shell $(NG_CONFIG) --variable=z80libdir ngdevkit)
OBJECTS := $(patsubst %.c,%.o,$(wildcard src/*.c))

.PHONY: all
all: HAMOOPI.neo

src/%.o: src/%.c
	m68k-neogeo-elf-gcc $(NG_CFLAGS) $(ROM_INCLUDES) -Iinc -Isrc -std=c99 -g -O2 -Wall -Wextra -c $< -o $@

hamoopi.elf: $(OBJECTS)
	m68k-neogeo-elf-gcc -o $@ $^ $(NG_LIBS) -Wl,--defsym,rom_eye_catcher_mode=2

hamoopi-p1.p1: hamoopi.elf
	m68k-neogeo-elf-objcopy -O binary -S -R .text2 --gap-fill 0xff --pad-to 1048576 $< program.bin
	dd if=program.bin of=$@ conv=swab status=none

hamoopi-s1.s1: font.gif
	tiletool.py --fix -c $< -o $@
	truncate -s 131072 $@

hamoopi-c1.c1 hamoopi-c2.c2 &: sprites.gif
	tiletool.py --sprite -c $< -o hamoopi-c1.c1 hamoopi-c2.c2

sound.rel: sound.s
	z80-neogeo-ihx-sdasz80 -g -l -p -u -I$(NG_Z80_INC)/nullsound -o $@ $<

sound.ihx: sound.rel
	z80-neogeo-ihx-sdldz80 -b DATA=0xf800 -m -w -i $@ $(NG_Z80_LIB)/nullsound.lib $<

hamoopi-m1.m1: sound.ihx
	z80-neogeo-ihx-sdobjcopy -I ihex -O binary $< $@ --pad-to 131072

HAMOOPI.neo: hamoopi-p1.p1 hamoopi-s1.s1 hamoopi-c1.c1 hamoopi-c2.c2 hamoopi-m1.m1 hamoopi-v1.v1
	romtool.py -b cartridge -f neo -p hamoopi-p1.p1 -s hamoopi-s1.s1 \
		-c hamoopi-c1.c1 hamoopi-c2.c2 -m hamoopi-m1.m1 -v hamoopi-v1.v1 \
		-n hamoopi -l HAMOOPI -x neo.ngh=539 -o $@
