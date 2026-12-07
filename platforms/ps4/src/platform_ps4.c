/* PlayStation 4 host. SDL draws the 640x480 software frame. VideoOut scans
   out a 2x picture, and each DualShock is a virtual SDL gamepad. */

#include "game/sdl/platform_host.h"
#include "game/sdl/platform.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <emmintrin.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <orbis/AudioOut.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PS4_FB_WIDTH 1920
#define PS4_FB_HEIGHT 1080
#define PS4_FB_COUNT 3
#define PS4_EXPAND_THREADS 4
#define PS4_FB_ALIGN (64 * 1024)
#define PS4_SRC_W 640
#define PS4_SRC_H 480
#define PS4_VIEW_W 1280
#define PS4_VIEW_H 960
#define PS4_VIEW_X ((PS4_FB_WIDTH - PS4_VIEW_W) / 2)
#define PS4_VIEW_Y ((PS4_FB_HEIGHT - PS4_VIEW_H) / 2)
#define PS4_PAD_SLOTS 4
#define PS4_PLAYERS 2

typedef struct Ps4Pad {
    int handle;
    int32_t user;
    int index;
} Ps4Pad;

typedef struct Ps4Video {
    int handle;
    int current;
    int ready;
    uint64_t flip_arg;
    off_t phys;
    void *mapped;
    void *buffers[PS4_FB_COUNT];
    size_t frame_size;
    size_t mapped_size;
    OrbisKernelEqueue flip_queue;
    int flip_pending;
} Ps4Video;

static Ps4Video ps4_video = {.handle = -1};
static Ps4Pad ps4_pads[PS4_PAD_SLOTS];
static int ps4_pad_count;
static SDL_Joystick *ps4_joys[PS4_PLAYERS];
static int ps4_joy_pad[PS4_PLAYERS];
static int ps4_player_arg[PS4_PLAYERS];
static int ps4_log_fd = -1;
static volatile sig_atomic_t ps4_handling_signal;

/* libkernel's dlsym faults on RTLD_DEFAULT. SDL's Linux thread startup calls
   it while naming the audio thread, and the shell reports that as CE-34878-0.
   A local definition keeps the lookup from reaching the kernel. */
void *dlopen(const char *file, int mode) {
    (void)file;
    (void)mode;
    return NULL;
}

void *dlsym(void *handle, const char *symbol) {
    (void)handle;
    (void)symbol;
    return NULL;
}

int dlclose(void *handle) {
    (void)handle;
    return 0;
}

char *dlerror(void) {
    static char message[] = "dlopen is not available";
    return message;
}

int pthread_attr_init(pthread_attr_t *attr) {
    if (attr) {
        memset(attr, 0, sizeof(*attr));
    }
    return 0;
}

int pthread_attr_setdetachstate(pthread_attr_t *attr, int state) {
    (void)attr;
    (void)state;
    return 0;
}

int pthread_attr_setstacksize(pthread_attr_t *attr, size_t stacksize) {
    (void)attr;
    (void)stacksize;
    return 0;
}

int pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg) {
    (void)attr;
    return scePthreadCreate(thread, NULL, start, arg, "hamoopi");
}

int pthread_sigmask(int how, const sigset_t *set, sigset_t *old) {
    (void)how;
    (void)set;
    (void)old;
    return 0;
}

int pthread_setcancelstate(int state, int *old) {
    (void)state;
    if (old) {
        *old = 0;
    }
    return 0;
}

int pthread_setcanceltype(int type, int *old) {
    (void)type;
    if (old) {
        *old = 0;
    }
    return 0;
}

static void ps4_log(const char *text) {
    char line[256];
    int n;

    if (!text) {
        return;
    }
    n = snprintf(line, sizeof(line), "hamoopi: %s\n", text);
    if (ps4_log_fd >= 0 && n > 0) {
        ssize_t wrote = write(ps4_log_fd, line, (size_t)n);
        (void)wrote;
    }
    sceKernelDebugOutText(0, line);
    fprintf(stderr, "%s", line);
}

