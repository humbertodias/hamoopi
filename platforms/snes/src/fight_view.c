#include "fight_view.h"
#include "platform_snes.h"
#include "rom_roster.h"

#include "presentation/combat_pose.h"
#include "presentation/impact_animation.h"

typedef struct {
    SnesSprite *body;
    SnesSprite *ball;
    SnesSprite *shadow;
    const CombatPoseAnchor *anchors;
    const CombatPoseAnchor *anchor;
    const SnesSpriteDefinition *const *definitions;
    u16 move_index;
    u8 shadow_frame;
} FighterSprites;

extern const SnesSpriteDefinition *const ryu_sprites[];
extern const SnesSpriteDefinition *const tpl_sprites[];

static FighterSprites sprites[2];
static CombatView camera = {0, 1, {0, 0}};
static const CombatPoseAnchor *projectile_anchor;
static ImpactAnimation animations[IMPACT_SLOTS];
static SnesSprite *impact_sprites;

static u8 place_sprite(SnesSprite *sprite, u8 visible, u16 frame, s16 x, s16 y, u8 flipped) {
    if (sprite->visible == visible && (!visible ||
        (sprite->x == x && sprite->y == y && sprite->frame == frame && sprite->flipped == flipped))) {
        return 0;
    }
    sprite->visible = visible;
    sprite->x = x;
    sprite->y = y;
    sprite->frame = frame;
    sprite->flipped = flipped;
    return 1;
}

void fight_view_bind(u8 player, u8 kind, SnesSprite *body, SnesSprite *projectile, SnesSprite *shadow) {
    FighterSprites *view = &sprites[player];
    view->body = body;
    view->ball = projectile;
    view->shadow = shadow;
    view->anchors = console_pose_anchors(kind);
    view->definitions = kind == 0 ? tpl_sprites : ryu_sprites;
    view->move_index = 0xffff;
    projectile_anchor = console_projectile_anchor();
}

void fight_view_prepare(const FighterRead *a, const FighterRead *b) {
    combat_view_prepare(&camera, a, b);
}

void fight_view_set_camera(s16 cam) {
    camera.camera_x = cam;
}

s16 fight_view_camera(void) {
    return camera.camera_x;
}

void fight_view_place(u8 player, const FighterRead *fighter) {
    FighterSprites *view = player ? &sprites[1] : &sprites[0];
    u16 move_index = fighter->move_index;
    CombatPose pose;
    s16 shadow_y = fighter->floor_y - 8;
    u8 pose_changed = view->move_index != move_index || (fighter->visible &&
                      (!view->body->visible || view->body->frame != fighter->frame));
    u8 dirty = pose_changed;

    if (view->move_index != move_index) {
        u16 width;
        view->body->definition = view->definitions[move_index];
        view->move_index = move_index;
        view->anchor = &view->anchors[move_index];
        width = view->anchor->width;
        view->shadow_frame = width < 64 ? 0 : width < 96 ? 1 : 2;
    }
    combat_pose_body(fighter, view->anchor, &camera, &pose);
    dirty |= place_sprite(view->body, fighter->visible, fighter->frame, pose.x, pose.y, pose.flipped);
    if (camera.air_travel[player]) {
        shadow_y += camera.air_travel[player] / 60;
    }
    dirty |= place_sprite(view->shadow, fighter->visible, view->shadow_frame,
                          fighter->x - camera.camera_x - 16, shadow_y, 0);

    if (fighter->projectile.visible) {
        combat_pose_projectile(&fighter->projectile, projectile_anchor, &camera, &pose);
        dirty |= place_sprite(view->ball, 1, fighter->projectile.frame, pose.x, pose.y, pose.flipped);
    } else if (view->ball->visible) {
        view->ball->visible = 0;
        dirty = 1;
    }
    if (dirty) {
        video_sprites_changed(pose_changed);
    }
}

void hit_spark_init(SnesSprite *slots) {
    impact_sprites = slots;
    hit_spark_clear();
}

void hit_spark_clear(void) {
    u8 i;
    impact_clear(animations);
    for (i = 0; i < IMPACT_SLOTS; i++) {
        impact_sprites[i].visible = 0;
    }
    video_sprites_changed(0);
}

void fight_emit_impact(FightS16 x, FightS16 y, FightU16 tier) {
    impact_spawn(animations, x, y, tier);
}

void hit_spark_place(s16 camera_x) {
    u8 i;
    u8 dirty = 0;
    for (i = 0; i < IMPACT_SLOTS; i++) {
        ImpactAnimation *animation = &animations[i];
        SnesSprite *sprite = &impact_sprites[i];
        if (animation->active) {
            impact_tick(animation);
            dirty |= place_sprite(sprite, animation->active, (animation->tier - 1) * IMPACT_FRAMES + animation->frame,
                                  animation->x - camera_x, animation->y, 0);
        }
    }
    if (dirty) {
        video_sprites_changed(0);
    }
}

void fight_emit_vertical_motion(FightU8 player, FightS16 velocity, FightU16 gravity, FightU8 grounded) {
    combat_view_vertical(&camera, player, velocity, gravity, grounded);
}
