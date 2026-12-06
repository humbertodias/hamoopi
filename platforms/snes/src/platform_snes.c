#include <snes.h>
#include "platform_snes.h"

#include <string.h>

#include "audio.h"
#include "core/combat/fight_input.h"
#include "core/combat/fight_limits.h"
#include "presentation/match_display.h"
#include "video_art.h"

enum {
    STAGE_MAP = 0x6000, TEXT_MAP = 0x6800, TEXT_GFX = 0x3000,
    OBJ_GFX = 0x4000, OBJ_PAGE = 0x1000, EFFECT_TILE = 160,
    EFFECT_GFX = OBJ_GFX + EFFECT_TILE * 16,
    SCREEN_H = 224, TEXT_COLS = 32, TEXT_ROWS = SCREEN_H / 8,
    BAR_TILE = 96, HUD_PORTRAIT_TILES = 8,
    BANNER_TILE = INTERFACE_TILES + HUD_PORTRAIT_TILES,
    DMA_BUDGET = 5120
};

typedef struct {
    SnesSprite *sprite;
    const SnesSpriteDefinition *definition;
    const SnesObjFrame *shown;
    const SnesObjFrame *next;
    const u16 *palette;
    u16 shown_frame;
} Actor;

extern const u8 interface_tiles[], effect_tiles_0[], effect_tiles_1[];
extern const u16 projectile_palette[], spark_palette[];
extern const BannerArt *const hud_portraits[];


static const u16 text_palettes[4][16] = {
    {0, 0x7fff, 0x7fff, 0x7fff, 0x7fff, 0x0421},
    {0, 0x7f24, 0x7ffa, 0x7f24, 0x7f24, 0x0421},
    {0, 0x321f, 0x4b5f, 0x321f, 0x321f, 0x0421},
    {0, 0x1b5f, 0x7bff, 0x121a, 0x0843, 0x0421},
};
static const u16 effect_palette[16] = {
    0, 0x0c63, 0x70c8, 0x7b31, 0x7fff, 0, 0x035f, 0x7fff,
};

static u16 overlay[32][TEXT_COLS];
static u8 dirty[TEXT_ROWS];
static u8 first_dirty, last_dirty;
static Actor actors[2];
static SnesSprite *shots;
static SnesSprite *sparks;
static SnesSprite *shadows;
static u16 scroll_x, shown_scroll;
static u8 object_count;
static u8 last_objects;
static u8 first_actor;
static u8 pending;
static u8 poses_pending;
static u8 objects_dirty;
static u8 debug_objects;
static const BannerArt *banner;
static u8 banner_row;
static u8 banner_pending;

void platform_snes_init(void)
{
    audio_init();
}

u16 platform_snes_pad(u8 player)
{
    return padsCurrent(player);
}

u16 platform_snes_pressed(u8 player)
{
    return padsDown(player);
}

void platform_snes_load_sram(u8 *bytes, u16 size)
{
    consoleLoadSram(bytes, size);
}

void platform_snes_save_sram(u8 *bytes, u16 size)
{
    consoleCopySram(bytes, size);
}

u16 platform_snes_combat_input(u16 buttons)
{
    /* Gather native direction bits and remap Y and B to the light attacks. */
    return ((buttons >> 8) & (FIGHT_UP | FIGHT_DOWN | FIGHT_LEFT | FIGHT_RIGHT)) |
           (buttons & (KEY_R | KEY_L | KEY_X | KEY_A)) |
           ((buttons >> 6) & (FIGHT_LIGHT_PUNCH | FIGHT_LIGHT_KICK));
}

u16 platform_snes_ticks(void)
{
    return snes_vblank_count;
}

void platform_snes_idle(void)
{
    audio_process();
    WaitForVBlank();
}

static void object(s16 x, s16 y, u16 tile, u8 attr, u8 large)
{
    static const u8 high_x[] = {1, 4, 16, 64};
    u16 offset;
    u8 high;
    s16 size = large ? 32 : 16;

    if (x <= -size || x >= SCREEN_W || y <= -size || y >= SCREEN_H || object_count >= 128) {
        return;
    }
    offset = object_count * 4;
    oamMemory[offset] = (u8)x;
    oamMemory[offset + 1] = (u8)y;
    oamMemory[offset + 2] = (u8)tile;
    oamMemory[offset + 3] = (u8)((tile >> 8) | attr);
    if (x < 0 || large) {
        high = high_x[object_count & 3];
        oamMemory[512 + (object_count >> 2)] |= (large ? high << 1 : 0) | (x < 0 ? high : 0);
    }
    object_count++;
}

