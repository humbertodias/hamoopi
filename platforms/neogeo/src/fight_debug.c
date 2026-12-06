#include <ngdevkit/neogeo.h>
#include <stdio.h>

#include "fight_debug.h"
#include "core/combat/match.h"
#include "neo_art.h"
#include "neo_hud_art.h"
#include "platform_neogeo.h"

enum {
    DEBUG_OFF, DEBUG_STATUS, DEBUG_BOXES, DEBUG_INPUTS, DEBUG_FRAMES, DEBUG_PAGES,
    DEBUG_CHORD = NEO_START | CNT_DOWN,
    DEBUG_TOP = 8,
    DEBUG_WIDTH = 38,
    CORNER_SIZE = 4,
};

static unsigned page, chord_held, next_line;
static FightU16 sample_start, samples, fps;
static const char blank[] = "                                      ";

void neo_debug_begin(void)
{
    page = DEBUG_OFF;
    chord_held = 0;
    next_line = 0;
}

void neo_debug_input(FightU16 *a, FightU16 *b)
{
    int first = (*a & DEBUG_CHORD) == DEBUG_CHORD;
    int second = (*b & DEBUG_CHORD) == DEBUG_CHORD;
    if ((first || second) && !chord_held) {
        if (page == DEBUG_OFF) {
            sample_start = neo_video_frames();
            samples = fps = 0;
        }
        page = (page + 1) % DEBUG_PAGES;
        next_line = 0;
        for (unsigned row = 0; row < 3; row++) {
            neo_text(1, DEBUG_TOP + row, blank);
        }
    }
    chord_held = first || second;
    if (first) {
        *a &= ~DEBUG_CHORD;
    }
    if (second) {
        *b &= ~DEBUG_CHORD;
    }
}

static void draw_box(ChBox box, unsigned kind, int camera)
{
    chbox_order_x(&box, 0);
    box.x1 -= camera;
    box.x2 -= camera;
    if (box.x2 < 8 || box.x1 > 311 || box.y2 < 0 || box.y1 > 223) {
        return;
    }
    if (box.x1 < 8) box.x1 = 8;
    if (box.x2 > 311) box.x2 = 311;
    if (box.y1 < 0) box.y1 = 0;
    if (box.y2 > 223) box.y2 = 223;
    if (box.x2 - box.x1 < CORNER_SIZE || box.y2 - box.y1 < CORNER_SIZE) {
        return;
    }
    for (unsigned corner = 0; corner < 4; corner++) {
        neo_draw(&debug_corner, kind * 4 + corner,
                 corner & 1 ? box.x2 - CORNER_SIZE + 1 : box.x1,
                 corner & 2 ? box.y2 - CORNER_SIZE + 1 : box.y1, 0);
    }
}

void neo_debug_boxes(const MatchState *match, int camera)
{
    if (page != DEBUG_BOXES) {
        return;
    }
    for (FightU8 player = 0; player < 2; player++) {
        for (FightBoxKind kind = FIGHT_BOX_HURT; kind < FIGHT_BOX_COUNT; kind++) {
            ChBox box;
            if (match_read_box(match, player, kind, &box)) {
                draw_box(box, kind, camera);
            }
        }
    }
}

static void input_line(char *line, const MatchState *match, unsigned player)
{
    static const char buttons[] = "-ABCXYZ";
    line[0] = 'P';
    line[1] = '1' + player;
    line += 2;
    for (unsigned slot = 1; slot <= 8; slot++) {
        FightInputRead input;
        match_read_input(match, player, slot, &input);
        *line++ = ' ';
        *line++ = input.direction ? '0' + input.direction : '-';
        *line++ = buttons[input.button];
    }
    *line = '\0';
}

void neo_debug_panel(const MatchState *match, const FighterRead fighters[2], int camera)
{
    static const char *const titles[] = {
        0, 0, "BLUE HURT  RED HIT  GOLD PROJECTILE",
        "INPUT HISTORY  NEWEST FIRST", "FRAME DATA  START / ACTIVE / RECOVER",
    };
    char text[80];
    unsigned row = next_line;
    if (page == DEBUG_OFF) {
        return;
    }
    FightU16 now = neo_video_frames();
    FightU16 elapsed = now - sample_start;
    if (elapsed) {
        samples++;
    }
    if (elapsed >= 30) {
        fps = (samples * 60u + elapsed / 2) / elapsed;
        samples = 0;
        sample_start = now;
    }
    next_line = (next_line + 1) % 3;
    if (row == 0) {
        if (page == DEBUG_STATUS) {
            sprintf(text, "DEBUG FPS:%u  ROUND:%u  PHASE:%u CAM:%d", (unsigned)fps,
                    (unsigned)match->round, (unsigned)match->phase, camera);
        } else {
            sprintf(text, "%s", titles[page]);
        }
    } else {
        unsigned player = row - 1;
        const FighterRead *fighter = &fighters[player];
        switch (page) {
        case DEBUG_STATUS:
            sprintf(text, "P%u S%u F%u X%d Y%d HP%d SP%d", row, (unsigned)fighter->state,
                    (unsigned)fighter->frame + 1, fighter->x, fighter->y, fighter->energy, fighter->special);
            break;
        case DEBUG_BOXES:
            sprintf(text, "P%u FACING %s  HITSTOP %u", row, fighter->flipped ? "LEFT" : "RIGHT",
                    (unsigned)fighter->hitstop);
            break;
        case DEBUG_INPUTS:
            input_line(text, match, player);
            break;
        case DEBUG_FRAMES: {
            FightFrameData data;
            match_read_frame_data(match, player, &data);
            if (data.active) {
                sprintf(text, "P%u S%u F%u  %u / %u / %u", row, (unsigned)fighter->state,
                        (unsigned)fighter->frame + 1, (unsigned)data.startup, (unsigned)data.active,
                        (unsigned)data.recovery);
            } else {
                sprintf(text, "P%u S%u F%u  -- / -- / --", row, (unsigned)fighter->state,
                        (unsigned)fighter->frame + 1);
            }
            break;
        }
        default:
            return;
        }
    }
    const char *next = text;
    for (unsigned x = 0; x < DEBUG_WIDTH; x++) {
        unsigned char glyph = *next ? *next++ : ' ';
        neo_fix_tile(1 + x, DEBUG_TOP + row, NEO_HUD_DEBUG_PAL, neo_debug_glyphs[0][glyph - ' ']);
    }
}
