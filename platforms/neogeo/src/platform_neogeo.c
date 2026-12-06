#include <ngdevkit/neogeo.h>
#include <ngdevkit/ng-fix.h>
#include <string.h>

#include "core/combat/fight_input.h"
#include "core/combat/selection.h"
#include "neo_art.h"
#include "platform_neogeo.h"

enum { MAX_SPRITE = 380 };

static volatile FightU16 frame_count;
static FightU16 next_sprite, last_sprite;
static const FightU16 *loaded_stage_colors;

void rom_callback_VBlank(void)
{
    frame_count++;
}

void neo_wait_frame(void)
{
    FightU16 before = frame_count;
    while (frame_count == before) {
    }
}

FightU16 neo_video_frames(void)
{
    return frame_count;
}

FightU16 neo_pad(FightU8 player)
{
    FightU8 start = player ? CNT_START2 : CNT_START1;
    FightU8 select = player ? CNT_SELECT2 : CNT_SELECT1;
    return (player ? bios_p2current : bios_p1current) |
           ((bios_statcurnt & start) ? NEO_START : 0) |
           ((bios_statcurnt & select) ? NEO_SELECT : 0);
}

FightU16 neo_combat_input(FightU16 pad)
{
    FightU16 input = 0;
    if (pad & CNT_UP) input |= FIGHT_UP;
    if (pad & CNT_DOWN) input |= FIGHT_DOWN;
    if (pad & CNT_LEFT) input |= FIGHT_LEFT;
    if (pad & CNT_RIGHT) input |= FIGHT_RIGHT;
    if ((pad & (CNT_A | CNT_B)) == (CNT_A | CNT_B)) {
        input |= FIGHT_HEAVY_PUNCH;
    } else if (pad & CNT_A) {
        input |= FIGHT_LIGHT_PUNCH;
    } else if (pad & CNT_B) {
        input |= FIGHT_MEDIUM_PUNCH;
    }
    if ((pad & (CNT_C | CNT_D)) == (CNT_C | CNT_D)) {
        input |= FIGHT_HEAVY_KICK;
    } else if (pad & CNT_C) {
        input |= FIGHT_LIGHT_KICK;
    } else if (pad & CNT_D) {
        input |= FIGHT_MEDIUM_KICK;
    }
    return input;
}

FightU8 neo_selection_input(FightU16 pad)
{
    return ((pad & CNT_LEFT) ? SELECT_LEFT : 0) |
           ((pad & CNT_RIGHT) ? SELECT_RIGHT : 0) |
           ((pad & (NEO_START | CNT_A)) ? SELECT_CONFIRM : 0) |
           ((pad & (NEO_SELECT | CNT_B)) ? SELECT_CANCEL : 0);
}

void neo_video_init(void)
{
    *REG_CRTFIX = 0;
    *REG_PALBANK0 = 0;
    MMAP_PALBANK1[4095] = 0;
    MMAP_PALBANK1[1] = 0x7fff;
    MMAP_PALBANK1[2] = 0x0000;
    for (unsigned i = 0; i < NEO_PALETTE_COUNT * 16; i++) {
        MMAP_PALBANK1[16 * 16 + i] = neo_palettes[i];
    }
    loaded_stage_colors = 0;
    *REG_VRAMMOD = 1;
    *REG_VRAMADDR = ADDR_SCB3;
    for (unsigned i = 0; i < MAX_SPRITE; i++) {
        *REG_VRAMRW = 0;
    }
    last_sprite = 1;
    neo_clear_text();
}

/* Reserve the earlier sprite numbers for the stage. */
void neo_video_begin(FightU16 first)
{
    next_sprite = first;
}

void neo_video_end(void)
{
    if (last_sprite > next_sprite) {
        *REG_VRAMMOD = 1;
        *REG_VRAMADDR = ADDR_SCB3 + next_sprite;
        for (FightU16 i = next_sprite; i < last_sprite; i++) {
            *REG_VRAMRW = 0;
        }
    }
    last_sprite = next_sprite;
}

void neo_scroll_stage(const NeoImage *image, int camera)
{
    *REG_VRAMMOD = 1;
    *REG_VRAMADDR = ADDR_SCB4 + 1;
    for (unsigned column = 0; column < image->columns; column++) {
        *REG_VRAMRW = (((column * 16 - camera) & 511) << 7);
    }
}

void neo_draw(const NeoImage *image, FightU16 frame, int x, int y, int flip)
{
    unsigned frame_start = frame * image->columns * image->rows;
    const FightU16 *tiles = image->tiles + frame_start;
    const FightU8 *palettes = image->tile_palettes;
    FightU16 flip_bit = !!flip;
    FightU16 attr = (image->palette << 8) | flip_bit;
    if (image->stage_colors && image->stage_colors != loaded_stage_colors) {
        const unsigned start = (16 + NEO_PALETTE_COUNT) * 16;
        for (unsigned i = 0; i < image->stage_palette_count * 16u; i++) {
            MMAP_PALBANK1[start + i] = image->stage_colors[i];
        }
        loaded_stage_colors = image->stage_colors;
    }
    if (flip) {
        x -= image->columns * 16 - image->width;
    }
    for (unsigned column = 0; column < image->columns && next_sprite < MAX_SPRITE; column++, x += 16) {
        unsigned source = flip ? image->columns - column - 1 : column;
        unsigned offset = source * image->rows;
        const FightU16 *strip = tiles + offset;
        const FightU8 *colors = palettes ? palettes + frame_start + offset : 0;
        FightU16 sprite = next_sprite++;
        *REG_VRAMMOD = 1;
        *REG_VRAMADDR = sprite * 64;
        for (unsigned row = 0; row < image->rows; row++) {
            *REG_VRAMRW = strip[row];
            *REG_VRAMRW = colors ? (colors[row] << 8) | flip_bit : attr;
        }
        *REG_VRAMMOD = 0x200;
        *REG_VRAMADDR = ADDR_SCB2 + sprite;
        *REG_VRAMRW = 0x0fff;
        *REG_VRAMRW = (((496 - y) & 511) << 7) | image->rows;
        *REG_VRAMRW = ((x & 511) << 7);
    }
}

void neo_text(FightU8 x, FightU8 y, const char *text)
{
    neo_text_palette(x, y, 0, text);
}

void neo_text_palette(FightU8 x, FightU8 y, FightU8 palette, const char *text)
{
    ng_text(x, y, palette, text);
}

void neo_fix_palette(FightU8 slot, const FightU16 colors[16])
{
    for (unsigned i = 0; i < 16; i++) {
        MMAP_PALBANK1[slot * 16 + i] = colors[i];
    }
}

void neo_fix_tile(FightU8 x, FightU8 y, FightU8 palette, FightU16 tile)
{
    *REG_VRAMADDR = ADDR_FIXMAP + x * 32 + y;
    *REG_VRAMRW = (palette << 12) | tile;
}

void neo_center(FightU8 y, const char *text)
{
    unsigned width = strlen(text);
    neo_text(width < 40 ? (40 - width) / 2 : 0, y, text);
}

void neo_clear_text(void)
{
    ng_cls();
}