u16 oam_draw_actor(s16 x, s16 y, u16 attributes, const u8 *pieces, u16 piece_count, u16 count);

static void draw_actor(Actor *actor, u8 page)
{
    const SnesObjFrame *frame = actor->shown;
    const SnesSprite *sprite = actor->sprite;
    u16 attributes;

    if (!frame || !sprite || !sprite->visible) {
        return;
    }
    attributes = 0x2000 | ((u16)page << 8) | ((u16)page << 9) | ((u16)sprite->flipped << 14);
    object_count = oam_draw_actor(sprite->x, sprite->y, attributes, frame->pieces, frame->count, object_count);
}

static void draw_effects(void)
{
    u8 i;
    u16 tile;
    u8 attr;

    for (i = 0; i < 2; i++) {
        if (shots && shots[i].visible) {
            tile = projectile_obj_tiles[shots[i].frame % (sizeof projectile_obj_tiles / sizeof tile)];
            attr = 0x3c | (shots[i].flipped << 6);
            object(shots[i].x + 16, shots[i].y + 8, tile + (shots[i].flipped ? 2 : 0), attr, 0);
            object(shots[i].x + 32, shots[i].y + 8, tile + (shots[i].flipped ? 0 : 2), attr, 0);
        }
        if (sparks && sparks[i].visible) {
            object(sparks[i].x - 8, sparks[i].y - 8, spark_obj_tiles[sparks[i].frame], 0x3e, 0);
        }
    }
}

static void draw_shadows(void)
{
    const SnesSprite *shadow;

    if (!shadows) {
        return;
    }
    for (shadow = shadows; shadow != shadows + 2; shadow++) {
        if (shadow->visible) {
            u16 tile = shadow_obj_tiles[shadow->frame];
            object(shadow->x, shadow->y, tile, 0x14, 0);
            object(shadow->x + 16, shadow->y, tile + 2, 0x14, 0);
        }
    }
}

void video_box(s16 x1, s16 y1, s16 x2, s16 y2, u8 color)
{
    s16 x, y;
    u8 attr = 0x30 | (color << 1);

    if (!object_count) {
        memset(&oamMemory[512], 0, 32);
    }
    for (x = x1; x <= x2; x += 16) {
        object(x, y1, OBJ_BOX_HORIZONTAL, attr, 0);
        object(x, y2, OBJ_BOX_HORIZONTAL, attr, 0);
    }
    for (y = y1; y <= y2; y += 16) {
        object(x1, y, OBJ_BOX_VERTICAL, attr, 0);
        object(x2, y, OBJ_BOX_VERTICAL, attr, 0);
    }
}

void video_bodies(SnesSprite *left, SnesSprite *right)
{
    actors[0].sprite = left;
    actors[1].sprite = right;
    video_sprites_changed(1);
}

void video_sprites_changed(u8 pose_changed)
{
    objects_dirty = 1;
    poses_pending |= pose_changed;
}

void video_effects(SnesSprite *projectiles, SnesSprite *hits, SnesSprite *ground)
{
    shots = projectiles;
    sparks = hits;
    shadows = ground;
    video_sprites_changed(0);
}

static void cell(u8 x, u8 y, u16 value)
{
    if (overlay[y][x] != value) {
        overlay[y][x] = value;
        dirty[y] = 1;
        if (y < first_dirty) first_dirty = y;
        if (y > last_dirty) last_dirty = y;
    }
}

void video_text(u8 x, u8 y, const char *text, u8 color)
{
    u16 attr = 0x2000 | ((u16)color << 10);

    while (*text && x < TEXT_COLS) {
        cell(x++, y, attr | (*text++ - 31));
    }
}

void video_center(u8 y, const char *text, u8 color)
{
    u8 width = strlen(text);

    video_text(width < TEXT_COLS ? (TEXT_COLS - width) / 2 : 0, y, text, color);
}

void video_clear_row(u8 y)
{
    u8 x;

    for (x = 0; x < TEXT_COLS; x++) {
        cell(x, y, 0);
    }
}

void video_icon(u8 x, u8 y, u16 tile, u8 palette, u8 flipped)
{
    cell(x, y, tile ? 0x2000 | ((u16)palette << 10) | ((u16)flipped << 14) | tile : 0);
}

