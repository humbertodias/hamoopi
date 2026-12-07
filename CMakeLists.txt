cmake_minimum_required(VERSION 3.16)
project(HAMOOPI C)
set(EXECUTABLE_NAME "HAMOOPI")
set(ICON_NAME "hamoopi")

option(STEAMDECK "Build specifically for Steam Deck (SteamOS)" OFF)
option(NINTENDO_SWITCH "Build for Nintendo Switch homebrew (devkitPro)" OFF)
option(HAMOOPI_PS5 "Build for PlayStation 5 homebrew" OFF)

if(PS5 AND PROSPERO)
    set(HAMOOPI_PS5 ON)
elseif(HAMOOPI_PS5)
    message(FATAL_ERROR "HAMOOPI_PS5 requires the PS5 payload SDK's prospero.cmake toolchain")
endif()
if(HAMOOPI_PS5 AND (NINTENDO_SWITCH OR SWITCH OR STEAMDECK OR EMSCRIPTEN))
    message(FATAL_ERROR "The PS5 build cannot be combined with another platform target")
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
        "NINTENDO_SWITCH=ON requires -DCMAKE_TOOLCHAIN_FILE=cmake/DevkitA64Libnx.cmake "
        "(and DEVKITPRO in the environment, e.g. Docker image devkitpro/devkita64)")
endif()

# --- Global static configuration ---
set(BUILD_SHARED_LIBS OFF)
if(NOT HAMOOPI_PS5)
    set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
endif()
set(CMAKE_FIND_FRAMEWORK NEVER)
set(CMAKE_FIND_APPBUNDLE NEVER)

# --- Steam Deck global flags ---
if(STEAMDECK)
    message(STATUS "Configuring build for Steam Deck")

    set(CMAKE_C_STANDARD 99)
    set(CMAKE_BUILD_TYPE Release)

    # Steam Deck CPU (Zen 2)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -march=znver2 -mtune=znver2 -fno-plt")

    # Nunca gerar binário totalmente estático
    set(CMAKE_EXE_LINKER_FLAGS "")

    add_compile_definitions(STEAMDECK LINUX)
endif()

