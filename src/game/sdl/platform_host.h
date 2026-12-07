/* platform_host.h - Per-target host hooks (Switch, Steam Deck, desktop, ...).
 *
 * Exactly one of platform_switch.c / platform_host_default.c / future hosts
 * is compiled into the binary. platform_sdl3.c stays target-agnostic.
 */

#ifndef PLATFORM_HOST_H
#define PLATFORM_HOST_H

#include <stddef.h>
#include <stdint.h>

/* Before SDL_Init (mount RomFS, etc.). 0 = ok, -1 = fatal. */
int platform_host_pre_sdl_init(void);

/* Host-specific SDL hints (render driver preference, etc.). */
void platform_host_set_sdl_hints(void);

/* Extra SDL_Init flags beyond VIDEO|TIMER. */
uint32_t platform_host_extra_sdl_init_flags(void);

/* After SDL_Init and key mapping (open joysticks, etc.). */
void platform_host_post_sdl_init(void);

/* Fill asset/config base path. Return 1 if set; 0 = use SDL_GetBasePath. */
int platform_host_resolve_base_path(char *out, size_t out_sz);

/* Extra absolute-path prefixes (romfs:, sdmc:, ...). */
int platform_host_path_is_absolute(const char *path);

/* Adjust window mode/size before SDL_CreateWindow. */
void platform_host_adjust_gfx_mode(int *mode, int *width, int *height);

/* Override display settings after reading SETUP.lua (main). */
void platform_host_apply_display_defaults(int *width, int *height, int *fullscreen);

/* Extra SDL window flags (beyond SDL_WINDOW_SHOWN). */
uint32_t platform_host_window_flags(void);

/* Cap software buffer sizes (0 = use engine defaults). */
void platform_host_clamp_buffer_size(int *width, int *height);

/* 1 = create renderer with PRESENTVSYNC. */
int platform_host_prefer_vsync(void);

/* 1 = also use SDL_Delay frame limiter in main loop.
 * Return 0 when vsync already paces frames (avoids double-wait). */
int platform_host_software_fps_limit(void);

/* Optional gameplay defaults after config load (e.g. disable zoom). */
void platform_host_apply_game_defaults(int *draw_shadows, int *zoom);

/* 1 = draw drop-shadow menu text (extra TTF passes). */
int platform_host_menu_text_shadows(void);

/* 1 = composite the stage on the GPU. Switch stays on the software path. */
int platform_host_stage_gpu(void);

/* 1 = copy the logical frame straight into the window surface. */
int platform_host_direct_present(void);

/* Display a 640x480 ARGB frame. Return 1 if this host presented it.
   pitch is the source row stride in bytes. */
int platform_host_present_frame(const void *pixels, int pitch, int width, int height);

/* Wait until a previous present has finished reading the window. */
void platform_host_finish_frame(void);

/* Per-frame: return 0 to quit (e.g. applet exit on Switch). */
int platform_host_should_continue(void);

/* One line for the host boot log. Ignored when the host has nowhere to write. */
void platform_host_log(const char *text);

/* 1 = *mixer_out is a MIX_Mixer the host plays itself.
   0 = the caller opens an SDL playback device. */
int platform_host_open_mixer(void **mixer_out);

#endif /* PLATFORM_HOST_H */