static void ps4_open_boot_log(void) {
    static const char *const paths[] = {
        "/data/hamoopi/boot.log",
        "/data/hamoopi-boot.log",
        "/user/home/hamoopi-boot.log",
        "/download0/hamoopi-boot.log",
        "/temp0/hamoopi-boot.log",
        "/usb0/hamoopi-boot.log",
        "/mnt/usb0/hamoopi-boot.log",
        NULL,
    };
    int i;

    if (ps4_log_fd >= 0) {
        return;
    }
    mkdir("/data", 0777);
    mkdir("/data/hamoopi", 0777);
    mkdir("/user", 0777);
    mkdir("/user/home", 0777);
    mkdir("/download0", 0777);
    mkdir("/temp0", 0777);
    for (i = 0; paths[i]; i++) {
        int fd = open(paths[i], O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd >= 0) {
            ps4_log_fd = fd;
            ps4_log(paths[i]);
            return;
        }
    }
    sceKernelDebugOutText(0, "hamoopi: boot log open failed\n");
}

__attribute__((constructor)) static void ps4_boot_constructor(void) {
    ps4_open_boot_log();
    ps4_log("constructor");
}

static void ps4_on_fatal(int signal_number) {
    char line[64];
    int n;

    if (ps4_handling_signal) {
        _exit(128 + signal_number);
    }
    ps4_handling_signal = 1;
    n = snprintf(line, sizeof(line), "hamoopi: fatal signal %d\n", signal_number);
    if (ps4_log_fd >= 0 && n > 0) {
        write(ps4_log_fd, line, (size_t)n);
    }
    _exit(128 + signal_number);
}

static int ps4_readable(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        return 0;
    }
    fclose(file);
    return 1;
}

static int ps4_copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    FILE *out;
    char buf[8192];
    size_t n;

    if (!in) {
        return 0;
    }
    out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return 0;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return 0;
        }
    }
    fclose(in);
    return fclose(out) == 0;
}

