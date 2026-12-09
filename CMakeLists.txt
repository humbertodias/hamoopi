cmake_minimum_required(VERSION 3.16)
project(HAMOOPI C)
set(EXECUTABLE_NAME "HAMOOPI")
set(ICON_NAME "hamoopi")

option(HAMOOPI_LIBRETRO "Build the Hamoopi libretro core" OFF)
option(STEAMDECK "Build specifically for Steam Deck (SteamOS)" OFF)
option(NINTENDO_SWITCH "Build for Nintendo Switch homebrew (devkitPro)" OFF)
option(HAMOOPI_PS5 "Build for PlayStation 5 homebrew" OFF)
option(HAMOOPI_PS4 "Build for PlayStation 4 homebrew" OFF)

if(PS5 AND PROSPERO)
    set(HAMOOPI_PS5 ON)
elseif(HAMOOPI_PS5)
    message(FATAL_ERROR "HAMOOPI_PS5 requires the PS5 payload SDK's prospero.cmake toolchain")
endif()
if(PS4)
    set(HAMOOPI_PS4 ON)
elseif(HAMOOPI_PS4)
    message(FATAL_ERROR "HAMOOPI_PS4 requires platforms/ps4/ps4dev.cmake")
endif()
if(HAMOOPI_PS4 AND HAMOOPI_PS5)
    message(FATAL_ERROR "The PS4 and PS5 builds cannot be combined")
endif()
if((HAMOOPI_PS4 OR HAMOOPI_PS5) AND (NINTENDO_SWITCH OR SWITCH OR STEAMDECK OR EMSCRIPTEN))
    message(FATAL_ERROR "This console build cannot be combined with another platform target")
endif()

# Toolchain sets SWITCH / NINTENDO_SWITCH when using DevkitA64Libnx.cmake
if(SWITCH)
    set(NINTENDO_SWITCH ON)
endif()

# --- Validação ---
if(STEAMDECK AND NINTENDO_SWITCH)
    message(FATAL_ERROR "STEAMDECK and NINTENDO_SWITCH cannot be enabled together")
endif()
if(STEAMDECK AND (NOT UNIX OR APPLE))
    message(FATAL_ERROR "STEAMDECK build is only supported on Linux (SteamOS)")
endif()
if(NINTENDO_SWITCH AND NOT SWITCH)
    message(FATAL_ERROR
        "NINTENDO_SWITCH=ON requires -DCMAKE_TOOLCHAIN_FILE=platforms/switch/DevkitA64Libnx.cmake "
        "(and DEVKITPRO in the environment, e.g. Docker image devkitpro/devkita64)")
endif()

# Each port keeps its CMake steps beside its sources. This file runs the
# shared build and calls the matching port.
include(${CMAKE_SOURCE_DIR}/platforms/desktop/Desktop.cmake)
include(${CMAKE_SOURCE_DIR}/platforms/switch/Switch.cmake)
include(${CMAKE_SOURCE_DIR}/platforms/ps5/PS5.cmake)
include(${CMAKE_SOURCE_DIR}/platforms/ps4/PS4.cmake)
include(${CMAKE_SOURCE_DIR}/platforms/wasm/Wasm.cmake)

# --- Global static configuration ---
set(BUILD_SHARED_LIBS OFF)
if(HAMOOPI_LIBRETRO AND EMSCRIPTEN)
    message(FATAL_ERROR "HAMOOPI_LIBRETRO requires a desktop or console toolchain")
endif()
if(HAMOOPI_LIBRETRO AND NOT (NINTENDO_SWITCH OR HAMOOPI_PS5 OR HAMOOPI_PS4))
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
elseif(NOT HAMOOPI_PS5 AND NOT HAMOOPI_PS4)
    set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
endif()
set(CMAKE_FIND_FRAMEWORK NEVER)
set(CMAKE_FIND_APPBUNDLE NEVER)


if(STEAMDECK)
    hamoopi_steamdeck_flags()
endif()