void video_hud_portraits(u8 left, u8 right)
{
    u8 slots[2], player, col, row;
    u16 tile;
    const BannerArt *art;
    slots[0] = left;
    slots[1] = right;
    /* Called with the screen blank, before the match starts. */
    for (player = 0; player < 2; player++) {
        art = hud_portraits[slots[player]];
        tile = INTERFACE_TILES + player * 4;
        dmaCopyVram((u8 *)art->tiles, TEXT_GFX + tile * 16, 128);
        dmaCopyCGram((u8 *)art->palette, (6 + player) * 16, 32);
        for (row = 0; row < 2; row++) {
            for (col = 0; col < 2; col++) {
                video_icon(player ? 30 + col : col, row,
                           tile + row * 2 + (col ^ player), 6 + player, player);
            }
        }
    }
}

void video_banner(const BannerArt *art, u8 row)
{
    u8 x, y, left;
    u16 tile;

    if (banner == art && banner_row == row) {
        return;
    }
    if (banner) {
        left = (TEXT_COLS - banner->width) / 2;
        for (y = 0; y < banner->height; y++) {
            for (x = 0; x < banner->width; x++) {
                cell(left + x, banner_row + y, 0);
            }
        }
    }
    banner = art;
    banner_row = row;
    banner_pending = art != 0;
    if (art) {
        left = (TEXT_COLS - art->width) / 2;
        tile = 0x2000 | (5 << 10) | BANNER_TILE;
        for (y = 0; y < art->height; y++) {
            for (x = 0; x < art->width; x++) {
                cell(left + x, row + y, tile++);
            }
        }
    }
}

void video_meter(u8 x, u8 y, s16 value, s16 trail, u8 fill, u8 count, u8 reverse)
{
    static const u8 bar_offsets[] = {0, 9, 17, 24, 30, 35, 39, 42, 44};
    s16 maximum = fill == METER_SPECIAL ? MAX_SPECIAL : MAX_ENERGY;
    s16 width = match_display_meter_width(value, count * 8, maximum);
    s16 red = match_display_meter_width(trail, count * 8, maximum);
    u16 attr = 0x2000 | ((u16)fill << 10) | (reverse ? 0x4000 : 0);
    s16 whole;
    s16 lag;
    u8 i;

    for (i = 0; i < count; i++) {
        whole = width > 8 ? 8 : width > 0 ? width : 0;
        lag = red > 8 ? 8 : red > whole ? red : whole;
        cell(x + (reverse ? count - i - 1 : i), y,
             attr | (BAR_TILE + bar_offsets[whole] + lag - whole));
        width -= 8;
        red -= 8;
    }
}

void video_scene(const Background *background, u16 scroll)
{
    u8 i;
    static const u16 box_color[] = {0x27ff, 0x03ff, 0x7e40};

    setScreenOff();
    setMode(BG_MODE1, 0);
    bgSetDisable(2);
    bgSetGfxPtr(0, 0);
    bgSetGfxPtr(1, TEXT_GFX);
    bgSetMapPtr(0, STAGE_MAP, background->wide ? SC_64x32 : SC_32x32);
    bgSetMapPtr(1, TEXT_MAP, SC_32x32);
    bgSetScroll(0, scroll, 0);
    bgSetScroll(1, 0, 0);
    scroll_x = shown_scroll = scroll;

    dmaCopyVram((u8 *)background->tiles, 0, background->bytes);
    dmaCopyVram((u8 *)background->map, STAGE_MAP, background->wide ? 4096 : 2048);
    dmaCopyCGram((u8 *)background->palette, 0, 32);
    dmaCopyVram((u8 *)interface_tiles, TEXT_GFX, INTERFACE_TILES * 32);
    dmaCopyCGram((u8 *)text_palettes, 16, sizeof(text_palettes));

    dmaCopyVram((u8 *)effect_tiles_0, EFFECT_GFX, 3072);
    dmaCopyVram((u8 *)effect_tiles_1, EFFECT_GFX + OBJ_PAGE, 3072);
    dmaCopyCGram((u8 *)effect_palette, 160, sizeof(effect_palette));
    dmaCopyCGram((u8 *)projectile_palette, 128 + 6 * 16, 32);
    dmaCopyCGram((u8 *)spark_palette, 128 + 7 * 16, 32);
    for (i = 0; i < 3; i++) {
        dmaCopyCGram((u8 *)&box_color[i], 128 + (3 + i) * 16 + 7, 2);
    }
    oamInit();
    memset(&oamMemory[512], 0, 32);
    REG_OBSEL = OBJ_SIZE16_L32 | (OBJ_GFX >> 13);
    last_objects = 0;
    object_count = 0;
    first_actor = 0;
    pending = 0;
    poses_pending = 0;
    debug_objects = 0;
    banner = 0;
    banner_row = 0;
    banner_pending = 0;
    memset(actors, 0, sizeof(actors));
    memset(overlay, 0, sizeof(overlay));
    memset(dirty, 0, sizeof(dirty));
    first_dirty = TEXT_ROWS;
    last_dirty = 0;
    dmaCopyVram((u8 *)overlay, TEXT_MAP, sizeof(overlay));
    video_effects(0, 0, 0);
}