static size_t ps4_align_up(size_t value, size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

static int ps4_video_init(void) {
    OrbisVideoOutBufferAttribute attr;
    int rc;
    int i;

    if (ps4_video.ready) {
        return 1;
    }

    ps4_video.handle = -1;
    ps4_video.frame_size = (size_t)PS4_FB_WIDTH * PS4_FB_HEIGHT * sizeof(uint32_t);
    ps4_video.mapped_size = ps4_align_up(ps4_video.frame_size, PS4_FB_ALIGN) * PS4_FB_COUNT;

    ps4_video.handle = sceVideoOutOpen(0, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    if (ps4_video.handle < 0) {
        ps4_log("sceVideoOutOpen failed");
        return 0;
    }

    rc = sceKernelAllocateDirectMemory(0, (off_t)sceKernelGetDirectMemorySize(),
                                        ps4_video.mapped_size, PS4_FB_ALIGN,
                                        ORBIS_KERNEL_WC_GARLIC, &ps4_video.phys);
    if (rc != 0) {
        ps4_log("sceKernelAllocateDirectMemory failed");
        return 0;
    }
    rc = sceKernelMapDirectMemory(&ps4_video.mapped, ps4_video.mapped_size,
                                   ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_RW |
                                       ORBIS_KERNEL_PROT_GPU_READ,
                                   0, ps4_video.phys, PS4_FB_ALIGN);
    if (rc != 0) {
        ps4_log("sceKernelMapDirectMemory failed");
        return 0;
    }
    for (i = 0; i < PS4_FB_COUNT; i++) {
        ps4_video.buffers[i] = (uint8_t *)ps4_video.mapped +
                               ps4_align_up(ps4_video.frame_size, PS4_FB_ALIGN) * (size_t)i;
    }
    memset(ps4_video.mapped, 0, ps4_video.mapped_size);

    memset(&attr, 0, sizeof(attr));
    sceVideoOutSetBufferAttribute(&attr, ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB,
                                   ORBIS_VIDEO_OUT_TILING_MODE_LINEAR,
                                   ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9, PS4_FB_WIDTH,
                                   PS4_FB_HEIGHT, PS4_FB_WIDTH);
    rc = sceVideoOutRegisterBuffers(ps4_video.handle, 0, ps4_video.buffers, PS4_FB_COUNT, &attr);
    if (rc < 0) {
        char line[64];
        snprintf(line, sizeof(line), "sceVideoOutRegisterBuffers=%d", rc);
        ps4_log(line);
        return 0;
    }
    rc = sceKernelCreateEqueue(&ps4_video.flip_queue, "hamoopi-video");
    if (rc != 0) {
        ps4_log("sceKernelCreateEqueue failed");
        return 0;
    }
    rc = sceVideoOutAddFlipEvent(ps4_video.flip_queue, ps4_video.handle, NULL);
    if (rc != 0) {
        ps4_log("sceVideoOutAddFlipEvent failed");
        return 0;
    }
    sceVideoOutSetFlipRate(ps4_video.handle, ORBIS_VIDEO_OUT_FLIP_60HZ);
    ps4_video.ready = 1;
    ps4_log("video ready");
    return 1;
}

/* Build each doubled row in cache, then stream it as whole 64-byte lines.
   Jumping between the two destination rows flushes the write-combine buffer. */
static void ps4_stream_row(uint32_t *dst, const uint32_t *src) {
    int x;

    for (x = 0; x < PS4_VIEW_W; x += 16) {
        __m128i a = _mm_load_si128((const __m128i *)(src + x));
        __m128i b = _mm_load_si128((const __m128i *)(src + x + 4));
        __m128i c = _mm_load_si128((const __m128i *)(src + x + 8));
        __m128i d = _mm_load_si128((const __m128i *)(src + x + 12));
        _mm_stream_si128((__m128i *)(dst + x), a);
        _mm_stream_si128((__m128i *)(dst + x + 4), b);
        _mm_stream_si128((__m128i *)(dst + x + 8), c);
        _mm_stream_si128((__m128i *)(dst + x + 12), d);
    }
}

static void ps4_expand_rows(const uint32_t *src, int src_stride, uint32_t *dst_base, int y0, int y1,
                            uint32_t *row) {
    const __m128i ag_mask = _mm_set1_epi32(0xFF00FF00);
    const __m128i r_mask = _mm_set1_epi32(0x00FF0000);
    const __m128i b_mask = _mm_set1_epi32(0x000000FF);
    const __m128i a_fill = _mm_set1_epi32((int)0xFF000000);
    int y;

    for (y = y0; y < y1; y++) {
        const uint32_t *in = src + (size_t)y * (size_t)src_stride;
        uint32_t *out0 = dst_base + (size_t)(PS4_VIEW_Y + y * 2) * PS4_FB_WIDTH + PS4_VIEW_X;
        uint32_t *out1 = out0 + PS4_FB_WIDTH;
        int x;

        for (x = 0; x < PS4_SRC_W; x += 4) {
            __m128i px = _mm_loadu_si128((const __m128i *)(in + x));
            __m128i ag = _mm_and_si128(px, ag_mask);
            __m128i red = _mm_srli_epi32(_mm_and_si128(px, r_mask), 16);
            __m128i blue = _mm_slli_epi32(_mm_and_si128(px, b_mask), 16);
            __m128i swapped = _mm_or_si128(_mm_or_si128(ag, red), blue);
            swapped = _mm_or_si128(swapped, a_fill);
            _mm_store_si128((__m128i *)(row + x * 2), _mm_unpacklo_epi32(swapped, swapped));
            _mm_store_si128((__m128i *)(row + x * 2 + 4), _mm_unpackhi_epi32(swapped, swapped));
        }
        ps4_stream_row(out0, row);
        ps4_stream_row(out1, row);
    }
    _mm_sfence();
}

static uint32_t *ps4_alloc_aligned(size_t bytes) {
    unsigned char *raw = (unsigned char *)malloc(bytes + 64);
    uintptr_t addr;

    if (!raw) {
        return NULL;
    }
    addr = ((uintptr_t)raw + 63u) & ~(uintptr_t)63u;
    return (uint32_t *)addr;
}

typedef struct Ps4ExpandPool {
    pthread_t threads[PS4_EXPAND_THREADS];
    pthread_mutex_t mu;
    pthread_cond_t wake;
    pthread_cond_t finished;
    uint32_t *stage;
    uint32_t *rows[PS4_EXPAND_THREADS];
    const uint32_t *src;
    uint32_t *dst;
    int stride;
    int epoch;
    int done[PS4_EXPAND_THREADS];
    int stop;
    int ready;
    int async;
} Ps4ExpandPool;

static Ps4ExpandPool ps4_pool;
static int ps4_frame_ready;
static int ps4_frame_buffer;

static int ps4_expand_complete_locked(int epoch) {
    int i;

    for (i = 0; i < PS4_EXPAND_THREADS; i++) {
        if (ps4_pool.done[i] != epoch) {
            return 0;
        }
    }
    return 1;
}

static void *ps4_expand_worker(void *arg) {
    const int index = (int)(intptr_t)arg;
    const int rows = PS4_SRC_H / PS4_EXPAND_THREADS;
    int seen = 0;

    for (;;) {
        const uint32_t *src;
        uint32_t *dst;
        int stride;
        int epoch;

        pthread_mutex_lock(&ps4_pool.mu);
        while (ps4_pool.epoch == seen && !ps4_pool.stop) {
            pthread_cond_wait(&ps4_pool.wake, &ps4_pool.mu);
        }
        if (ps4_pool.stop) {
            pthread_mutex_unlock(&ps4_pool.mu);
            return NULL;
        }
        seen = ps4_pool.epoch;
        src = ps4_pool.src;
        stride = ps4_pool.stride;
        dst = ps4_pool.dst;
        epoch = seen;
        pthread_mutex_unlock(&ps4_pool.mu);

        ps4_expand_rows(src, stride, dst, index * rows, (index + 1) * rows, ps4_pool.rows[index]);

        pthread_mutex_lock(&ps4_pool.mu);
        ps4_pool.done[index] = epoch;
        if (ps4_expand_complete_locked(epoch)) {
            pthread_cond_signal(&ps4_pool.finished);
        }
        pthread_mutex_unlock(&ps4_pool.mu);
    }
}

static int ps4_expand_init(void) {
    int i;

    if (ps4_pool.ready) {
        return 1;
    }
    if (!ps4_pool.stage) {
        ps4_pool.stage = ps4_alloc_aligned((size_t)PS4_SRC_W * PS4_SRC_H * sizeof(uint32_t));
    }
    if (!ps4_pool.stage) {
        ps4_log("expand staging alloc failed");
        return 0;
    }
    for (i = 0; i < PS4_EXPAND_THREADS; i++) {
        if (!ps4_pool.rows[i]) {
            ps4_pool.rows[i] = ps4_alloc_aligned((size_t)PS4_VIEW_W * sizeof(uint32_t));
        }
        if (!ps4_pool.rows[i]) {
            ps4_log("expand row alloc failed");
            return 0;
        }
    }
    pthread_mutex_init(&ps4_pool.mu, NULL);
    pthread_cond_init(&ps4_pool.wake, NULL);
    pthread_cond_init(&ps4_pool.finished, NULL);
    ps4_pool.ready = 1;
    for (i = 0; i < PS4_EXPAND_THREADS; i++) {
        if (pthread_create(&ps4_pool.threads[i], NULL, ps4_expand_worker, (void *)(intptr_t)i) != 0) {
            int joined;
            ps4_pool.stop = 1;
            pthread_cond_broadcast(&ps4_pool.wake);
            for (joined = 0; joined < i; joined++) {
                pthread_join(ps4_pool.threads[joined], NULL);
            }
            ps4_log("expand threads failed");
            return 1;
        }
    }
    ps4_pool.async = 1;
    ps4_log("expand threads ready");
    return 1;
}

static void ps4_expand_wait(void) {
    if (!ps4_pool.async) {
        return;
    }
    pthread_mutex_lock(&ps4_pool.mu);
    while (!ps4_expand_complete_locked(ps4_pool.epoch)) {
        pthread_cond_wait(&ps4_pool.finished, &ps4_pool.mu);
    }
    pthread_mutex_unlock(&ps4_pool.mu);
}

static void ps4_expand_kick(const uint32_t *src, int stride, uint32_t *dst) {
    pthread_mutex_lock(&ps4_pool.mu);
    ps4_pool.src = src;
    ps4_pool.stride = stride;
    ps4_pool.dst = dst;
    ps4_pool.epoch++;
    pthread_cond_broadcast(&ps4_pool.wake);
    pthread_mutex_unlock(&ps4_pool.mu);
}

static void ps4_snapshot(const uint32_t *src, int src_stride) {
    int y;

    for (y = 0; y < PS4_SRC_H; y++) {
        memcpy(ps4_pool.stage + (size_t)y * PS4_SRC_W, src + (size_t)y * (size_t)src_stride,
               (size_t)PS4_SRC_W * sizeof(uint32_t));
    }
}

static void ps4_wait_flip(void) {
    OrbisKernelEvent event;
    int out = 0;
    int rc;

    if (!ps4_video.flip_pending) {
        return;
    }
    rc = sceKernelWaitEqueue(ps4_video.flip_queue, &event, 1, &out, NULL);
    ps4_video.flip_pending = 0;
    if (rc != 0) {
        ps4_log("sceKernelWaitEqueue failed");
    }
}

static int ps4_axis(uint8_t value) {
    int axis = ((int)value - 128) * 256;
    if (axis > 32767) {
        axis = 32767;
    }
    if (axis < -32768) {
        axis = -32768;
    }
    return axis;
}

static int ps4_trigger(uint8_t value) {
    return (int)value * 32767 / 255;
}

static int ps4_read_raw(int index, OrbisPadData *data) {
    if (index < 0 || index >= PS4_PAD_SLOTS || ps4_pads[index].handle < 0) {
        return -1;
    }
    if (scePadReadState(ps4_pads[index].handle, data) != 0 || !data->connected) {
        return -1;
    }
    return 0;
}

static int ps4_same_pad(const OrbisPadData *a, const OrbisPadData *b) {
    return a->buttons == b->buttons && a->leftStick.x == b->leftStick.x &&
           a->leftStick.y == b->leftStick.y && a->rightStick.x == b->rightStick.x &&
           a->rightStick.y == b->rightStick.y && a->analogButtons.l2 == b->analogButtons.l2 &&
           a->analogButtons.r2 == b->analogButtons.r2;
}

static int ps4_pad_duplicate(int index, const OrbisPadData *data) {
    uint64_t addr = 0;
    int i;

    if (ps4_pads[index].handle >= 0) {
        scePadGetBluetoothAddress(ps4_pads[index].handle, &addr);
    }
    for (i = 0; i < index; i++) {
        OrbisPadData earlier;
        uint64_t other = 0;

        if (ps4_read_raw(i, &earlier) != 0) {
            continue;
        }
        if (ps4_pads[i].handle >= 0) {
            scePadGetBluetoothAddress(ps4_pads[i].handle, &other);
        }
        if (addr != 0 && other == addr) {
            return 1;
        }
        if (addr == 0 && ps4_pads[index].index > 0 && ps4_pads[index].user == ps4_pads[i].user &&
            ps4_same_pad(&earlier, data)) {
            return 1;
        }
    }
    return 0;
}

static void ps4_set_button(SDL_Joystick *joy, SDL_GamepadButton button, uint32_t buttons, uint32_t mask) {
    SDL_SetJoystickVirtualButton(joy, (int)button, (buttons & mask) != 0);
}

static void ps4_pad_update(void *userdata) {
    int player = *(const int *)userdata;
    SDL_Joystick *joy;
    OrbisPadData data;
    int pad;

    if (player < 0 || player >= PS4_PLAYERS) {
        return;
    }
    joy = ps4_joys[player];
    pad = ps4_joy_pad[player];
    if (!joy || pad < 0) {
        return;
    }
    memset(&data, 0, sizeof(data));
    if (ps4_read_raw(pad, &data) != 0) {
        data.buttons = 0;
        data.leftStick.x = data.leftStick.y = 128;
        data.rightStick.x = data.rightStick.y = 128;
    }

    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_SOUTH, data.buttons, ORBIS_PAD_BUTTON_CROSS);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_EAST, data.buttons, ORBIS_PAD_BUTTON_CIRCLE);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_WEST, data.buttons, ORBIS_PAD_BUTTON_SQUARE);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_NORTH, data.buttons, ORBIS_PAD_BUTTON_TRIANGLE);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_START, data.buttons, ORBIS_PAD_BUTTON_OPTIONS);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_LEFT_STICK, data.buttons, ORBIS_PAD_BUTTON_L3);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_RIGHT_STICK, data.buttons, ORBIS_PAD_BUTTON_R3);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, data.buttons, ORBIS_PAD_BUTTON_L1);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, data.buttons, ORBIS_PAD_BUTTON_R1);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_DPAD_UP, data.buttons, ORBIS_PAD_BUTTON_UP);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_DPAD_DOWN, data.buttons, ORBIS_PAD_BUTTON_DOWN);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_DPAD_LEFT, data.buttons, ORBIS_PAD_BUTTON_LEFT);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, data.buttons, ORBIS_PAD_BUTTON_RIGHT);
    ps4_set_button(joy, SDL_GAMEPAD_BUTTON_TOUCHPAD, data.buttons, ORBIS_PAD_BUTTON_TOUCH_PAD);

    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, (Sint16)ps4_axis(data.leftStick.x));
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTY, (Sint16)ps4_axis(data.leftStick.y));
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHTX, (Sint16)ps4_axis(data.rightStick.x));
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHTY, (Sint16)ps4_axis(data.rightStick.y));
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, (Sint16)ps4_trigger(data.analogButtons.l2));
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, (Sint16)ps4_trigger(data.analogButtons.r2));
}