if(NINTENDO_SWITCH OR EMSCRIPTEN)
    file(GLOB_RECURSE HAMOOPI_LUA_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/data/*.lua")
    list(APPEND HAMOOPI_LUA_FILES "${CMAKE_SOURCE_DIR}/SETUP.lua")
    set(HAMOOPI_LUA_MANIFEST "${CMAKE_BINARY_DIR}/lua-files.txt")
    file(GENERATE OUTPUT "${HAMOOPI_LUA_MANIFEST}" CONTENT "${HAMOOPI_LUA_FILES}\n")
    set(HAMOOPI_LUA_PACKAGE_DEPS ${HAMOOPI_LUA_FILES} "${HAMOOPI_LUA_MANIFEST}")
endif()

# --- Nintendo Switch host (SDL itself is fetched below, same as desktop) ---
if(NINTENDO_SWITCH)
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
elseif(HAMOOPI_PS5)
    set(PLATFORM_HOST_SRC platforms/ps5/src/platform_ps5.c)
    # Use the port's native software framebuffer without external GL packages.
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
else()
    set(PLATFORM_HOST_SRC src/game/sdl/platform_host_default.c)
    set(HAMOOPI_SDL_GIT_REPOSITORY https://github.com/libsdl-org/SDL.git)
    set(HAMOOPI_SDL_GIT_TAG release-3.4.22)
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
    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5)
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
    endif()

    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)

    if(HAMOOPI_PS5)
        FetchContent_Declare(SDL3
            URL https://codeload.github.com/OpenAGC/SDL3/tar.gz/37ff89ab9233e49a39b362b2023cab64520d9cca
            URL_HASH SHA256=d8296a8967f92f5e263151b54c2a33da084a7b8d7b423b8bddf6f6e51946d574
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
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

    FetchContent_MakeAvailable(SDL3 SDL3_image SDL3_mixer SDL3_ttf)

    if(HAMOOPI_PS5 AND EXISTS "${sdl3_SOURCE_DIR}/src/events/SDL_mouse.c")
        file(READ "${sdl3_SOURCE_DIR}/src/events/SDL_mouse.c" _ps5_mouse_src)
        string(FIND "${_ps5_mouse_src}" "hamoopi: skip cursor" _ps5_mouse_patched)
        if(_ps5_mouse_patched EQUAL -1)
            string(REPLACE
                "void SDL_PostInitMouse(void)\n{\n    SDL_Mouse *mouse = SDL_GetMouse();"
                "void SDL_PostInitMouse(void)\n{\n    /* hamoopi: skip cursor\n       The 1x1 dummy cursor does not return on a native title. */\n    return;\n    SDL_Mouse *mouse = SDL_GetMouse();"
                _ps5_mouse_src "${_ps5_mouse_src}")
            file(WRITE "${sdl3_SOURCE_DIR}/src/events/SDL_mouse.c" "${_ps5_mouse_src}")
        endif()
    endif()

    if(HAMOOPI_PS5 AND EXISTS "${sdl3_SOURCE_DIR}/src/joystick/SDL_gamepad.c")
        file(READ "${sdl3_SOURCE_DIR}/src/joystick/SDL_gamepad.c" _ps5_pad_src)
        string(FIND "${_ps5_pad_src}" "hamoopi: gamepad db skip" _ps5_pad_patched)
        if(_ps5_pad_patched EQUAL -1)
            string(REPLACE
                "    char szGamepadMapPath[1024];\n    int i = 0;\n    const char *pMappingString = NULL;\n\n    SDL_AssertJoysticksLocked();\n\n    PushMappingChangeTracking();\n\n    pMappingString = s_GamepadMappings[i];\n    while (pMappingString) {\n        SDL_PrivateAddGamepadMapping(pMappingString, SDL_GAMEPAD_MAPPING_PRIORITY_DEFAULT);\n\n        i++;\n        pMappingString = s_GamepadMappings[i];\n    }"
                "    char szGamepadMapPath[1024];\n\n    SDL_AssertJoysticksLocked();\n\n    PushMappingChangeTracking();\n\n    /* hamoopi: gamepad db skip\n       The PS5 pad driver supplies its own mapping. Parsing the community\n       database allocates hundreds of entries and does not return here. */\n    (void)s_GamepadMappings;"
                _ps5_pad_src "${_ps5_pad_src}")
            file(WRITE "${sdl3_SOURCE_DIR}/src/joystick/SDL_gamepad.c" "${_ps5_pad_src}")
        endif()
    endif()

    if(HAMOOPI_PS5 AND EXISTS "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c")
        file(READ "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c" _ps5_vid_src)
        string(FIND "${_ps5_vid_src}" "hamoopi: tiles" _ps5_vid_patched)
        string(FIND "${_ps5_vid_src}" "immintrin.h" _ps5_sse_patched)
        if(_ps5_sse_patched EQUAL -1)
            string(REPLACE
                "#include <pthread.h>"
                "#include <immintrin.h>\n#include <pthread.h>"
                _ps5_vid_src "${_ps5_vid_src}")
            file(WRITE "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c" "${_ps5_vid_src}")
        endif()
        if(_ps5_vid_patched EQUAL -1)
            file(READ "${CMAKE_CURRENT_SOURCE_DIR}/platforms/ps5/sdl/ps5_tile_draw.inc" _ps5_tile_draw)
            string(REPLACE
                "static void *PS5_DrawTileThread(void *arg)\n{\n    const PS5_DrawChunk *chunk = (const PS5_DrawChunk *)arg;\n    for (size_t index = chunk->src_start; index < chunk->src_end; ++index) {\n        const int x = (int)(index % (size_t)chunk->frame_width);\n        const int y = (int)(index / (size_t)chunk->frame_width);\n        const int tx = x / PS5_TILE_WIDTH;\n        const int ty = y / PS5_TILE_HEIGHT;\n        const int tile = PS5_TILE_SIZE * (tx + ty * (chunk->frame_width / PS5_TILE_WIDTH));\n        chunk->dst[tile + PS5_tilemap[y % PS5_TILE_HEIGHT][x % PS5_TILE_WIDTH]] = chunk->src[index];\n    }\n    return NULL;\n}\n\nstatic void PS5_DrawPixelsAsTiles(uint32_t *src, uint32_t *dst, int width, int height)\n{\n    const size_t pixels = (size_t)width * (size_t)height;\n    const size_t chunk_size = pixels / PS5_THREAD_COUNT;\n    PS5_DrawChunk chunks[PS5_THREAD_COUNT];\n    pthread_t threads[PS5_THREAD_COUNT];\n    int started = 0;\n\n    for (int i = 0; i < PS5_THREAD_COUNT; ++i) {\n        chunks[i].src = src;\n        chunks[i].dst = dst;\n        chunks[i].frame_width = width;\n        chunks[i].frame_height = height;\n        chunks[i].src_start = (size_t)i * chunk_size;\n        chunks[i].src_end = (i == PS5_THREAD_COUNT - 1) ? pixels : (size_t)(i + 1) * chunk_size;\n        if (pthread_create(&threads[i], NULL, PS5_DrawTileThread, &chunks[i]) != 0) {\n            break;\n        }\n        ++started;\n    }\n    for (int i = 0; i < started; ++i) {\n        pthread_join(threads[i], NULL);\n    }\n    if (started != PS5_THREAD_COUNT) {\n        /* A partial launch is not safe to present; finish synchronously. */\n        for (size_t index = 0; index < pixels; ++index) {\n            const int x = (int)(index % (size_t)width);\n            const int y = (int)(index / (size_t)width);\n            const int tile = PS5_TILE_SIZE * ((x / PS5_TILE_WIDTH) +\n                                              (y / PS5_TILE_HEIGHT) * (width / PS5_TILE_WIDTH));\n            dst[tile + PS5_tilemap[y % PS5_TILE_HEIGHT][x % PS5_TILE_WIDTH]] = src[index];\n        }\n    }\n}"
                "${_ps5_tile_draw}"
                _ps5_vid_src "${_ps5_vid_src}")
            string(REPLACE
                "    SDL_FillSurfaceRect(device_data->surface, NULL, 0);\n    destination.x = (device_data->surface->w - surface->w) / 2;\n    destination.y = (device_data->surface->h - surface->h) / 2;\n    destination.w = surface->w;\n    destination.h = surface->h;\n    if (!SDL_BlitSurface(surface, NULL, device_data->surface, &destination)) {\n        return false;\n    }\n    PS5_DrawPixelsAsTiles((uint32_t *)device_data->surface->pixels,\n                          (uint32_t *)device_data->vbuf[index].data,\n                          device_data->surface->w, device_data->surface->h);"
                "    if (surface->w == 640 && surface->h == 480 &&\n        device_data->surface->w == 1920 && device_data->surface->h == 1080) {\n        PS5_DrawGameTiles((const uint32_t *)surface->pixels, surface->pitch / 4,\n                          (uint32_t *)device_data->vbuf[index].data);\n    } else {\n        SDL_FillSurfaceRect(device_data->surface, NULL, 0);\n        destination.x = (device_data->surface->w - surface->w) / 2;\n        destination.y = (device_data->surface->h - surface->h) / 2;\n        destination.w = surface->w;\n        destination.h = surface->h;\n        if (!SDL_BlitSurface(surface, NULL, device_data->surface, &destination)) {\n            return false;\n        }\n        PS5_DrawPixelsAsTiles((const uint32_t *)device_data->surface->pixels,\n                              device_data->surface->pitch / 4,\n                              (uint32_t *)device_data->vbuf[index].data,\n                              device_data->surface->w, device_data->surface->h);\n    }"
                _ps5_vid_src "${_ps5_vid_src}")
            file(WRITE "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c" "${_ps5_vid_src}")
        endif()
    endif()


    if(HAMOOPI_PS5 AND EXISTS "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.h")
        file(READ "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.h" _ps5_hdr_src)
        string(FIND "${_ps5_hdr_src}" "sceKernelUsleep" _ps5_usleep_patched)
        if(_ps5_usleep_patched EQUAL -1)
            string(REPLACE
                "int sceKernelCreateEqueue"
                "int sceKernelUsleep(unsigned int microseconds);\nint sceKernelCreateEqueue"
                _ps5_hdr_src "${_ps5_hdr_src}")
            file(WRITE "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.h" "${_ps5_hdr_src}")
        endif()
    endif()

    # Keep the fetched SDL video source on the tile drawer in platforms/ps5/sdl.
    # A configure that already applied the first patch must still pick up a
    # newer drawer, and must wait for the previous flip before the next one.
    if(HAMOOPI_PS5 AND EXISTS "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c")
        file(READ "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c" _ps5_vid_now)
        set(_ps5_vid_before "${_ps5_vid_now}")
        file(READ "${CMAKE_CURRENT_SOURCE_DIR}/platforms/ps5/sdl/ps5_tile_draw.inc" _ps5_tile_draw)
        string(FIND "${_ps5_vid_now}" "/* hamoopi: tile draw begin */" _ps5_tile_begin)
        string(FIND "${_ps5_vid_now}" "/* hamoopi: tile draw end */" _ps5_tile_end)
        if(NOT _ps5_tile_begin EQUAL -1 AND NOT _ps5_tile_end EQUAL -1 AND _ps5_tile_end GREATER _ps5_tile_begin)
            string(LENGTH "/* hamoopi: tile draw end */" _ps5_tile_end_len)
            math(EXPR _ps5_tile_after "${_ps5_tile_end} + ${_ps5_tile_end_len}")
            string(SUBSTRING "${_ps5_vid_now}" 0 ${_ps5_tile_begin} _ps5_tile_prefix)
            string(SUBSTRING "${_ps5_vid_now}" ${_ps5_tile_after} -1 _ps5_tile_suffix)
            set(_ps5_vid_now "${_ps5_tile_prefix}${_ps5_tile_draw}${_ps5_tile_suffix}")
        endif()
        string(FIND "${_ps5_vid_now}" "hamoopi: flip overlap" _ps5_flip_patched)
        if(_ps5_flip_patched EQUAL -1)
            string(REPLACE
                "    if (!PS5_EnsurePresentation(_this)) {\n        return false;\n    }\n    if (surface->w == 640 && surface->h == 480 &&"
                "    if (!PS5_EnsurePresentation(_this)) {\n        return false;\n    }\n    /* hamoopi: flip overlap\n       The flip queue holds one request. Waiting after SubmitFlip stalls the\n       next frame until vblank. Wait here, before the back buffer is reused,\n       so game logic runs while the previous frame stays on screen. */\n    if (ps5_flip_pending) {\n        if (sceKernelWaitEqueue(device_data->evt_queue, &event, 1, &count, &timeout) != 0) {\n            return SDL_SetError(\"sceKernelWaitEqueue failed\") == 0;\n        }\n        ps5_flip_pending = 0;\n    }\n    if (surface->w == 640 && surface->h == 480 &&"
                _ps5_vid_now "${_ps5_vid_now}")
            string(REPLACE
                "    if (sceVideoOutSubmitFlip(device_data->handle, index, 1, device_data->frame_id) != 0) {\n        return SDL_SetError(\"sceVideoOutSubmitFlip failed\") == 0;\n    }\n    if (sceKernelWaitEqueue(device_data->evt_queue, &event, 1, &count, &timeout) != 0) {\n        return SDL_SetError(\"sceKernelWaitEqueue failed\") == 0;\n    }\n    ++device_data->frame_id;"
                "    if (sceVideoOutSubmitFlip(device_data->handle, index, 1, device_data->frame_id) != 0) {\n        return SDL_SetError(\"sceVideoOutSubmitFlip failed\") == 0;\n    }\n    ps5_flip_pending = 1;\n    ++device_data->frame_id;"
                _ps5_vid_now "${_ps5_vid_now}")
        endif()
        string(FIND "${_ps5_vid_now}" "hamoopi: present async" _ps5_async_patched)
        if(_ps5_async_patched EQUAL -1)
            string(REPLACE
                "    /* hamoopi: flip overlap\n       The flip queue holds one request. Waiting after SubmitFlip stalls the\n       next frame until vblank. Wait here, before the back buffer is reused,\n       so game logic runs while the previous frame stays on screen. */\n    if (ps5_flip_pending) {\n        if (sceKernelWaitEqueue(device_data->evt_queue, &event, 1, &count, &timeout) != 0) {\n            return SDL_SetError(\"sceKernelWaitEqueue failed\") == 0;\n        }\n        ps5_flip_pending = 0;\n    }\n    if (surface->w == 640 && surface->h == 480 &&\n        device_data->surface->w == 1920 && device_data->surface->h == 1080) {\n        PS5_DrawGameTiles((const uint32_t *)surface->pixels, surface->pitch / 4,\n                          (uint32_t *)device_data->vbuf[index].data);\n    } else {"
                "    if (surface->w == 640 && surface->h == 480 &&\n        device_data->surface->w == 1920 && device_data->surface->h == 1080) {\n        /* hamoopi: present async\n           Expand, scanout copy, and the flip wait run off the game thread\n           so the next frame's logic overlaps this scanout. */\n        if (!PS5_KickGamePresent(device_data, (const uint32_t *)surface->pixels,\n                                 surface->pitch / 4, index)) {\n            return SDL_SetError(\"PS5 present failed\") == 0;\n        }\n        return true;\n    }\n    /* hamoopi: flip overlap\n       The flip queue holds one request. Waiting after SubmitFlip stalls the\n       next frame until vblank. Wait here, before the back buffer is reused,\n       so game logic runs while the previous frame stays on screen. */\n    if (ps5_flip_pending) {\n        if (sceKernelWaitEqueue(device_data->evt_queue, &event, 1, &count, &timeout) != 0) {\n            return SDL_SetError(\"sceKernelWaitEqueue failed\") == 0;\n        }\n        ps5_flip_pending = 0;\n    }\n    {"
                _ps5_vid_now "${_ps5_vid_now}")
        endif()
        if(NOT _ps5_vid_now STREQUAL _ps5_vid_before)
            file(WRITE "${sdl3_SOURCE_DIR}/src/video/ps5/SDL_ps5video.c" "${_ps5_vid_now}")
        endif()
    endif()

    if(HAMOOPI_PS5 AND EXISTS "${sdl3_SOURCE_DIR}/src/video/SDL_blit.c")
        file(READ "${sdl3_SOURCE_DIR}/src/video/SDL_blit.c" _ps5_blit_src)
        string(FIND "${_ps5_blit_src}" "hamoopi: blit missing" _ps5_blit_patched)
        if(_ps5_blit_patched EQUAL -1)
            string(REPLACE
                "        RunBlit = (SDL_BlitFunc)src->map.data;\n\n        // Run the actual software blit\n        RunBlit(info);"
                "        RunBlit = (SDL_BlitFunc)src->map.data;\n\n        /* hamoopi: blit missing\n           A missing blitter used to call address 0, which the shell reports\n           as SYSTEM_XO_VIOLATION. */\n        if (!RunBlit) {\n            okay = false;\n        } else {\n            RunBlit(info);\n        }"
                _ps5_blit_src "${_ps5_blit_src}")
            file(WRITE "${sdl3_SOURCE_DIR}/src/video/SDL_blit.c" "${_ps5_blit_src}")
        endif()
    endif()

