#include "libretro.h"

#include <string.h>

#include "game/constants.h"
#include "game/game_loop.h"
#include "game/sdl/platform.h"
#include "game/sdl/platform_embedded.h"

#define PAD_INPUTS(MAP) \
    MAP(UP, UP, "Up") \
    MAP(DOWN, DOWN, "Down") \
    MAP(LEFT, LEFT, "Left") \
    MAP(RIGHT, RIGHT, "Right") \
    MAP(B, BT1, "Attack 1") \
    MAP(A, BT2, "Attack 2") \
    MAP(Y, BT3, "Attack 3") \
    MAP(X, BT4, "Attack 4") \
    MAP(L, BT5, "Attack 5") \
    MAP(R, BT6, "Attack 6") \
    MAP(SELECT, SELECT, "Select / Back") \
    MAP(START, START, "Start / Confirm") \
    MAP(L2, L2, "Select+L2: lower P2 energy") \
    MAP(R2, R2, "Select+R2: raise P2 energy") \
    MAP(L3, L3, "Select+L3: 1 FPS") \
    MAP(R3, R3, "Select+R3: lower FPS")

#define RETRO_PAD_ID(pad_id, button, label) [PLATFORM_PAD_##button] = RETRO_DEVICE_ID_JOYPAD_##pad_id,
static const unsigned pad_ids[PLATFORM_PAD_BUTTON_COUNT] = {PAD_INPUTS(RETRO_PAD_ID)};
#undef RETRO_PAD_ID

#define DESCRIPTOR(port, pad_id, label) {port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_##pad_id, label},
#define PORT_ONE(pad_id, button, label) DESCRIPTOR(0, pad_id, label)
#define PORT_TWO(pad_id, button, label) DESCRIPTOR(1, pad_id, label)
static const struct retro_input_descriptor input_descriptors[] = {
    PAD_INPUTS(PORT_ONE)
    PAD_INPUTS(PORT_TWO)
    {0}
};
#undef PORT_ONE
#undef PORT_TWO
#undef DESCRIPTOR
#undef PAD_INPUTS

static const struct retro_controller_description pad_type[] = {
    {"RetroPad", RETRO_DEVICE_JOYPAD}
};
static const struct retro_controller_info controller_info[] = {
    {pad_type, 1},
    {pad_type, 1},
    {NULL, 0}
};

static retro_environment_t environment;
static retro_input_poll_t input_poll;
static retro_input_state_t input_state;
static retro_video_refresh_t video_refresh;
static retro_audio_sample_t audio_sample;
static retro_audio_sample_batch_t audio_batch;
static unsigned port_device[PLATFORM_PAD_COUNT] = {RETRO_DEVICE_JOYPAD, RETRO_DEVICE_JOYPAD};
static bool loaded;
static bool presented;
static bool requested_shutdown;

void retro_set_environment(retro_environment_t callback) {
    bool no_content = true;
    environment = callback;
    environment(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_content);
    environment(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, (void *)controller_info);
}

void retro_set_input_poll(retro_input_poll_t callback) { input_poll = callback; }
void retro_set_input_state(retro_input_state_t callback) { input_state = callback; }
void retro_set_video_refresh(retro_video_refresh_t callback) { video_refresh = callback; }
void retro_set_audio_sample(retro_audio_sample_t callback) { audio_sample = callback; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t callback) { audio_batch = callback; }

unsigned retro_api_version(void) { return RETRO_API_VERSION; }
unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
void retro_init(void) {}
void retro_deinit(void) { retro_unload_game(); }

void retro_get_system_info(struct retro_system_info *info) {
    *info = (struct retro_system_info){
        .library_name = "Hamoopi",
        .library_version = "0.1",
        .valid_extensions = "lua",
        .need_fullpath = true
    };
}

void retro_get_system_av_info(struct retro_system_av_info *info) {
    *info = (struct retro_system_av_info){
        .geometry = {GAME_BASE_WIDTH, GAME_BASE_HEIGHT, GAME_BASE_WIDTH, GAME_BASE_HEIGHT, 4.0f / 3.0f},
        .timing = {DEFAULT_FPS, PLATFORM_AUDIO_RATE}
    };
}

void retro_set_controller_port_device(unsigned port, unsigned device) {
    if (port < PLATFORM_PAD_COUNT) {
        port_device[port] = device & RETRO_DEVICE_MASK;
    }
}

static void report_error(const char *message) {
    struct retro_log_callback logger = {0};
    if (environment(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logger) && logger.log) {
        logger.log(RETRO_LOG_ERROR, "[Hamoopi] %s\n", message);
    } else {
        fprintf(stderr, "[Hamoopi] %s\n", message);
    }
}

static void submit_video(const void *pixels, unsigned width, unsigned height, size_t pitch) {
    video_refresh(pixels, width, height, pitch);
    presented = true;
}

