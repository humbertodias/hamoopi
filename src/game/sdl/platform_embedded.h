#ifndef HAMOOPI_PLATFORM_EMBEDDED_H
#define HAMOOPI_PLATFORM_EMBEDDED_H

#include <stddef.h>
#include <stdint.h>

enum PlatformPadButton {
    PLATFORM_PAD_UP,
    PLATFORM_PAD_DOWN,
    PLATFORM_PAD_LEFT,
    PLATFORM_PAD_RIGHT,
    PLATFORM_PAD_BT1,
    PLATFORM_PAD_BT2,
    PLATFORM_PAD_BT3,
    PLATFORM_PAD_BT4,
    PLATFORM_PAD_BT5,
    PLATFORM_PAD_BT6,
    PLATFORM_PAD_SELECT,
    PLATFORM_PAD_START,
    PLATFORM_PAD_L2,
    PLATFORM_PAD_R2,
    PLATFORM_PAD_L3,
    PLATFORM_PAD_R3,
    PLATFORM_PAD_BUTTON_COUNT
};

enum { PLATFORM_PAD_COUNT = 2, PLATFORM_AUDIO_RATE = 44100 };

typedef void (*PlatformVideoCallback)(const void *pixels, unsigned width,
                                      unsigned height, size_t pitch);

/* Configure before game_initialize(). Assets are resolved under asset_root. */
int platform_embed(const char *asset_root, PlatformVideoCallback video);
/* function_keys bit 0 is F1 through bit 11 for F12, already translated by the host. */
void platform_embedded_input(const uint16_t buttons[PLATFORM_PAD_COUNT], uint16_t function_keys);
void platform_embedded_audio(int16_t *stereo, size_t frames);
void platform_embedded_stop(void);
void platform_unembed(void);

#endif
