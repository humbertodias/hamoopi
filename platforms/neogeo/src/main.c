#include <ngdevkit/neogeo.h>

#include "core/combat/fight_limits.h"
#include "core/combat/fighter.h"
#include "core/combat/match.h"
#include "core/combat/selection.h"
#include "fight_debug.h"
#include "hud.h"
#include "neo_art.h"
#include "platform_neogeo.h"
#include "presentation/impact_animation.h"
#include "presentation/match_display.h"
#include "presentation/sound_cues.h"
#include "rom_roster.h"
#include "spark_anim.h"

#define FIGHTER_ART(name, kind, mini, portrait, hud) &portrait,
static const NeoImage *const portraits[] = { CATALOG_FIGHTERS(FIGHTER_ART) };
#undef FIGHTER_ART
#define FIGHTER_MINI(name, kind, mini, portrait, hud) &mini,
static const NeoImage *const miniatures[] = { CATALOG_FIGHTERS(FIGHTER_MINI) };
#undef FIGHTER_MINI
#define STAGE_ART(name, symbol, x, y, snes_x, snes_y) &symbol,
static const NeoImage *const stages[] = { CATALOG_STAGES(STAGE_ART) };
#undef STAGE_ART
#define STAGE_MAP(name, symbol, x, y, snes_x, snes_y) { 160 + (x) / 2, (118 + (y)) * 224 / 480 },
static const FightS16 stage_map[][2] = { CATALOG_STAGES(STAGE_MAP) };
#undef STAGE_MAP

static const NeoImage *const sparks[] = { &spark_991, &spark_992, &spark_993 };
static const FightU8 spark_x[] = { SPARK_991_AX, SPARK_992_AX, SPARK_993_AX };
static const FightU8 spark_y[] = { SPARK_991_AY, SPARK_992_AY, SPARK_993_AY };
static CombatView view = {0, 1, {0, 0}};
static ImpactAnimation impacts[IMPACT_SLOTS];
static FightU8 pending_sound = SOUND_CUE_COUNT;
enum { RESET_SOUND_DRIVER = 3, FIRST_SOUND_CUE = 4 };

static void play_sound(FightU8 cue)
{
    if (cue < SOUND_CUE_COUNT) {
        *REG_SOUND = cue + FIRST_SOUND_CUE;
    }
}

void fight_emit_sound(FightU8 player, FightSound cue, FightU8 impact)
{
    (void)player;
    (void)impact;
    pending_sound = cue;
}

void fight_emit_vertical_motion(FightU8 player, FightS16 velocity, FightU16 gravity, FightU8 grounded)
{
    combat_view_vertical(&view, player, velocity, gravity, grounded);
}

void fight_emit_impact(FightS16 x, FightS16 y, FightU16 tier)
{
    impact_spawn(impacts, x, y, tier);
}

static void draw_portraits(const Selection *selection, int y)
{
    for (unsigned i = 0; i < 2; i++) {
        FightU8 slot = selection->fighters[i];
        const NeoImage *portrait = portraits[slot];
        int center = i ? 244 : 76;
        neo_draw(portrait, 0, center - portrait->width / 2, y, i);
        neo_hud_label(slot, i, 23);
    }
}

static int slot_x(unsigned index, unsigned count)
{
    return (NEO_SCREEN_WIDTH - (int)count * 36) / 2 + index * 36 + 2;
}

static void show_selection(const Selection *selection)
{
    int stage_menu = selection->phase >= SELECT_STAGE;
    unsigned count = stage_menu ? selection->stage_count : selection->fighter_count;
    const NeoImage *const *icons = stage_menu ? neo_stage_thumbnails : miniatures;

    neo_clear_text();
    neo_video_begin(1);
    neo_draw(&select_backdrop, 0, 0, 0, 0);
    draw_portraits(selection, 48);
    for (unsigned i = 0; i < count; i++) {
        int x = slot_x(i, count);
        neo_draw(&select_slot, 0, x, 176, 0);
        neo_draw(icons[i], 0, x, 176, 0);
    }
    if (stage_menu) {
        unsigned stage = selection->stage;
        neo_draw(&select_map_marker, 0, stage_map[stage][0] - 8, stage_map[stage][1] - 8, 0);
        neo_draw(&select_stage_cursor, 0, slot_x(stage, count), 176, 0);
        neo_draw(&select_stage_banner, 0, (NEO_SCREEN_WIDTH - select_stage_banner.width) / 2, 208, 0);
        neo_hud_menu_title(1);
        neo_center(28, console_stage_names[stage]);
    } else {
        const NeoImage *const cursors[] = { &select_cursor_a, &select_cursor_b };
        const NeoImage *const marks[] = { &select_mark_a, &select_mark_b };
        neo_hud_menu_title(0);
        for (unsigned i = 0; i < 2; i++) {
            int x = slot_x(selection->fighters[i], count);
            neo_draw(cursors[i], 0, x, 176, 0);
            neo_draw(marks[i], 0, x + i * 16, 170, 0);
            if (selection->locked[i]) {
                neo_text(i ? 32 : 2, 25, "READY");
            }
        }
        neo_center(29, "A / START: CONFIRM   B: UNLOCK");
    }
    neo_video_end();
}

