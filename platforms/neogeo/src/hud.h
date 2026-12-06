#ifndef HAMOOPI_NEO_HUD_H
#define HAMOOPI_NEO_HUD_H

#include "core/combat/combat_read.h"
#include "core/combat/match.h"

void neo_hud_init(void);
void neo_hud_label(FightU8 slot, int right, unsigned y);
void neo_hud_menu_title(int stage);
void neo_hud_begin(const FightU8 slots[2]);
void neo_hud_draw(const MatchState *match, const FighterRead reading[2], int refresh);

#endif