void video_show(void)
{
    video_present();
    while (video_pending()) {
        video_present();
    }
    setScreenOn();
}

void video_scroll(u16 scroll)
{
    scroll_x = scroll;
}

u8 video_pending(void)
{
    return pending;
}

void video_present(void)
{
    u16 budget = DMA_BUDGET;
    u16 banner_bytes = 0;
    u16 cost;
    u8 i, page;
    u8 rebuild = objects_dirty || object_count || debug_objects;
    u8 upload = 0;
    Actor *actor;
    const SnesSprite *sprite;
    const SnesObjFrame *frame;
    const SnesSpriteDefinition *definition;

    if (!rebuild && !poses_pending && !banner_pending && first_dirty == TEXT_ROWS && scroll_x == shown_scroll) {
        pending = 0;
        WaitForVBlank();
        audio_process();
        return;
    }

    /* Prepare OAM before NMI. Its tiles are replaced in the same VBlank.
       Alternate which fighter can use the full DMA budget. */
    pending = 0;
    if (banner_pending) {
        banner_bytes = (u16)banner->width * banner->height * 32;
        /* Send the new artwork and its tile map together. */
        budget -= banner_bytes + 32 + TEXT_ROWS * 64;
    }
    if (poses_pending) {
        poses_pending = 0;
        for (i = 0; i < 2; i++) {
            page = first_actor ^ i;
            actor = page ? &actors[1] : &actors[0];
            sprite = actor->sprite;
            if (!sprite || !sprite->visible) {
                continue;
            }
            definition = sprite->definition;
            if (definition == actor->definition && sprite->frame == actor->shown_frame) {
                continue;
            }
            frame = &definition->frames[sprite->frame];
            if (frame->bytes <= budget) {
                actor->definition = definition;
                actor->shown_frame = sprite->frame;
                actor->shown = frame;
                actor->next = frame;
                upload = 1;
                cost = frame->bytes + (definition->palette != actor->palette ? 32 : 0);
                budget = cost < budget ? budget - cost : 0;
                rebuild = 1;
            } else {
                pending = poses_pending = 1;
            }
        }
        first_actor ^= 1;
    }
    objects_dirty = 0;

    if (rebuild) {
        debug_objects = object_count;
        if (!object_count) {
            memset(&oamMemory[512], 0, 32);
        }
        draw_effects();
        draw_actor(&actors[0], 0);
        draw_actor(&actors[1], 1);
        draw_shadows();
        for (i = object_count; i < last_objects; i++) {
            oamMemory[i * 4 + 1] = 240;
        }
        last_objects = object_count;
        object_count = 0;
    }
    WaitForVBlank();

    if (banner_pending) {
        dmaCopyVram((u8 *)banner->tiles, TEXT_GFX + BANNER_TILE * 16, banner_bytes);
        dmaCopyCGram((u8 *)banner->palette, 5 * 16, 32);
        budget += TEXT_ROWS * 64;
        banner_pending = 0;
    }
    if (scroll_x != shown_scroll) {
        bgSetScroll(0, scroll_x, 0);
        shown_scroll = scroll_x;
    }
    /* Flush text and banner clears before the larger pose uploads. */
    if (budget < 128) {
        budget = 128;
    }
    for (i = first_dirty; i <= last_dirty; i++) {
        if (dirty[i]) {
            if (budget >= 64) {
                dmaCopyVram((u8 *)overlay[i], TEXT_MAP + i * TEXT_COLS, 64);
                dirty[i] = 0;
                budget -= 64;
            } else {
                pending = 1;
                break;
            }
        }
    }
    first_dirty = i <= last_dirty ? i : TEXT_ROWS;
    if (first_dirty == TEXT_ROWS) last_dirty = 0;
    if (upload) {
        for (actor = actors, page = 0; page < 2; actor++, page++) {
            if (actor->next && actor->next->bytes) {
                dmaCopyVram((u8 *)actor->next->tiles, OBJ_GFX + page * OBJ_PAGE, actor->next->bytes);
                if (actor->palette != actor->definition->palette) {
                    actor->palette = actor->definition->palette;
                    dmaCopyCGram((u8 *)actor->palette, 128 + page * 16, 32);
                }
            }
            actor->next = 0;
        }
    }
    audio_process();
}