static void ps4_attach_player(int player, int pad) {
    SDL_VirtualJoystickDesc desc;
    SDL_JoystickID id;
    SDL_GUID guid;
    char guid_text[33];
    char mapping[640];
    static const char *body =
        "a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"
        "leftstick:b7,rightstick:b8,leftshoulder:b9,rightshoulder:b10,"
        "dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,touchpad:b20,"
        "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5";

    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "DualShock 4";
    ps4_player_arg[player] = player;
    desc.userdata = &ps4_player_arg[player];
    desc.Update = ps4_pad_update;

    id = SDL_AttachVirtualJoystick(&desc);
    if (id == 0) {
        ps4_log("virtual gamepad attach failed");
        return;
    }
    SDL_UpdateJoysticks();
    guid = SDL_GetJoystickGUIDForID(id);
    SDL_GUIDToString(guid, guid_text, (int)sizeof(guid_text));
    snprintf(mapping, sizeof(mapping), "%s,HAMOOPI DualShock,%s", guid_text, body);
    if (SDL_AddGamepadMapping(mapping) < 0) {
        ps4_log("gamepad mapping failed");
    }
    ps4_joy_pad[player] = pad;
    ps4_joys[player] = SDL_OpenJoystick(id);
    if (!ps4_joys[player]) {
        ps4_log("virtual gamepad open failed");
    }
}

