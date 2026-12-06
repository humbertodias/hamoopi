#ifndef HAMOOPI_PLATFORM_NEOGEO_H
#define HAMOOPI_PLATFORM_NEOGEO_H

#include "presentation/combat_pose.h"

enum { NEO_SCREEN_WIDTH = 320, NEO_START = 0x100, NEO_SELECT = 0x200 };

typedef struct {
    const FightU16 *tiles;
    const FightU8 *tile_palettes;
    const FightU16 *stage_colors;
    FightU16 width;
    FightU8 columns, rows, palette, stage_palette_count;
} NeoImage;

typedef struct {
    const NeoImage *body;
    const NeoImage *shadow;
    CombatPoseAnchor anchor;
} NeoFighterVisual;

void neo_wait_frame(void);
FightU16 neo_video_frames(void);
FightU16 neo_pad(FightU8 player);
FightU16 neo_combat_input(FightU16 pad);
FightU8 neo_selection_input(FightU16 pad);
void neo_video_init(void);
void neo_video_begin(FightU16 first);
void neo_video_end(void);
void neo_scroll_stage(const NeoImage *image, int camera);
void neo_draw(const NeoImage *image, FightU16 frame, int x, int y, int flip);
void neo_text(FightU8 x, FightU8 y, const char *text);
void neo_text_palette(FightU8 x, FightU8 y, FightU8 palette, const char *text);
void neo_fix_palette(FightU8 slot, const FightU16 colors[16]);
void neo_fix_tile(FightU8 x, FightU8 y, FightU8 palette, FightU16 tile);
void neo_center(FightU8 y, const char *text);
void neo_clear_text(void);

#endif