if(NINTENDO_SWITCH OR EMSCRIPTEN)
    file(GLOB_RECURSE HAMOOPI_LUA_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/data/*.lua")
    list(APPEND HAMOOPI_LUA_FILES "${CMAKE_SOURCE_DIR}/SETUP.lua")
    set(HAMOOPI_LUA_MANIFEST "${CMAKE_BINARY_DIR}/lua-files.txt")
    file(GENERATE OUTPUT "${HAMOOPI_LUA_MANIFEST}" CONTENT "${HAMOOPI_LUA_FILES}\n")
    set(HAMOOPI_LUA_PACKAGE_DEPS ${HAMOOPI_LUA_FILES} "${HAMOOPI_LUA_MANIFEST}")
endif()


if(NINTENDO_SWITCH)
    hamoopi_switch_host()
elseif(HAMOOPI_PS5)
    hamoopi_ps5_host()
elseif(HAMOOPI_PS4)
    hamoopi_ps4_host()
else()
    hamoopi_desktop_host()
endif()

include(FetchContent)

    # --- bzip2 ---
    FetchContent_Declare(
        bzip2
        URL https://mirrors.edge.kernel.org/sourceware/bzip2/bzip2-1.0.8.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(bzip2)

    # --- zlib ---
    set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(ZLIB_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
            zlib
            GIT_REPOSITORY https://github.com/madler/zlib.git
            GIT_TAG v1.3.1.2
    )
    FetchContent_MakeAvailable(zlib)

    if(TARGET zlibstatic AND NOT TARGET ZLIB::ZLIB)
        add_library(ZLIB::ZLIB ALIAS zlibstatic)
    endif()

    # --- libpng ---
    set(PNG_SHARED OFF CACHE BOOL "" FORCE)
    set(PNG_STATIC ON CACHE BOOL "" FORCE)
    set(PNG_FRAMEWORK OFF CACHE BOOL "" FORCE)
    set(PNG_TESTS OFF CACHE BOOL "" FORCE)
    set(PNG_INSTALL OFF CACHE BOOL "" FORCE)
    set(PNG_SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    set(PNG_ZLIB_VERSION "internal" CACHE STRING "" FORCE)
    set(ZLIB_ROOT "${zlib_SOURCE_DIR}" CACHE PATH "" FORCE)
    set(ZLIB_LIBRARY zlib CACHE FILEPATH "" FORCE)
    set(ZLIB_INCLUDE_DIR ${zlib_SOURCE_DIR} CACHE PATH "" FORCE)

    FetchContent_Declare(
            libpng
            GIT_REPOSITORY https://github.com/glennrp/libpng.git
            GIT_TAG v1.6.53
    )
    FetchContent_MakeAvailable(libpng)

    # --- Audio and video backends (Linux) ---
    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5 AND NOT HAMOOPI_PS4)
        hamoopi_desktop_sdl_audio()
    endif()

    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)

    if(HAMOOPI_PS5)
        hamoopi_ps5_declare_sdl()
    else()
        FetchContent_Declare(SDL3
            GIT_REPOSITORY ${HAMOOPI_SDL_GIT_REPOSITORY}
            GIT_TAG ${HAMOOPI_SDL_GIT_TAG}
            GIT_SHALLOW TRUE)
    endif()
    FetchContent_Declare(SDL3_image
            GIT_REPOSITORY https://github.com/libsdl-org/SDL_image.git
            GIT_TAG release-3.4.10
            GIT_SHALLOW TRUE
            GIT_SUBMODULES "")
    FetchContent_Declare(SDL3_mixer
            GIT_REPOSITORY https://github.com/libsdl-org/SDL_mixer.git
            GIT_TAG release-3.2.6
            GIT_SHALLOW TRUE
            GIT_SUBMODULES "")
    FetchContent_Declare(SDL3_ttf
            GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
            GIT_TAG release-3.2.2
            GIT_SHALLOW TRUE
            GIT_SUBMODULES "external/freetype")

    set(SDLIMAGE_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_DEPS_SHARED OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_VENDORED ON CACHE BOOL "" FORCE)
    set(SDLIMAGE_SAMPLES OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_TESTS OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_PNG_LIBPNG OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_AVIF OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_JXL OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_TIF OFF CACHE BOOL "" FORCE)
    set(SDLIMAGE_WEBP OFF CACHE BOOL "" FORCE)

    set(SDLMIXER_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_VENDORED ON CACHE BOOL "" FORCE)
    set(SDLMIXER_TESTS OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_MIDI ON CACHE BOOL "" FORCE)
    set(SDLMIXER_WAVE ON CACHE BOOL "" FORCE)
    set(SDLMIXER_VORBIS_STB ON CACHE BOOL "" FORCE)
    set(SDLMIXER_VORBIS_VORBISFILE OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_FLAC OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_GME OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_MOD OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_MP3 OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_OPUS OFF CACHE BOOL "" FORCE)
    set(SDLMIXER_WAVPACK OFF CACHE BOOL "" FORCE)

    set(SDLTTF_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
    set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
    set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
    set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)

    if(HAMOOPI_PS4)
        hamoopi_ps4_populate_sdl()
        add_subdirectory("${sdl3_SOURCE_DIR}" "${sdl3_BINARY_DIR}")
        FetchContent_MakeAvailable(SDL3_image SDL3_mixer SDL3_ttf)
    else()
        FetchContent_MakeAvailable(SDL3 SDL3_image SDL3_mixer SDL3_ttf)
    endif()

include(cmake/SDL3Mixer.cmake)

if(HAMOOPI_PS5)
    hamoopi_ps5_patch_sdl()
elseif(HAMOOPI_PS4)
    hamoopi_ps4_patch_sdl()
endif()

set(PLATFORM_BACKEND_SRC src/game/sdl/platform_sdl3.c)
include(cmake/Lua.cmake)
add_subdirectory(src/core)

# --- Biblioteca ---
add_library(HAMOOPI_LIB STATIC
        src/game/main.c
        src/game/input.c
        src/game/catalog.c
        src/game/combat.c
        src/game/match_config.c
        src/game/collision.c
        src/game/player.c
        src/game/editor.c
        src/game/scenes/donation.c
        src/game/scenes/intro.c
        src/game/scenes/presentation.c
        src/game/scenes/play.c
        src/game/scenes/stage_select.c
        src/game/scenes/char_select.c
        src/game/scenes/options.c
        src/game/scenes/versus.c
        src/game/scenes/edit.c
        ${PLATFORM_BACKEND_SRC}
        ${PLATFORM_HOST_SRC}
)

# Satellites first: with static archives SDL3 must come after its users.
target_link_libraries(HAMOOPI_LIB PUBLIC
        HAMOOPI_CORE
        HAMOOPI_LUA_CONFIG
        SDL3_image::SDL3_image
        SDL3_mixer::SDL3_mixer
        SDL3_ttf::SDL3_ttf
        SDL3::SDL3
)


if(NINTENDO_SWITCH)
    hamoopi_switch_lib()
endif()

# --- Executável ---
add_executable(HAMOOPI src/game/standalone.c)
set(HAMOOPI_VERSION_DIR "${CMAKE_CURRENT_BINARY_DIR}/version")
set(HAMOOPI_VERSION_FILES "${HAMOOPI_VERSION_DIR}/build_version.h")
if(EMSCRIPTEN)
    list(APPEND HAMOOPI_VERSION_FILES "${HAMOOPI_VERSION_DIR}/shell.html")
endif()
add_custom_target(hamoopi_build_version
    COMMAND "${CMAKE_COMMAND}"
        "-DHAMOOPI_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DHAMOOPI_VERSION_DIR=${HAMOOPI_VERSION_DIR}"
        "-DHAMOOPI_WEB_BUILD=${EMSCRIPTEN}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildVersion.cmake"
    BYPRODUCTS ${HAMOOPI_VERSION_FILES}
    VERBATIM
)
add_dependencies(HAMOOPI_LIB hamoopi_build_version)
target_include_directories(HAMOOPI_LIB PRIVATE "${HAMOOPI_VERSION_DIR}")

if(NOT NINTENDO_SWITCH AND NOT HAMOOPI_PS5 AND NOT HAMOOPI_PS4)
    enable_testing()
    add_subdirectory(tests)
endif()

if(NOT NINTENDO_SWITCH AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5 AND NOT HAMOOPI_PS4)
    add_subdirectory(tools/match-settings)
endif()


if(WIN32)
    target_compile_definitions(HAMOOPI PRIVATE SDL_MAIN_HANDLED)
endif()
hamoopi_macos_frameworks(HAMOOPI)

if(NINTENDO_SWITCH)
    hamoopi_switch_link()
else()
    target_link_libraries(HAMOOPI
            HAMOOPI_LIB
            png_static
            zlibstatic
    )

    if(STEAMDECK)
        hamoopi_steamdeck_link()
    endif()

    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5 AND NOT HAMOOPI_PS4)
        hamoopi_desktop_linux_link()
    endif()

    if(HAMOOPI_PS5)
        hamoopi_ps5_link()
    elseif(HAMOOPI_PS4)
        hamoopi_ps4_link()
    endif()

    if(EMSCRIPTEN)
        hamoopi_wasm_link()
    endif()

    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5 AND NOT HAMOOPI_PS4)
        hamoopi_desktop_install()
    endif()

    install(TARGETS HAMOOPI RUNTIME DESTINATION . COMPONENT HAMOOPI_Runtime)
    install(DIRECTORY data DESTINATION . COMPONENT HAMOOPI_Runtime)
    install(FILES SETUP.lua README.md LICENSE DESTINATION . COMPONENT HAMOOPI_Runtime)
endif()

if(HAMOOPI_LIBRETRO)
    add_subdirectory(platforms/libretro)
endif()