static void select_match(Selection *selection)
{
    selection_start(selection, CONSOLE_FIGHTER_COUNT, CONSOLE_STAGE_COUNT);
    show_selection(selection);
    while (selection->phase != SELECT_COMPLETE) {
        SelectionPhase phase = selection->phase;
        FightU8 lock_a = selection->locked[0], lock_b = selection->locked[1];
        neo_wait_frame();
        FightU8 events = selection_step(selection, neo_selection_input(neo_pad(0)), neo_selection_input(neo_pad(1)));
        if (events & (SELECT_P1_LOCKED | SELECT_P2_LOCKED | SELECT_STAGE_CONFIRMED)) {
            play_sound(SOUND_CUE_CHOICE);
        } else if (events & (SELECT_P1_MOVED | SELECT_P2_MOVED | SELECT_STAGE_MOVED)) {
            play_sound(SOUND_CUE_CURSOR);
        }
        if (selection->phase != SELECT_COMPLETE &&
            (phase != selection->phase || events || lock_a != selection->locked[0] || lock_b != selection->locked[1])) {
            show_selection(selection);
        }
    }
}

static void show_versus(const Selection *selection)
{
    neo_clear_text();
    neo_video_begin(1);
    neo_draw(&versus_backdrop, 0, 0, 0, 0);
    draw_portraits(selection, 46);
    neo_draw(&versus_emblem, 0, (NEO_SCREEN_WIDTH - versus_emblem.width) / 2, 8, 0);
    neo_center(25, console_stage_names[selection->stage]);
    neo_video_end();
    FightU16 previous = NEO_START;
    for (unsigned frame = 0; frame < SELECT_VERSUS_TICKS; frame++) {
        neo_wait_frame();
        FightU16 start = (neo_pad(0) | neo_pad(1)) & NEO_START;
        if (frame >= SELECT_READY_TICKS && (start & ~previous)) {
            return;
        }
        previous = start;
    }
}

static void draw_fighters(const FighterRead reading[2], const FightU8 slots[2], const FightU8 kind[2])
{
    CombatPose poses[2];
    const NeoImage *bodies[2];
    for (unsigned i = 0; i < 2; i++) {
        const FighterRead *fighter = &reading[i];
        unsigned move = fighter->move_index;
        const NeoFighterVisual *variant = neo_fighter_variants[slots[i]];
        const NeoImage *shadow;
        const CombatPoseAnchor *anchor;
        if (variant && variant[move].body) {
            bodies[i] = variant[move].body;
            shadow = variant[move].shadow;
            anchor = &variant[move].anchor;
        } else {
            bodies[i] = (kind[i] ? neo_ryu_moves : neo_tpl_moves)[move];
            shadow = (kind[i] ? neo_ryu_shadows : neo_tpl_shadows)[move];
            anchor = &console_pose_anchors(kind[i])[move];
        }
        combat_pose_body(fighter, anchor, &view, &poses[i]);
        if (fighter->visible && shadow) {
            neo_draw(shadow, fighter->frame, poses[i].x, fighter->floor_y - shadow->rows * 8,
                     poses[i].flipped);
        }
    }
    for (unsigned i = 0; i < 2; i++) {
        const FighterRead *fighter = &reading[i];
        if (fighter->projectile.visible) {
            const NeoFighterVisual *variant = neo_fighter_variants[slots[i]];
            unsigned move = combat_read_move_index(console_moveset(1), 701);
            const NeoFighterVisual *projectile = variant && kind[i] ? &variant[move] : 0;
            const NeoImage *image = projectile && projectile->body ? projectile->body : &ryu_701;
            const CombatPoseAnchor *anchor = projectile && projectile->body
                                             ? &projectile->anchor : console_projectile_anchor();
            CombatPose pose;
            combat_pose_projectile(&fighter->projectile, anchor, &view, &pose);
            neo_draw(image, fighter->projectile.frame, pose.x, pose.y, pose.flipped);
        }
        if (fighter->visible) {
            neo_draw(bodies[i], fighter->frame, poses[i].x, poses[i].y, poses[i].flipped);
        }
    }
    for (unsigned i = 0; i < IMPACT_SLOTS; i++) {
        ImpactAnimation *impact = &impacts[i];
        impact_tick(impact);
        if (impact->active) {
            unsigned tier = impact->tier - 1;
            neo_draw(sparks[tier], impact->frame, impact->x - view.camera_x - spark_x[tier],
                     impact->y - spark_y[tier], 0);
        }
    }
}

