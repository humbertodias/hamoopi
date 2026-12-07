# Desktop, Steam Deck, Windows, and macOS steps for the root CMake build.
# The root CMakeLists.txt includes this file and calls the macros below.

macro(hamoopi_steamdeck_flags)
    message(STATUS "Configuring build for Steam Deck")

    set(CMAKE_C_STANDARD 99)
    set(CMAKE_BUILD_TYPE Release)

    # Steam Deck CPU (Zen 2)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -march=znver2 -mtune=znver2 -fno-plt")

    # Nunca gerar binário totalmente estático
    set(CMAKE_EXE_LINKER_FLAGS "")

    add_compile_definitions(STEAMDECK LINUX)
endmacro()

macro(hamoopi_desktop_host)
    set(PLATFORM_HOST_SRC src/game/sdl/platform_host_default.c)
    set(HAMOOPI_SDL_GIT_REPOSITORY https://github.com/libsdl-org/SDL.git)
    set(HAMOOPI_SDL_GIT_TAG release-3.4.22)
endmacro()

macro(hamoopi_desktop_sdl_audio)
        if(STEAMDECK)
            set(SDL_PIPEWIRE OFF CACHE BOOL "" FORCE)
            set(SDL_PULSEAUDIO ON CACHE BOOL "" FORCE)
            set(SDL_ALSA ON CACHE BOOL "" FORCE)
            set(SDL_PULSEAUDIO_SHARED ON CACHE BOOL "" FORCE)
            set(SDL_ALSA_SHARED ON CACHE BOOL "" FORCE)
        else()
            set(SDL_PIPEWIRE OFF CACHE BOOL "" FORCE)
            set(SDL_PULSEAUDIO ON CACHE BOOL "" FORCE)
            set(SDL_ALSA ON CACHE BOOL "" FORCE)
        endif()

        set(SDL_X11 ON CACHE BOOL "" FORCE)
        set(SDL_WAYLAND ON CACHE BOOL "" FORCE)
endmacro()

macro(hamoopi_desktop_frameworks)
if(WIN32)
    target_compile_definitions(HAMOOPI PRIVATE SDL_MAIN_HANDLED)
endif()

if(APPLE)
    target_link_libraries(HAMOOPI
            "-framework CoreFoundation"
            "-framework Foundation"
            "-framework Cocoa"
            "-framework IOKit"
            "-framework ForceFeedback"
            "-framework GameController"
            "-framework CoreHaptics"
            "-framework CoreAudio"
            "-framework AudioToolbox"
            "-framework AudioUnit"
            "-framework CoreVideo"
            "-framework CoreGraphics"
            "-framework Metal"
            "-framework AppKit"
    )
endif()
endmacro()

macro(hamoopi_steamdeck_link)
        target_link_libraries(HAMOOPI
                m
                dl
                pthread
                rt
        )

        set_target_properties(HAMOOPI PROPERTIES
                BUILD_WITH_INSTALL_RPATH TRUE
                INSTALL_RPATH "$ORIGIN"
        )
endmacro()

macro(hamoopi_desktop_linux_link)
        target_link_libraries(HAMOOPI
                asound
        )
endmacro()

macro(hamoopi_desktop_install)
        install(FILES data/system/hamoopi_logo.png DESTINATION .)
        install(FILES ${CMAKE_BINARY_DIR}/hamoopi.desktop DESTINATION .)
        configure_file(
                ${CMAKE_SOURCE_DIR}/platforms/desktop/hamoopi.desktop.in
                ${CMAKE_BINARY_DIR}/hamoopi.desktop
                @ONLY
        )
endmacro()
