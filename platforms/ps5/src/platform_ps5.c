#include "game/sdl/platform_host.h"
#include "game/sdl/platform.h"

#include <SDL3/SDL.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern int sceKernelDebugOutText(int channel, const char *text);

/* The native heap turns this on after SDL has opened the display. */
__attribute__((weak)) void ps5_native_heap_enable(void) {}

/* The native title replaces this with the file logger. The payload keeps
   the kernel line. */
__attribute__((weak)) void ps5_log_write(const char *message) {
    if (!message) {
        return;
    }
    sceKernelDebugOutText(0, message);
    sceKernelDebugOutText(0, "\n");
}

static void ps5_log(const char *text) {
    ps5_log_write(text);
}

static int ps5_readable(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    close(fd);
    return 1;
}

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
    ps5_native_heap_enable();
}

int platform_host_resolve_base_path(char *out, size_t out_sz) {
    static const char *fallbacks[] = {
        "/data/homebrew/PPSA80211/",
        "/mnt/usb0/homebrew/PPSA80211/",
        "/mnt/usb1/homebrew/PPSA80211/",
    };
    char setup[512];
    const char *base = SDL_GetBasePath();

    /* A native title reads its folder as /app0. access() answers EPERM there
       even when open() succeeds, so the probe has to open the file. */
    if (ps5_readable("/app0/SETUP.lua")) {
        (void)chdir("/app0");
        if (out_sz > sizeof("/app0/")) {
            snprintf(out, out_sz, "/app0/");
            return 1;
        }
    }

    if (base && base[0]) {
        int length = snprintf(setup, sizeof(setup), "%sSETUP.lua", base);
        if (length >= 0 && (size_t)length < sizeof(setup) && ps5_readable(setup) &&
            strlen(base) < out_sz) {
            snprintf(out, out_sz, "%s", base);
            return 1;
        }
    }

    for (size_t i = 0; i < sizeof(fallbacks) / sizeof(fallbacks[0]); i++) {
        int length = snprintf(setup, sizeof(setup), "%sSETUP.lua", fallbacks[i]);
        if (length >= 0 && (size_t)length < sizeof(setup) && ps5_readable(setup) &&
            strlen(fallbacks[i]) < out_sz) {
            snprintf(out, out_sz, "%s", fallbacks[i]);
            return 1;
        }
    }
    ps5_log("hamoopi: SETUP.lua not found");
    return 0;
}

int platform_host_path_is_absolute(const char *path) {
    return path && path[0] == '/';
}

void platform_host_adjust_gfx_mode(int *mode, int *width, int *height) {
    /* The software renderer stays at the logical 640x480 frame. The scanout
       scales that 2x into a 1280x960 picture. */
    *mode = PGFX_AUTODETECT_WINDOWED;
    *width = 640;
    *height = 480;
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
    /* Zoom stretch_blits the camera every fight frame, and each new shadow
       walks the sprite. Both keep the software frame off 60. */
    if (draw_shadows) {
        *draw_shadows = 0;
    }
    if (zoom) {
        *zoom = 0;
    }
}

int platform_host_menu_text_shadows(void) {
    return 1;
}

int platform_host_stage_gpu(void) {
    return 0;
}

int platform_host_direct_present(void) {
    return 1;
}

int platform_host_present_frame(const void *pixels, int pitch, int width, int height) {
    (void)pixels;
    (void)pitch;
    (void)width;
    (void)height;
    return 0;
}

/* Defined in the PS5 video driver. Joins the scanout thread before the
   next frame overwrites the window it is still reading. */
__attribute__((visibility("default"))) void HAMOOPI_PS5_FinishPresent(void);

void platform_host_finish_frame(void) {
    HAMOOPI_PS5_FinishPresent();
}

int platform_host_should_continue(void) {
    return 1;
}

void platform_host_log(const char *text) {
    (void)text;
}

int platform_host_open_mixer(void **mixer_out) {
    (void)mixer_out;
    return 0;
}
