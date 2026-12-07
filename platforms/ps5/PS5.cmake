# PlayStation 5 host, SDL fetch, SDL patches, and native-title link.
# The root CMakeLists.txt includes this file and calls the macros below.

macro(hamoopi_ps5_host)
    set(PLATFORM_HOST_SRC platforms/ps5/src/platform_ps5.c)
    # Use the port's native software framebuffer without external GL packages.
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
endmacro()

macro(hamoopi_ps5_declare_sdl)
        FetchContent_Declare(SDL3
            URL https://codeload.github.com/OpenAGC/SDL3/tar.gz/37ff89ab9233e49a39b362b2023cab64520d9cca
            URL_HASH SHA256=d8296a8967f92f5e263151b54c2a33da084a7b8d7b423b8bddf6f6e51946d574
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endmacro()

function(hamoopi_ps5_patch_sdl)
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
            # The drawer file already ends with the newline of its end marker.
            # Replacing that same newline, then leaving one blank line, keeps a
            # later configure from inserting another blank line every time.
            string(LENGTH "${_ps5_tile_draw}" _ps5_tile_draw_len)
            if(_ps5_tile_draw_len GREATER 0)
                math(EXPR _ps5_tile_draw_last "${_ps5_tile_draw_len} - 1")
                string(SUBSTRING "${_ps5_tile_draw}" ${_ps5_tile_draw_last} 1 _ps5_tile_draw_tail)
                string(SUBSTRING "${_ps5_tile_suffix}" 0 1 _ps5_tile_suffix_head)
                if(_ps5_tile_draw_tail STREQUAL "\n" AND _ps5_tile_suffix_head STREQUAL "\n")
                    string(SUBSTRING "${_ps5_tile_suffix}" 1 -1 _ps5_tile_suffix)
                    string(SUBSTRING "${_ps5_tile_suffix}" 0 2 _ps5_tile_gap)
                    while(_ps5_tile_gap STREQUAL "\n\n")
                        string(SUBSTRING "${_ps5_tile_suffix}" 1 -1 _ps5_tile_suffix)
                        string(SUBSTRING "${_ps5_tile_suffix}" 0 2 _ps5_tile_gap)
                    endwhile()
                endif()
            endif()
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
endfunction()

macro(hamoopi_ps5_link)
        set_target_properties(HAMOOPI PROPERTIES SUFFIX ".elf")
        include(${CMAKE_SOURCE_DIR}/platforms/ps5/PS5NativeTitle.cmake)
endmacro()
