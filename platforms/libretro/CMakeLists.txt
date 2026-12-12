if(NINTENDO_SWITCH OR HAMOOPI_PS4 OR HAMOOPI_PS5 OR HAMOOPI_LIBRETRO_STATIC)
    add_library(hamoopi_libretro_entry STATIC core.c)
    target_link_libraries(hamoopi_libretro_entry PRIVATE HAMOOPI_LIB)

    # A frontend links this archive outside CMake, so include the game and
    # third-party objects instead of relying on transitive CMake targets.
    set(core_libraries
        hamoopi_libretro_entry HAMOOPI_LIB HAMOOPI_CORE HAMOOPI_LUA_CONFIG HAMOOPI_LUA
        png_static zlibstatic SDL3_image::SDL3_image SDL3_mixer::SDL3_mixer
        SDL3_ttf::SDL3_ttf SDL3::SDL3
    )
    set(core_archives)
    foreach(library IN LISTS core_libraries)
        list(APPEND core_archives "$<TARGET_FILE:${library}>")
    endforeach()

    set(core_file "${CMAKE_CURRENT_BINARY_DIR}/hamoopi_libretro.a")
    set(merge_script "${CMAKE_CURRENT_SOURCE_DIR}/MergeArchives.cmake")
    add_custom_command(
        OUTPUT "${core_file}"
        COMMAND "${CMAKE_COMMAND}" "-DARCHIVER=${CMAKE_AR}" "-DOUTPUT=${core_file}" "-DARCHIVE_TARGET_APPLE=$<BOOL:${APPLE}>"
            "-DARCHIVES=${core_archives}" -P "${merge_script}"
        DEPENDS ${core_archives} "${merge_script}"
        COMMENT "Bundling the static Hamoopi libretro core"
        VERBATIM
    )
    add_custom_target(hamoopi_libretro ALL DEPENDS "${core_file}")
    install(FILES "${core_file}" DESTINATION cores COMPONENT HAMOOPI_Libretro)
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION . COMPONENT HAMOOPI_Libretro)
else()
    add_library(hamoopi_libretro SHARED core.c)
    target_link_libraries(hamoopi_libretro HAMOOPI_LIB png_static zlibstatic)
    set_target_properties(hamoopi_libretro PROPERTIES PREFIX "")

    if(APPLE)
        if(CMAKE_CROSSCOMPILING AND NOT CMAKE_HOST_APPLE)
            enable_language(OBJC)
            target_sources(hamoopi_libretro PRIVATE macos_availability.m)
        endif()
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

    add_executable(HAMOOPI_LIBRETRO_TEST smoke_test.c)
    target_compile_definitions(HAMOOPI_LIBRETRO_TEST PRIVATE RETRO_IMPORT_SYMBOLS)
    target_link_libraries(HAMOOPI_LIBRETRO_TEST PRIVATE hamoopi_libretro)
    add_test(NAME libretro_smoke COMMAND "${CMAKE_COMMAND}"
        "-Dsource_dir=${PROJECT_SOURCE_DIR}"
        "-Dsystem_dir=${CMAKE_CURRENT_BINARY_DIR}/test-system"
        "-Dtest_program=$<TARGET_FILE:HAMOOPI_LIBRETRO_TEST>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/SmokeTest.cmake"
    )
endif()
install(FILES hamoopi_libretro.info DESTINATION info COMPONENT HAMOOPI_Libretro)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/data" DESTINATION system/hamoopi
    COMPONENT HAMOOPI_Libretro PATTERN "system/font_*.ttf" EXCLUDE)
foreach(font IN ITEMS 10 12 19 20 30 debug)
    install(FILES "${PROJECT_SOURCE_DIR}/data/system/arial.ttf"
        DESTINATION system/hamoopi/data/system RENAME "font_${font}.ttf"
        COMPONENT HAMOOPI_Libretro)
endforeach()
install(FILES "${PROJECT_SOURCE_DIR}/SETUP.lua" DESTINATION system/hamoopi COMPONENT HAMOOPI_Libretro)
