add_library(hamoopi_libretro SHARED core.c)
target_link_libraries(hamoopi_libretro HAMOOPI_LIB png_static zlibstatic)
set_target_properties(hamoopi_libretro PROPERTIES PREFIX "")

if(APPLE)
    hamoopi_macos_frameworks(hamoopi_libretro)
    target_link_options(hamoopi_libretro PRIVATE "LINKER:-exported_symbol,_retro_*")
elseif(UNIX)
    target_link_options(hamoopi_libretro PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
    set_property(TARGET hamoopi_libretro APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
endif()

install(TARGETS hamoopi_libretro
    RUNTIME DESTINATION cores COMPONENT HAMOOPI_Libretro
    LIBRARY DESTINATION cores COMPONENT HAMOOPI_Libretro
)
install(FILES hamoopi_libretro.info DESTINATION info COMPONENT HAMOOPI_Libretro)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/data" DESTINATION system/hamoopi COMPONENT HAMOOPI_Libretro)
install(FILES "${PROJECT_SOURCE_DIR}/SETUP.lua" DESTINATION system/hamoopi COMPONENT HAMOOPI_Libretro)

add_executable(HAMOOPI_LIBRETRO_TEST smoke_test.c)
target_compile_definitions(HAMOOPI_LIBRETRO_TEST PRIVATE RETRO_IMPORT_SYMBOLS)
target_link_libraries(HAMOOPI_LIBRETRO_TEST PRIVATE hamoopi_libretro)
add_test(NAME libretro_smoke COMMAND "${CMAKE_COMMAND}"
    "-Dsource_dir=${PROJECT_SOURCE_DIR}"
    "-Dsystem_dir=${CMAKE_CURRENT_BINARY_DIR}/test-system"
    "-Dtest_program=$<TARGET_FILE:HAMOOPI_LIBRETRO_TEST>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/SmokeTest.cmake"
)