static void ps4_open_pads(void) {
    OrbisUserServiceInitializeParams params;
    OrbisUserServiceLoginUserIdList users;
    int32_t order[PS4_PAD_SLOTS];
    int32_t initial = 0;
    int nusers = 0;
    int i;
    int n;
    int players = 0;

    for (i = 0; i < PS4_PAD_SLOTS; i++) {
        ps4_pads[i].handle = -1;
    }
    for (i = 0; i < PS4_PLAYERS; i++) {
        ps4_joys[i] = NULL;
        ps4_joy_pad[i] = -1;
    }

    memset(&params, 0, sizeof(params));
    params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&params);
    if (scePadInit() != 0) {
        ps4_log("scePadInit failed");
        return;
    }

    memset(&users, 0, sizeof(users));
    for (i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; i++) {
        users.userId[i] = ORBIS_USER_SERVICE_USER_ID_INVALID;
    }
    sceUserServiceGetLoginUserIdList(&users);
    if (sceUserServiceGetInitialUser(&initial) == 0 &&
        initial != ORBIS_USER_SERVICE_USER_ID_INVALID) {
        order[nusers++] = initial;
    }
    for (i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; i++) {
        int32_t id = users.userId[i];
        int seen = 0;

        if (id == ORBIS_USER_SERVICE_USER_ID_INVALID || id == ORBIS_USER_SERVICE_USER_ID_SYSTEM) {
            continue;
        }
        for (n = 0; n < nusers; n++) {
            if (order[n] == id) {
                seen = 1;
            }
        }
        if (!seen && nusers < PS4_PAD_SLOTS) {
            order[nusers++] = id;
        }
    }

    ps4_pad_count = 0;
    for (i = 0; i < PS4_PAD_SLOTS; i++) {
        for (n = 0; n < nusers && ps4_pad_count < PS4_PAD_SLOTS; n++) {
            int handle = scePadOpen(order[n], ORBIS_PAD_PORT_TYPE_STANDARD, i, NULL);
            OrbisPadData data;

            if (handle < 0) {
                continue;
            }
            ps4_pads[ps4_pad_count].handle = handle;
            ps4_pads[ps4_pad_count].user = order[n];
            ps4_pads[ps4_pad_count].index = i;
            memset(&data, 0, sizeof(data));
            if (ps4_read_raw(ps4_pad_count, &data) != 0 || ps4_pad_duplicate(ps4_pad_count, &data)) {
                scePadClose(handle);
                ps4_pads[ps4_pad_count].handle = -1;
                continue;
            }
            if (players < PS4_PLAYERS) {
                ps4_attach_player(players, ps4_pad_count);
                players++;
            }
            ps4_pad_count++;
        }
    }
    fprintf(stderr, "hamoopi: pads %d\n", players);
}

