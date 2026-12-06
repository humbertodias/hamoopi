#ifndef HAMOOPI_NEOGEO_FIGHT_DEBUG_H
#define HAMOOPI_NEOGEO_FIGHT_DEBUG_H

#include "core/combat/combat_read.h"

void neo_debug_begin(void);
void neo_debug_input(FightU16 *a, FightU16 *b);
void neo_debug_boxes(const struct MatchState *match, int camera);
void neo_debug_panel(const struct MatchState *match, const FighterRead fighters[2], int camera);

#endif
