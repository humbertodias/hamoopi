#include "game/sdl/platform_host.h"
#include "game/sdl/platform.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <unistd.h>

int platform_host_pre_sdl_init(void) {
    return 0;
}

void platform_host_set_sdl_hints(void) {
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
}

uint32_t platform_host_extra_sdl_init_flags(void) {
    return 0;
}

void platform_host_post_sdl_init(void) {
}

int platform_host_resolve_base_path(char *out, size_t out_sz) {
    static const char fallback[] = "/data/homebrew/PPSA80211/";
    const char *base = SDL_GetBasePath();
    char setup[512];

    if (base) {
        int length = snprintf(setup, sizeof(setup), "%sSETUP.lua", base);
        if (length >= 0 && (size_t)length < sizeof(setup) && access(setup, R_OK) == 0) {
            return 0;
        }
    }
    if (out_sz >= sizeof(fallback)) {
        snprintf(out, out_sz, "%s", fallback);
        return 1;
    }
    return 0;
}

int platform_host_path_is_absolute(const char *path) {
    return path && path[0] == '/';
}

void platform_host_adjust_gfx_mode(int *mode, int *width, int *height) {
    /* The PS5 SDL driver centers its software framebuffer in 1920x1080. */
    *mode = PGFX_AUTODETECT_WINDOWED;
    *width = 1440;
    *height = 1080;
}

void platform_host_apply_display_defaults(int *width, int *height, int *fullscreen) {
    *width = 640;
    *height = 480;
    *fullscreen = 1;
}

uint32_t platform_host_window_flags(void) {
    return 0;
}

void platform_host_clamp_buffer_size(int *width, int *height) {
    (void)width;
    (void)height;
}

int platform_host_prefer_vsync(void) {
    return 0;
}

int platform_host_software_fps_limit(void) {
    return 1;
}

void platform_host_apply_game_defaults(int *draw_shadows, int *zoom) {
    (void)draw_shadows;
    (void)zoom;
}

int platform_host_menu_text_shadows(void) {
    return 1;
}

int platform_host_stage_gpu(void) {
    return 0;
}

int platform_host_should_continue(void) {
    return 1;
}