static void draw_banner(const MatchState *match, MatchBanner *shown)
{
    static const NeoImage *const banners[] = {
        [MATCH_BANNER_ROUND1] = &splash_round1,
        [MATCH_BANNER_ROUND2] = &splash_round2,
        [MATCH_BANNER_ROUND3] = &splash_round3,
        [MATCH_BANNER_FIGHT] = &splash_fight,
        [MATCH_BANNER_KO] = &splash_ko,
        [MATCH_BANNER_TIMEOUT] = &splash_time_over,
        [MATCH_BANNER_PERFECT] = &splash_perfect,
        [MATCH_BANNER_DRAW] = &splash_draw,
        [MATCH_BANNER_P1] = &splash_p1win,
        [MATCH_BANNER_P2] = &splash_p2win,
    };
    FightU8 cue;
    int changed = match_display_announcement(match, shown, &cue);
    const NeoImage *image = banners[*shown];
    if (*shown == MATCH_BANNER_ROUND3 && match->round > 3) {
        image = match->round == 4 ? &splash_round4 : &splash_round5;
    } else if (changed && cue < SOUND_CUE_COUNT) {
        pending_sound = cue;
    }
    if (image) {
        neo_draw(image, 0, (NEO_SCREEN_WIDTH - image->width) / 2, 96 - image->rows * 8, 0);
    }
}

static void play_match(const Selection *selection)
{
    MatchState match;
    MatchRules rules = match_best_of_three;
    const FightArena *arena = &console_stage_arenas[selection->stage];
    MatchSetup setup = {.ko_freeze_ticks = MATCH_KO_FREEZE_TICKS, .arena = arena, .max_gap = FIGHT_DEFAULT_GAP};
    Fighter fighters[2];
    FighterRead reading[2];
    FightMoveset moves[2];
    FightU8 kind[2];
    const NeoImage *stage = stages[selection->stage];
    MatchBanner banner = MATCH_BANNER_NONE;
    FightU16 previous = NEO_START;
    int refresh = 1;

    match_settings_apply(&console_match_defaults, &rules, &setup);
    for (unsigned i = 0; i < 2; i++) {
        FightU8 slot = selection->fighters[i];
        kind[i] = console_fighter_kind(slot);
        console_fighter_moveset(slot, &moves[i]);
    }
    match_start_configured(&match, &rules, &setup, &fighters[0], &fighters[1], &moves[0], &moves[1]);
    match_read_fighters(&match, reading);
    impact_clear(impacts);
    neo_clear_text();
    neo_hud_begin(selection->fighters);
    neo_debug_begin();
    neo_video_begin(1);
    neo_draw(stage, 0, (NEO_SCREEN_WIDTH - (int)stage->width) / 2, 0, 0);
    neo_video_end();

    for (;;) {
        neo_wait_frame();
        const FightU16 pads[] = {neo_pad(0), neo_pad(1)};
        FightU16 a = pads[0], b = pads[1], held = a | b;
        neo_debug_input(&a, &b);
        FightU16 pressed = (held & ~previous) & (a | b);
        previous = held;
        int start = pressed & NEO_START;
        int select = (pressed & (NEO_SELECT | CNT_B)) ||
                     (start && ((a & (NEO_START | CNT_UP)) == (NEO_START | CNT_UP) ||
                                (b & (NEO_START | CNT_UP)) == (NEO_START | CNT_UP)));
        MatchResultAction action = match_result_action(&match, start, select);
        if (action == MATCH_RESULT_SELECT) {
            return;
        }
        if (action == MATCH_RESULT_REMATCH) {
            match_restart(&match);
            match_read_fighters(&match, reading);
            impact_clear(impacts);
            neo_center(18, "                                    ");
            refresh = 1;
        }
        FightU8 events = match_step_read(&match, neo_combat_input(a), neo_combat_input(b), 1, reading);
        if (events & MATCH_ROUND_STARTED) {
            impact_clear(impacts);
            refresh = 1;
        }
        if (events & MATCH_FINISHED) {
            neo_center(18, "START: REMATCH   B: SELECT");
        }
        combat_view_prepare(&view, &reading[0], &reading[1]);
        int camera = combat_camera_follow(reading[0].x, reading[1].x, arena->width, NEO_SCREEN_WIDTH);
        if (refresh || camera != view.camera_x) {
            view.camera_x = camera;
            neo_scroll_stage(stage, camera);
        }
        neo_video_begin(1 + stage->columns);
        draw_fighters(reading, selection->fighters, kind);
        draw_banner(&match, &banner);
        neo_debug_boxes(&match, view.camera_x);
        neo_video_end();
        neo_hud_draw(&match, reading, refresh);
        neo_debug_panel(&match, reading, view.camera_x);
        play_sound(pending_sound);
        pending_sound = SOUND_CUE_COUNT;
        refresh = 0;
    }
}

int main(void)
{
    Selection selection;

    neo_video_init();
    neo_hud_init();
    *REG_SOUND = RESET_SOUND_DRIVER;
    neo_wait_frame();
    for (;;) {
        select_match(&selection);
        show_versus(&selection);
        play_match(&selection);
    }
}
