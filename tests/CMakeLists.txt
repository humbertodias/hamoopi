cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(HAMOOPI_combat_tests C)
    enable_testing()
    add_subdirectory(../src/core core)
endif()

foreach(name IN ITEMS chbox fight_state combat_core match selection special_input round)
    string(TOUPPER "HAMOOPI_${name}_TEST" target)
    add_executable(${target} "${name}_test.c")
    target_link_libraries(${target} PRIVATE HAMOOPI_CORE)
    add_test(NAME ${name} COMMAND ${target})
endforeach()

set(move_fixtures fixtures/ryu_data.c fixtures/tpl_data.c)
target_sources(HAMOOPI_COMBAT_CORE_TEST PRIVATE ${move_fixtures})
target_sources(HAMOOPI_MATCH_TEST PRIVATE
    ${move_fixtures}
    ../src/presentation/combat_pose.c
    ../src/presentation/match_display.c
)