int platform_host_pre_sdl_init(void) {
    ps4_open_boot_log();
    signal(SIGABRT, ps4_on_fatal);
    signal(SIGBUS, ps4_on_fatal);
    signal(SIGFPE, ps4_on_fatal);
    signal(SIGILL, ps4_on_fatal);
    signal(SIGSEGV, ps4_on_fatal);
    ps4_log("main");
    return 0;
}

void platform_host_set_sdl_hints(void) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
}

uint32_t platform_host_extra_sdl_init_flags(void) {
    return 0;
}

void platform_host_post_sdl_init(void) {
    ps4_log("sdl ready");
    ps4_video_init();
    ps4_open_pads();
}

int platform_host_resolve_base_path(char *out, size_t out_sz) {
    struct stat st;

    if (!ps4_readable("/app0/SETUP.lua") || out_sz < sizeof("/app0/")) {
        ps4_log("missing /app0/SETUP.lua");
        return 0;
    }
    /* Absolute opens work. chdir(/app0) does not, and failing here made
       startup call SDL_GetBasePath, which reads /proc and kills the process. */
    snprintf(out, out_sz, "/app0/");
    if (stat("/data", &st) != 0) {
        mkdir("/data", 0755);
    }
    if (mkdir("/data/hamoopi", 0755) == 0 || (stat("/data/hamoopi", &st) == 0 && S_ISDIR(st.st_mode))) {
        if (!ps4_readable("/data/hamoopi/SETUP.lua") &&
            !ps4_copy_file("/app0/SETUP.lua", "/data/hamoopi/SETUP.lua")) {
            ps4_log("could not copy SETUP.lua");
        }
        if (ps4_readable("/data/hamoopi/SETUP.lua") && chdir("/data/hamoopi") == 0) {
            ps4_log("assets /app0/ settings /data/hamoopi/");
            return 1;
        }
    }
    ps4_log("assets /app0/");
    return 1;
}

