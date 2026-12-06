#include "core/combat/fight_limits.h"
#include "core/combat/round.h"
#include "hud.h"
#include "neo_hud_art.h"
#include "platform_neogeo.h"
#include "presentation/match_display.h"

enum {
    TILE_STEPS = 8 / NEO_HUD_METER_STEP,
    VISIBLE_LEFT = 1,
    VISIBLE_RIGHT = 39,
    CLOCK_LEFT = 18,
    HEALTH_Y = 2,
    NAME_Y = 4,
    PIPS_Y = 5,
    SPECIAL_Y = 27,
};

static void picture(unsigned x, unsigned y, unsigned palette, unsigned cols, unsigned rows,
                    const FightU16 *tiles)
{
    for (unsigned row = 0; row < rows; row++) {
        for (unsigned col = 0; col < cols; col++) {
            neo_fix_tile(x + col, y + row, palette, *tiles++);
        }
    }
}

void neo_hud_init(void)
{
    for (unsigned i = 0; i < sizeof neo_hud_colors / sizeof neo_hud_colors[0]; i++) {
        neo_fix_palette(1 + i, neo_hud_colors[i]);
    }
}

void neo_hud_label(FightU8 slot, int right, unsigned y)
{
    unsigned x = right ? CLOCK_LEFT + 2 * NEO_HUD_CLOCK_COLS : CLOCK_LEFT - NEO_HUD_NAMES_COLS;
    picture(x, y, NEO_HUD_NAMES_PAL, NEO_HUD_NAMES_COLS,
            NEO_HUD_NAMES_ROWS, neo_hud_names[slot * 2 + right]);
}

void neo_hud_menu_title(int stage)
{
    picture((40 - NEO_HUD_MENU_COLS) / 2, 2, NEO_HUD_MENU_PAL,
            NEO_HUD_MENU_COLS, NEO_HUD_MENU_ROWS, neo_hud_menu[stage]);
}

void neo_hud_begin(const FightU8 slots[2])
{
    for (unsigned i = 0; i < 2; i++) {
        FightU8 slot = slots[i];
        unsigned palette = NEO_HUD_PORTRAIT_PAL + i;
        neo_fix_palette(palette, neo_hud_portrait_colors[slot]);
        picture(i ? VISIBLE_RIGHT - 2 : VISIBLE_LEFT, HEALTH_Y, palette,
                2, 2, neo_hud_portraits[slot * 2 + i]);
        neo_hud_label(slot, i, NAME_Y);
    }
}

static unsigned cell_steps(int steps)
{
    return steps < 0 ? 0 : steps > TILE_STEPS ? TILE_STEPS : (unsigned)steps;
}

static unsigned life_variant(int life, int trail)
{
    unsigned red = cell_steps(trail);
    return red * (red + 1) / 2 + cell_steps(life);
}

static void draw_life(unsigned player, int life, int trail, int old_life, int old_trail, int refresh)
{
    unsigned count = NEO_HUD_LIFE_COLS * NEO_HUD_LIFE_VARIANTS;
    for (unsigned col = 0; col < NEO_HUD_LIFE_COLS; col++) {
        int offset = col * TILE_STEPS;
        unsigned variant = life_variant(life - offset, trail - offset);
        if (refresh || variant != life_variant(old_life - offset, old_trail - offset)) {
            unsigned x = player ? CLOCK_LEFT + 2 * NEO_HUD_CLOCK_COLS + col : CLOCK_LEFT - 1 - col;
            unsigned tile = (player ? 0 : count) + col * NEO_HUD_LIFE_VARIANTS + variant;
            picture(x, HEALTH_Y, NEO_HUD_LIFE_PAL, 1, NEO_HUD_LIFE_ROWS, neo_hud_life[tile]);
        }
    }
}

static void draw_special(unsigned player, int fill, int old_fill, int refresh)
{
    unsigned count = NEO_HUD_SPECIAL_COLS * NEO_HUD_SPECIAL_VARIANTS;
    for (unsigned col = 0; col < NEO_HUD_SPECIAL_COLS; col++) {
        int offset = col * TILE_STEPS;
        unsigned variant = cell_steps(fill - offset);
        if (refresh || variant != cell_steps(old_fill - offset)) {
            unsigned x = player ? VISIBLE_RIGHT - NEO_HUD_STOCK_COLS - 1 - col
                                : VISIBLE_LEFT + NEO_HUD_STOCK_COLS + col;
            unsigned tile = (player ? count : 0) + col * NEO_HUD_SPECIAL_VARIANTS + variant;
            picture(x, SPECIAL_Y, NEO_HUD_SPECIAL_PAL, 1, NEO_HUD_SPECIAL_ROWS, neo_hud_special[tile]);
        }
    }
}

void neo_hud_draw(const MatchState *match, const FighterRead reading[2], int refresh)
{
    static int health[2], trail[2], special[2], seconds;
    static FightU8 stock[2], wins[2];

    int time = match->clock / MATCH_TICKS_PER_SECOND;
    if (refresh || seconds != time) {
        picture(CLOCK_LEFT, HEALTH_Y, NEO_HUD_CLOCK_PAL, NEO_HUD_CLOCK_COLS,
                NEO_HUD_CLOCK_ROWS, neo_hud_clock[time / 10]);
        picture(CLOCK_LEFT + NEO_HUD_CLOCK_COLS, HEALTH_Y, NEO_HUD_CLOCK_PAL, NEO_HUD_CLOCK_COLS,
                NEO_HUD_CLOCK_ROWS, neo_hud_clock[10 + time % 10]);
        seconds = time;
    }
    for (unsigned i = 0; i < 2; i++) {
        const FighterRead *fighter = &reading[i];
        int width = match_display_meter_width(fighter->energy, NEO_HUD_LIFE_COLS * TILE_STEPS, MAX_ENERGY);
        int red = match_display_meter_width(fighter->red_energy, NEO_HUD_LIFE_COLS * TILE_STEPS, MAX_ENERGY);
        if (red < width) {
            red = width;
        }
        if (refresh || health[i] != width || trail[i] != red) {
            draw_life(i, width, red, health[i], trail[i], refresh);
            health[i] = width;
            trail[i] = red;
        }
        width = match_display_meter_width(fighter->special, NEO_HUD_SPECIAL_COLS * TILE_STEPS, MAX_SPECIAL);
        if (refresh || special[i] != width) {
            draw_special(i, width, special[i], refresh);
            special[i] = width;
        }
        FightU8 level = match_display_special_stock(fighter->special);
        if (refresh || stock[i] != level) {
            picture(i ? VISIBLE_RIGHT - NEO_HUD_STOCK_COLS : VISIBLE_LEFT, SPECIAL_Y,
                    NEO_HUD_STOCK_PAL, NEO_HUD_STOCK_COLS, NEO_HUD_STOCK_ROWS, neo_hud_stock[i * 4 + level]);
            stock[i] = level;
        }
        if (refresh || wins[i] != match->wins[i]) {
            int needed = round_wins_needed(match->rules->round_limit);
            for (int pip = 0; pip < needed; pip++) {
                unsigned offset = pip * NEO_HUD_PIPS_COLS;
                unsigned x = i ? VISIBLE_RIGHT - NEO_HUD_PIPS_COLS - offset : VISIBLE_LEFT + offset;
                picture(x, PIPS_Y, NEO_HUD_PIPS_PAL, NEO_HUD_PIPS_COLS, NEO_HUD_PIPS_ROWS,
                        neo_hud_pips[pip < match->wins[i]]);
            }
            wins[i] = match->wins[i];
        }
    }
}