set(PLATFORM_BACKEND_SRC src/game/sdl/platform_sdl3.c)
include(cmake/Lua.cmake)
add_subdirectory(src/core)

# --- Biblioteca ---
add_library(HAMOOPI_LIB STATIC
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
    target_include_directories(HAMOOPI_LIB PRIVATE
            ${LIBNX}/include
            ${PORTLIBS}/include
    )
endif()

# --- Executável ---
add_executable(HAMOOPI src/game/main.c)

if(NOT NINTENDO_SWITCH AND NOT HAMOOPI_PS5)
    enable_testing()
    add_subdirectory(tests)
endif()

if(NOT NINTENDO_SWITCH AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5)
    add_subdirectory(tools/match-settings)
endif()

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

if(NINTENDO_SWITCH)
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
else()
    target_link_libraries(HAMOOPI
            HAMOOPI_LIB
            png_static
            zlibstatic
    )

    if(STEAMDECK)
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
    endif()

    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5)
        target_link_libraries(HAMOOPI
                asound
        )
    endif()

    if(HAMOOPI_PS5)
        set_target_properties(HAMOOPI PROPERTIES SUFFIX ".elf")
        include(${CMAKE_SOURCE_DIR}/platforms/ps5/PS5NativeTitle.cmake)
    endif()

    if(EMSCRIPTEN)
        # Output HAMOOPI.html/.js/.wasm/.data. The game loop is a plain while();
        # ASYNCIFY lets SDL_Delay and each present yield back to the browser.
        set_target_properties(HAMOOPI PROPERTIES SUFFIX ".html")
        target_link_options(HAMOOPI PRIVATE
                -sASYNCIFY
                -sASYNCIFY_STACK_SIZE=65536
                -sSTACK_SIZE=1048576
                -sALLOW_MEMORY_GROWTH=1
                -sINITIAL_MEMORY=134217728
                "--preload-file=${CMAKE_SOURCE_DIR}/data@/data"
                "--preload-file=${CMAKE_SOURCE_DIR}/SETUP.lua@/SETUP.lua"
                "--shell-file=${CMAKE_SOURCE_DIR}/platforms/wasm/shell.html"
        )
        set_property(TARGET HAMOOPI APPEND PROPERTY LINK_DEPENDS
                "${CMAKE_SOURCE_DIR}/platforms/wasm/shell.html" ${HAMOOPI_LUA_PACKAGE_DEPS})
    endif()

    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT HAMOOPI_PS5)
        install(FILES data/system/hamoopi_logo.png DESTINATION .)
        install(FILES ${CMAKE_BINARY_DIR}/hamoopi.desktop DESTINATION .)
        configure_file(
                ${CMAKE_SOURCE_DIR}/platforms/desktop/hamoopi.desktop.in
                ${CMAKE_BINARY_DIR}/hamoopi.desktop
                @ONLY
        )
    endif()

    install(TARGETS HAMOOPI RUNTIME DESTINATION . COMPONENT HAMOOPI_Runtime)
    install(DIRECTORY data DESTINATION . COMPONENT HAMOOPI_Runtime)
    install(FILES SETUP.lua README.md LICENSE DESTINATION . COMPONENT HAMOOPI_Runtime)
endif()