int platform_host_path_is_absolute(const char *path) {
    return path && path[0] == '/';
}

void platform_host_adjust_gfx_mode(int *mode, int *width, int *height) {
    *mode = PGFX_AUTODETECT_WINDOWED;
    *width = PS4_SRC_W;
    *height = PS4_SRC_H;
}

void platform_host_apply_display_defaults(int *width, int *height, int *fullscreen) {
    *width = PS4_SRC_W;
    *height = PS4_SRC_H;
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
    /* VideoOut waits for the flip, so the game loop must not wait again. */
    return 0;
}

void platform_host_apply_game_defaults(int *draw_shadows, int *zoom) {
    if (draw_shadows) {
        *draw_shadows = 0;
    }
    if (zoom) {
        *zoom = 0;
    }
}

int platform_host_menu_text_shadows(void) {
    return 0;
}

int platform_host_stage_gpu(void) {
    return 0;
}

int platform_host_direct_present(void) {
    return 1;
}

static int ps4_submit(int buffer) {
    int rc = sceVideoOutSubmitFlip(ps4_video.handle, buffer, ORBIS_VIDEO_OUT_FLIP_VSYNC,
                                   (int64_t)++ps4_video.flip_arg);
    if (rc != 0) {
        ps4_log("sceVideoOutSubmitFlip failed");
        return 0;
    }
    ps4_video.flip_pending = 1;
    return 1;
}

int platform_host_present_frame(const void *pixels, int pitch, int width, int height) {
    const uint32_t *src;

    if (!pixels || width < PS4_SRC_W || height < PS4_SRC_H || pitch < PS4_SRC_W * 4) {
        return 0;
    }
    if (!ps4_video_init() || !ps4_expand_init()) {
        return 0;
    }
    src = (const uint32_t *)pixels;

    /* Submit the copy finished during the game update, then start the next
       one so that work overlaps the following update. */
    if (ps4_frame_ready) {
        if (ps4_pool.async) {
            ps4_expand_wait();
        }
        ps4_wait_flip();
        if (!ps4_submit(ps4_frame_buffer)) {
            return 0;
        }
        ps4_frame_ready = 0;
    }

    if (!ps4_pool.async) {
        ps4_wait_flip();
        ps4_expand_rows(src, pitch / 4, (uint32_t *)ps4_video.buffers[ps4_video.current], 0,
                        PS4_SRC_H, ps4_pool.rows[0]);
        if (!ps4_submit(ps4_video.current)) {
            return 0;
        }
        ps4_video.current = (ps4_video.current + 1) % PS4_FB_COUNT;
        return 1;
    }

    ps4_snapshot(src, pitch / 4);
    ps4_frame_buffer = ps4_video.current;
    ps4_expand_kick(ps4_pool.stage, PS4_SRC_W, (uint32_t *)ps4_video.buffers[ps4_frame_buffer]);
    ps4_video.current = (ps4_video.current + 1) % PS4_FB_COUNT;
    ps4_frame_ready = 1;
    return 1;
}

