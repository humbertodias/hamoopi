# Nintendo Switch host, RomFS, and NRO steps for the root CMake build.
# The root CMakeLists.txt includes this file and calls the macros below.

macro(hamoopi_switch_host)
    message(STATUS "Configuring build for Nintendo Switch (homebrew)")

    set(CMAKE_C_STANDARD 99)
    add_compile_definitions(NINTENDO_SWITCH SWITCH __SWITCH__)

    include(${CMAKE_SOURCE_DIR}/platforms/switch/SwitchTools.cmake)

    # Stage RomFS contents next to the binary for elf2nro
    set(SWITCH_ROMFS_DIR "${CMAKE_BINARY_DIR}/romfs")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HAMOOPI_LUA_FILES})
    file(REMOVE_RECURSE "${SWITCH_ROMFS_DIR}")
    file(MAKE_DIRECTORY "${SWITCH_ROMFS_DIR}")
    file(COPY "${CMAKE_SOURCE_DIR}/data" DESTINATION "${SWITCH_ROMFS_DIR}")
    file(COPY "${CMAKE_SOURCE_DIR}/SETUP.lua" DESTINATION "${SWITCH_ROMFS_DIR}")
    file(COPY "${CMAKE_SOURCE_DIR}/README.md" DESTINATION "${SWITCH_ROMFS_DIR}")
    file(COPY "${CMAKE_SOURCE_DIR}/LICENSE" DESTINATION "${SWITCH_ROMFS_DIR}")

    set(PLATFORM_HOST_SRC platforms/switch/src/platform_switch.c)
    # Upstream SDL3 has no homebrew Switch driver. This branch is SDL 3.4 plus that port.
    set(HAMOOPI_SDL_GIT_REPOSITORY https://github.com/devkitPro/SDL.git)
    set(HAMOOPI_SDL_GIT_TAG switch-sdl-3.4)
endmacro()

macro(hamoopi_switch_lib)
    target_include_directories(HAMOOPI_LIB PRIVATE
            ${LIBNX}/include
            ${PORTLIBS}/include
    )
endmacro()

macro(hamoopi_switch_link)
    target_include_directories(HAMOOPI PRIVATE
            ${LIBNX}/include
            ${PORTLIBS}/include
    )
    target_link_directories(HAMOOPI PRIVATE
            ${PORTLIBS}/lib
            ${LIBNX}/lib
    )
    target_link_libraries(HAMOOPI
            HAMOOPI_LIB
            png_static
            zlibstatic
            EGL
            GLESv2
            glapi
            drm_nouveau
            stdc++
            nx
            m
    )

    set_target_properties(HAMOOPI PROPERTIES
            APP_TITLE "HAMOOPI"
            APP_AUTHOR "HAMOOPI"
            APP_VERSION "1.0.0"
            ROMFS "${SWITCH_ROMFS_DIR}"
    )
    add_nro_target(HAMOOPI ${HAMOOPI_LUA_PACKAGE_DEPS})

    install(FILES "${CMAKE_BINARY_DIR}/HAMOOPI.nro" DESTINATION .)
endmacro()
