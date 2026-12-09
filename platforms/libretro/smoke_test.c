#include "libretro.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static const char *system_path;
static unsigned buttons[2];
static unsigned queried_ports;
static unsigned poll_count, video_count, audio_count, audible_count;
static uint32_t frame_hash;
static bool supports_no_game;

static bool environment_cb(unsigned command, void *data) {
    switch (command) {
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
        supports_no_game = *(const bool *)data;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char **)data = system_path;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        return true;
    case RETRO_ENVIRONMENT_SHUTDOWN:
        CHECK(false);
        return true;
    default:
        return false;
    }
}

static void poll_cb(void) {
    poll_count++;
}

static unsigned held_key;
static unsigned bright_row;

static int16_t input_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (device == RETRO_DEVICE_KEYBOARD) {
        CHECK(port == 0 && index == 0);
        return id == held_key;
    }
    CHECK(port < 2 && device == RETRO_DEVICE_JOYPAD && index == 0 && id < 16);
    queried_ports |= 1u << port;
    return (buttons[port] & (1u << id)) != 0;
}

static void video_cb(const void *pixels, unsigned width, unsigned height, size_t pitch) {
    CHECK(pixels && width == 640 && height == 480 && pitch >= width * sizeof(uint32_t));
    const uint8_t *buffer = pixels;
    frame_hash = 2166136261u;
    for (unsigned y = 0; y < height; y += 4) {
        const uint32_t *row = (const uint32_t *)(buffer + y * pitch);
        for (unsigned x = 0; x < width; x += 4) {
            frame_hash = (frame_hash ^ (row[x] & 0xffffffu)) * 16777619u;
        }
    }
    const uint32_t *debug_row = (const uint32_t *)(buffer + 150 * pitch);
    bright_row = 0;
    for (unsigned x = 220; x < 420; x++) {
        uint32_t pixel = debug_row[x] & 0xffffffu;
        if ((pixel & 0xffu) > 220 && ((pixel >> 8) & 0xffu) > 220 && ((pixel >> 16) & 0xffu) > 220) {
            bright_row++;
        }
    }
    video_count++;
}

static size_t audio_cb(const int16_t *stereo, size_t frames) {
    CHECK(stereo && frames == 735);
    for (size_t sample = 0; sample < frames * 2; sample++) {
        if (stereo[sample] != 0) {
            audible_count++;
            break;
        }
    }
    audio_count++;
    return frames;
}

static void run(unsigned frames, unsigned player_one, unsigned player_two) {
    buttons[0] = player_one;
    buttons[1] = player_two;
    for (unsigned frame = 0; frame < frames; frame++) {
        const unsigned expected = poll_count + 1;
        retro_run();
        CHECK(poll_count == expected && video_count == expected && audio_count == expected);
    }
}

static void tap(unsigned player, unsigned button) {
    const unsigned mask = 1u << button;
    run(1, player == 0 ? mask : 0, player == 1 ? mask : 0);
    run(20, 0, 0);
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    system_path = argv[1];
    retro_set_environment(environment_cb);
    retro_set_input_poll(poll_cb);
    retro_set_input_state(input_cb);
    retro_set_video_refresh(video_cb);
    retro_set_audio_sample_batch(audio_cb);
    retro_init();
    CHECK(retro_api_version() == RETRO_API_VERSION && supports_no_game);

    struct retro_system_av_info av;
    retro_get_system_av_info(&av);
    CHECK(av.timing.fps == 60 && av.timing.sample_rate == 44100);
    CHECK(retro_load_game(NULL));
    run(20, 0, 0);
    const uint32_t intro = frame_hash;

    tap(0, RETRO_DEVICE_ID_JOYPAD_START); /* Intro */
    tap(0, RETRO_DEVICE_ID_JOYPAD_START); /* Donation */
    tap(0, RETRO_DEVICE_ID_JOYPAD_START); /* Main menu */
    tap(0, RETRO_DEVICE_ID_JOYPAD_B);     /* Player 1 selection */
    const uint32_t one_selected = frame_hash;
    tap(1, RETRO_DEVICE_ID_JOYPAD_B);     /* Player 2 selection */
    CHECK(frame_hash != one_selected);
    tap(0, RETRO_DEVICE_ID_JOYPAD_B);     /* Stage selection */
    tap(0, RETRO_DEVICE_ID_JOYPAD_START); /* Versus */
    run(300, 0, 0);
    const uint32_t fight = frame_hash;
    run(22, 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT, 0);
    const uint32_t after_p1 = frame_hash;
    run(22, 0, 1u << RETRO_DEVICE_ID_JOYPAD_LEFT);
    CHECK(after_p1 != fight && frame_hash != after_p1 && queried_ports == 3);
    unsigned audible_before_attacks = audible_count;
    run(80, 1u << RETRO_DEVICE_ID_JOYPAD_B, 1u << RETRO_DEVICE_ID_JOYPAD_A);
    CHECK(audible_count > audible_before_attacks);

    const unsigned before_debug = bright_row;
    run(2, (1u << RETRO_DEVICE_ID_JOYPAD_SELECT) | (1u << RETRO_DEVICE_ID_JOYPAD_L), 0);
    const unsigned debug_on = bright_row;
    CHECK(debug_on > before_debug);
    run(2, 0, 0);
    held_key = RETROK_F1;
    run(2, 0, 0);
    held_key = 0;
    CHECK(bright_row < debug_on);

    retro_reset();
    run(20, 0, 0);
    CHECK(frame_hash == intro);
    retro_unload_game();
    char setup[1200];
    snprintf(setup, sizeof(setup), "%s/hamoopi/SETUP.lua", system_path);
    struct retro_game_info missing = {.path = "/tmp/other.lua"};
    struct retro_game_info content = {.path = setup};
    CHECK(!retro_load_game(&missing));
    CHECK(retro_load_game(&content));
    run(20, 0, 0);
    CHECK(frame_hash == intro);
    retro_unload_game();
    retro_deinit();
    return EXIT_SUCCESS;
}