void platform_host_finish_frame(void) {
}

int platform_host_should_continue(void) {
    return 1;
}

void platform_host_log(const char *text) {
    ps4_log(text);
}

#define PS4_AUDIO_FRAMES 1024
#define PS4_AUDIO_CHANNELS 2

static int ps4_audio_handle = -1;
static float *ps4_audio_buffers[2];
static MIX_Mixer *ps4_audio_mixer;
static volatile int ps4_audio_running;
static pthread_t ps4_audio_thread;

static float *ps4_audio_alloc(size_t bytes) {
    unsigned char *raw = (unsigned char *)malloc(bytes + 64);
    uintptr_t addr;

    if (!raw) {
        return NULL;
    }
    addr = ((uintptr_t)raw + 63u) & ~(uintptr_t)63u;
    return (float *)addr;
}

static void *ps4_audio_worker(void *unused) {
    const int bytes = PS4_AUDIO_FRAMES * PS4_AUDIO_CHANNELS * (int)sizeof(float);
    int current = 0;

    (void)unused;
    while (ps4_audio_running) {
        if (MIX_Generate(ps4_audio_mixer, ps4_audio_buffers[current], bytes) < 0) {
            memset(ps4_audio_buffers[current], 0, (size_t)bytes);
        }
        if (sceAudioOutOutput(ps4_audio_handle, ps4_audio_buffers[current]) < 0) {
            ps4_log("sceAudioOutOutput failed");
            break;
        }
        current ^= 1;
    }
    return NULL;
}

static int ps4_audio_start(MIX_Mixer *mixer) {
    char line[96];
    int32_t volume[2] = {32768, 32768};
    const size_t bytes = PS4_AUDIO_FRAMES * PS4_AUDIO_CHANNELS * sizeof(float);
    int rc;
    int i;

    if (ps4_audio_running) {
        return 0;
    }
    rc = sceAudioOutInit();
    snprintf(line, sizeof(line), "sceAudioOutInit=%d", rc);
    ps4_log(line);
    if (rc != 0 && (uint32_t)rc != ORBIS_AUDIO_OUT_ERROR_ALREADY_INIT) {
        return -1;
    }
    ps4_audio_handle = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM,
                                       ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0,
                                       PS4_AUDIO_FRAMES, 48000,
                                       ORBIS_AUDIO_OUT_PARAM_FORMAT_FLOAT_STEREO);
    snprintf(line, sizeof(line), "sceAudioOutOpen=%d", ps4_audio_handle);
    ps4_log(line);
    if (ps4_audio_handle < 0) {
        return -1;
    }
    rc = sceAudioOutSetVolume(ps4_audio_handle, 3, volume);
    snprintf(line, sizeof(line), "sceAudioOutSetVolume=%d", rc);
    ps4_log(line);

    for (i = 0; i < 2; i++) {
        ps4_audio_buffers[i] = ps4_audio_alloc(bytes);
        if (!ps4_audio_buffers[i]) {
            ps4_log("audio buffer alloc failed");
            return -1;
        }
        memset(ps4_audio_buffers[i], 0, bytes);
    }

    ps4_audio_mixer = mixer;
    ps4_audio_running = 1;
    rc = pthread_create(&ps4_audio_thread, NULL, ps4_audio_worker, NULL);
    snprintf(line, sizeof(line), "audio thread=%d", rc);
    ps4_log(line);
    if (rc != 0) {
        ps4_audio_running = 0;
        return -1;
    }
    return 0;
}

int platform_host_open_mixer(void **mixer_out) {
    SDL_AudioSpec spec;
    MIX_Mixer *mixer;

    if (!mixer_out) {
        return 1;
    }
    SDL_zero(spec);
    spec.freq = 48000;
    spec.format = SDL_AUDIO_F32;
    spec.channels = PS4_AUDIO_CHANNELS;
    mixer = MIX_CreateMixer(&spec);
    if (!mixer) {
        ps4_log("MIX_CreateMixer failed");
        *mixer_out = NULL;
        return 1;
    }
    if (ps4_audio_start(mixer) != 0) {
        ps4_log("audio start failed");
    }
    *mixer_out = mixer;
    return 1;
}