/* The content file is SETUP.lua. Its directory is the asset root, so data/ sits beside it. */
static int content_asset_root(const char *path, char *root, size_t size) {
    const char *slash = NULL;
    if (!path || !path[0]) {
        return 0;
    }
    for (const char *cursor = path; *cursor; cursor++) {
        if (*cursor == '/' || *cursor == '\\') {
            slash = cursor;
        }
    }
    const char *base = slash ? slash + 1 : path;
    if (strcmp(base, "SETUP.lua") != 0) {
        return 0;
    }
    if (!slash) {
        return snprintf(root, size, ".") > 0;
    }
    size_t length = (size_t)(slash - path);
    if (length == 0) {
        return snprintf(root, size, "%c", *slash) > 0;
    }
    if (length >= size) {
        return 0;
    }
    memcpy(root, path, length);
    root[length] = '\0';
    return 1;
}

bool retro_load_game(const struct retro_game_info *game) {
    const char *system_dir = NULL;
    char asset_root[1024];
    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
    int from_content = game != NULL;

    if (loaded) {
        return false;
    }
    if (!environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        report_error("XRGB8888 is required.");
        return false;
    }
    if (from_content) {
        if (!content_asset_root(game->path, asset_root, sizeof(asset_root))) {
            report_error("Choose SETUP.lua. The data directory must sit beside it.");
            return false;
        }
    } else {
        if (!environment(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system_dir) || !system_dir) {
            report_error("Could not get the frontend system directory.");
            return false;
        }
        int length = snprintf(asset_root, sizeof(asset_root), "%s/hamoopi", system_dir);
        if (length < 0 || (size_t)length >= sizeof(asset_root)) {
            report_error("The asset directory path is too long.");
            return false;
        }
    }
    if (!platform_embed(asset_root, submit_video)) {
        report_error("The asset directory path is too long.");
        return false;
    }
    if (!platform_file_exists("SETUP.lua") || !platform_file_exists("data/system/GAME_logo.png")) {
        report_error(from_content
            ? "Choose SETUP.lua. The data directory must sit beside it."
            : "Place SETUP.lua and the data directory in system/hamoopi.");
        platform_unembed();
        return false;
    }

    environment(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, (void *)input_descriptors);
    if (game_initialize() != 0) {
        report_error("Could not initialize Hamoopi.");
        game_shutdown();
        platform_unembed();
        return false;
    }
    requested_shutdown = false;
    loaded = true;
    return true;
}

void retro_unload_game(void) {
    if (loaded) {
        game_shutdown();
        platform_unembed();
        loaded = false;
    }
}

void retro_reset(void) {
    if (loaded) {
        platform_embedded_stop();
        game_restart();
        requested_shutdown = false;
    }
}

void retro_run(void) {
    static const uint32_t black[GAME_BASE_HEIGHT][GAME_BASE_WIDTH];
    uint16_t buttons[PLATFORM_PAD_COUNT] = {0};
    int16_t stereo[2 * (PLATFORM_AUDIO_RATE / DEFAULT_FPS)];

    input_poll();
    for (unsigned port = 0; port < PLATFORM_PAD_COUNT; port++) {
        if (port_device[port] == RETRO_DEVICE_JOYPAD) {
            for (unsigned button = 0; button < PLATFORM_PAD_BUTTON_COUNT; button++) {
                if (input_state(port, RETRO_DEVICE_JOYPAD, 0, pad_ids[button])) {
                    buttons[port] |= 1u << button;
                }
            }
        }
    }

    uint16_t function_keys = 0;
    for (unsigned key = 0; key < 12; key++) {
        if (input_state(0, RETRO_DEVICE_KEYBOARD, 0, RETROK_F1 + key)) {
            function_keys |= (uint16_t)(1u << key);
        }
    }

    presented = false;
    if (loaded && !game_should_quit()) {
        platform_embedded_input(buttons, function_keys);
        game_run_frame();
    }
    if (!presented) {
        video_refresh(black, GAME_BASE_WIDTH, GAME_BASE_HEIGHT, sizeof(black[0]));
    }

    const size_t frames = sizeof(stereo) / sizeof(stereo[0]) / 2;
    platform_embedded_audio(stereo, frames);
    if (audio_batch) {
        audio_batch(stereo, frames);
    } else if (audio_sample) {
        for (size_t frame = 0; frame < frames; frame++) {
            audio_sample(stereo[2 * frame], stereo[2 * frame + 1]);
        }
    }
    if (loaded && game_should_quit() && !requested_shutdown) {
        requested_shutdown = true;
        environment(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
    }
}

size_t retro_serialize_size(void) { return 0; }
bool retro_serialize(void *data, size_t len) { (void)data; (void)len; return false; }
bool retro_unserialize(const void *data, size_t len) { (void)data; (void)len; return false; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned index, bool enabled, const char *code) {
    (void)index;
    (void)enabled;
    (void)code;
}
bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t count) {
    (void)type;
    (void)info;
    (void)count;
    return false;
}
void *retro_get_memory_data(unsigned id) { (void)id; return NULL; }
size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }
