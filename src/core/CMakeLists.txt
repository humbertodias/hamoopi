add_library(HAMOOPI_CORE STATIC
    combat/chbox.c
    combat/combat_read.c
    combat/fight_input.c
    combat/fight_motion.c
    combat/fight_state.c
    combat/fighter.c
    combat/hit.c
    combat/match.c
    combat/match_settings.c
    combat/round.c
    combat/selection.c
    combat/special_input.c
)
target_include_directories(HAMOOPI_CORE PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
