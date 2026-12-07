/* hamoopi: tile draw begin */
static uint32_t *ps5_tile_staging;
static size_t ps5_tile_staging_pixels;
static int ps5_flip_pending;

static size_t PS5_TiledPixels(int width, int height)
{
    const size_t row_pitch = (size_t)PS5_TILE_HEIGHT * (size_t)width;

    return (size_t)((height - 1) / PS5_TILE_HEIGHT) * row_pitch +
           (size_t)((width - 1) / PS5_TILE_WIDTH) * (size_t)PS5_TILE_SIZE +
           (size_t)PS5_TILE_SIZE;
}

static uint32_t *PS5_TileBuffer(size_t tiled_pixels, uint32_t *dst)
{
    if (ps5_tile_staging_pixels < tiled_pixels) {
        SDL_free(ps5_tile_staging);
        ps5_tile_staging = (uint32_t *)SDL_malloc(tiled_pixels * sizeof(uint32_t));
        if (ps5_tile_staging) {
            SDL_memset(ps5_tile_staging, 0, tiled_pixels * sizeof(uint32_t));
        }
        ps5_tile_staging_pixels = ps5_tile_staging ? tiled_pixels : 0;
    }
    return ps5_tile_staging ? ps5_tile_staging : dst;
}

/* Streaming stores into the write-combined scanout. No fence: the caller
   fences once after every slice has finished. */
static void PS5_CopyScanoutRange(uint32_t *dst, const uint32_t *src, size_t pixels)
{
    const uintptr_t bytes = pixels * sizeof(uint32_t);
    const __m128i *in;
    __m128i *out;
    size_t n;
    size_t i;

    if (pixels == 0) {
        return;
    }
    if (((uintptr_t)dst | (uintptr_t)src | bytes) & 15u) {
        SDL_memcpy(dst, src, bytes);
        return;
    }
    in = (const __m128i *)src;
    out = (__m128i *)dst;
    n = bytes / 16u;
    for (i = 0; i < n; ++i) {
        _mm_stream_si128(out + i, _mm_load_si128(in + i));
    }
}

static void PS5_CopyScanout(uint32_t *dst, const uint32_t *src, size_t pixels)
{
    PS5_CopyScanoutRange(dst, src, pixels);
    _mm_sfence();
}

static void PS5_DrawPixelsAsTiles(const uint32_t *src, int src_stride,
                                  uint32_t *dst, int width, int height)
{
    size_t row_pitch;
    size_t tiled_pixels;
    uint32_t *tiled;

    /* hamoopi: tiles
       A tile row is 128 * width pixels. 1920 * 128 is 245760; four columns
       of 512 would be 262144, and that gap is the black bands. The swizzle
       is built in cached memory and copied once into the scanout. */
    if (width <= 0 || height <= 0) {
        return;
    }
    row_pitch = (size_t)PS5_TILE_HEIGHT * (size_t)width;
    tiled_pixels = PS5_TiledPixels(width, height);
    tiled = PS5_TileBuffer(tiled_pixels, dst);

    for (int y = 0; y < height; ++y) {
        const unsigned short *map = PS5_tilemap[y % PS5_TILE_HEIGHT];
        const uint32_t *row = src + (size_t)y * (size_t)src_stride;
        const size_t row_base = (size_t)(y / PS5_TILE_HEIGHT) * row_pitch;
        int x = 0;

        /* Four texels in a row are contiguous in the tile. */
        for (; x + 4 <= width; x += 4) {
            const int tx = x / PS5_TILE_WIDTH;
            uint32_t *pixel = tiled + row_base +
                              (size_t)PS5_TILE_SIZE * (size_t)tx +
                              map[x % PS5_TILE_WIDTH];
            pixel[0] = row[x];
            pixel[1] = row[x + 1];
            pixel[2] = row[x + 2];
            pixel[3] = row[x + 3];
        }
        for (; x < width; ++x) {
            const int tx = x / PS5_TILE_WIDTH;
            tiled[row_base + (size_t)PS5_TILE_SIZE * (size_t)tx +
                  map[x % PS5_TILE_WIDTH]] = row[x];
        }
    }

    if (tiled != dst) {
        PS5_CopyScanout(dst, tiled, tiled_pixels);
    }
}

/* hamoopi: game tiles
   Integer 2x of the 640x480 ARGB frame into 1280x960, centered at (320, 60).
   Red and blue are swapped while the pair is expanded. An even destination
   row and the next one sit four pixels apart in the tile, so each source
   pair is eight contiguous pixels written twice. Six workers plus this
   thread: the seventh core stays with the game, which overlaps the scanout. */
#define PS5_GAME_WORKERS 6

typedef struct PS5_GameJob {
    const uint32_t *src;
    int src_stride;
    uint32_t *tiled;
    int y0;
    int y1;
    uint32_t *copy_dst;
    const uint32_t *copy_src;
    size_t copy_pixels;
    SDL_AtomicInt go;
    SDL_AtomicInt draw_done;
    SDL_AtomicInt copy_go;
} PS5_GameJob;

static PS5_GameJob ps5_game_jobs[PS5_GAME_WORKERS];
static pthread_t ps5_game_threads[PS5_GAME_WORKERS];
static SDL_AtomicInt ps5_game_stop;
static int ps5_game_workers;

static void PS5_DrawGameBand(const uint32_t *src, int src_stride, uint32_t *tiled,
                             int y0, int y1)
{
    const int dst_w = 1920;
    const int origin_x = 320;
    const int origin_y = 60;
    const size_t row_pitch = (size_t)PS5_TILE_HEIGHT * (size_t)dst_w;
    const __m128i ag_mask = _mm_set1_epi32((int)0xFF00FF00u);
    const __m128i rb_mask = _mm_set1_epi32(0x00FF00FF);

    for (int sy = y0; sy < y1; ++sy) {
        const uint32_t *row = src + (size_t)sy * (size_t)src_stride;
        const int dy = origin_y + sy * 2;
        const unsigned short *map = PS5_tilemap[dy % PS5_TILE_HEIGHT];
        const size_t row_base = (size_t)(dy / PS5_TILE_HEIGHT) * row_pitch;

        for (int sx = 0; sx < 640; sx += 2) {
            const int dx = origin_x + sx * 2;
            __m128i v = _mm_loadl_epi64((const __m128i *)(row + sx));
            __m128i rb = _mm_and_si128(v, rb_mask);
            uint32_t *pixel = tiled + row_base +
                              (size_t)PS5_TILE_SIZE * (size_t)(dx / PS5_TILE_WIDTH) +
                              map[dx % PS5_TILE_WIDTH];

            rb = _mm_or_si128(_mm_srli_epi32(rb, 16), _mm_slli_epi32(rb, 16));
            v = _mm_or_si128(_mm_and_si128(v, ag_mask), rb);
            v = _mm_unpacklo_epi32(v, v);
            _mm_storeu_si128((__m128i *)pixel, v);
            _mm_storeu_si128((__m128i *)(pixel + 4), v);
        }
    }
}

static void *PS5_GameWorker(void *arg)
{
    PS5_GameJob *job = (PS5_GameJob *)arg;

    while (!SDL_GetAtomicInt(&ps5_game_stop)) {
        if (!SDL_GetAtomicInt(&job->go)) {
            sceKernelUsleep(250);
            continue;
        }
        PS5_DrawGameBand(job->src, job->src_stride, job->tiled, job->y0, job->y1);
        SDL_SetAtomicInt(&job->draw_done, 1);
        while (!SDL_GetAtomicInt(&job->copy_go)) {
            if (SDL_GetAtomicInt(&ps5_game_stop)) {
                return NULL;
            }
            _mm_pause();
        }
        PS5_CopyScanoutRange(job->copy_dst, job->copy_src, job->copy_pixels);
        SDL_SetAtomicInt(&job->copy_go, 0);
        SDL_SetAtomicInt(&job->go, 0);
    }
    return NULL;
}

static void PS5_StartGameWorkers(void)
{
    if (ps5_game_workers) {
        return;
    }
    for (int i = 0; i < PS5_GAME_WORKERS; ++i) {
        if (pthread_create(&ps5_game_threads[i], NULL, PS5_GameWorker,
                           &ps5_game_jobs[i]) != 0) {
            SDL_SetAtomicInt(&ps5_game_stop, 1);
            ps5_game_workers = -1;
            return;
        }
    }
    ps5_game_workers = PS5_GAME_WORKERS;
}

static void PS5_DrawGameTiles(const uint32_t *src, int src_stride, uint32_t *dst)
{
    const int dst_w = 1920;
    const int dst_h = 1080;
    const size_t tiled_pixels = PS5_TiledPixels(dst_w, dst_h);
    uint32_t *tiled = PS5_TileBuffer(tiled_pixels, dst);
    const int slots = PS5_GAME_WORKERS + 1;
    const int band = 480 / slots;

    PS5_StartGameWorkers();
    if (ps5_game_workers == PS5_GAME_WORKERS && tiled != dst) {
        const size_t chunk = (tiled_pixels / (size_t)slots) & ~(size_t)3u;

        for (int i = 0; i < PS5_GAME_WORKERS; ++i) {
            PS5_GameJob *job = &ps5_game_jobs[i];
            job->src = src;
            job->src_stride = src_stride;
            job->tiled = tiled;
            job->y0 = band * (i + 1);
            job->y1 = (i == PS5_GAME_WORKERS - 1) ? 480 : band * (i + 2);
            SDL_SetAtomicInt(&job->draw_done, 0);
            SDL_SetAtomicInt(&job->copy_go, 0);
            SDL_SetAtomicInt(&job->go, 1);
        }
        PS5_DrawGameBand(src, src_stride, tiled, 0, band);
        for (int i = 0; i < PS5_GAME_WORKERS; ++i) {
            while (!SDL_GetAtomicInt(&ps5_game_jobs[i].draw_done)) {
                _mm_pause();
            }
        }
        for (int i = 0; i < PS5_GAME_WORKERS; ++i) {
            PS5_GameJob *job = &ps5_game_jobs[i];
            const size_t offset = (size_t)(i + 1) * chunk;
            job->copy_dst = dst + offset;
            job->copy_src = tiled + offset;
            job->copy_pixels = (i == PS5_GAME_WORKERS - 1)
                                   ? (tiled_pixels - offset)
                                   : chunk;
            SDL_SetAtomicInt(&job->copy_go, 1);
        }
        PS5_CopyScanoutRange(dst, tiled, chunk);
        for (int i = 0; i < PS5_GAME_WORKERS; ++i) {
            while (SDL_GetAtomicInt(&ps5_game_jobs[i].go)) {
                _mm_pause();
            }
        }
        _mm_sfence();
    } else {
        PS5_DrawGameBand(src, src_stride, tiled, 0, 480);
        if (tiled != dst) {
            PS5_CopyScanout(dst, tiled, tiled_pixels);
        }
    }
}

/* The game thread kicks this and returns. The next frame's logic overlaps
   the expand, the scanout copy, and the flip wait. */
typedef struct PS5_PresentJob {
    const uint32_t *src;
    int src_stride;
    uint32_t *dst;
    int handle;
    struct kevent *queue;
    uint8_t index;
    uint32_t frame_id;
} PS5_PresentJob;

static PS5_PresentJob ps5_present_job;
static pthread_t ps5_present_thread;
static SDL_AtomicInt ps5_present_busy;
static SDL_AtomicInt ps5_present_stop;
static int ps5_present_started;
static int ps5_present_error;

static int PS5_RunPresentJob(const PS5_PresentJob *job)
{
    if (ps5_flip_pending) {
        struct kevent event;
        int count = 0;
        uint timeout = 1000000u;
        if (sceKernelWaitEqueue(job->queue, &event, 1, &count, &timeout) != 0) {
            return 0;
        }
        ps5_flip_pending = 0;
    }
    PS5_DrawGameTiles(job->src, job->src_stride, job->dst);
    if (sceVideoOutSubmitFlip(job->handle, (int)job->index, 1,
                              (int64_t)job->frame_id) != 0) {
        return 0;
    }
    ps5_flip_pending = 1;
    return 1;
}

static void *PS5_PresentThread(void *arg)
{
    (void)arg;
    while (!SDL_GetAtomicInt(&ps5_present_stop)) {
        PS5_PresentJob job;
        if (!SDL_GetAtomicInt(&ps5_present_busy)) {
            sceKernelUsleep(250);
            continue;
        }
        job = ps5_present_job;
        if (!PS5_RunPresentJob(&job)) {
            ps5_present_error = 1;
        }
        SDL_SetAtomicInt(&ps5_present_busy, 0);
    }
    return NULL;
}

__attribute__((visibility("default")))
void HAMOOPI_PS5_FinishPresent(void)
{
    if (!ps5_present_started) {
        return;
    }
    while (SDL_GetAtomicInt(&ps5_present_busy)) {
        _mm_pause();
    }
}

static int PS5_KickGamePresent(PS5_DeviceData *device, const uint32_t *src,
                               int src_stride, uint8_t index)
{
    PS5_PresentJob job;

    if (!ps5_present_started) {
        if (pthread_create(&ps5_present_thread, NULL, PS5_PresentThread, NULL) != 0) {
            job.src = src;
            job.src_stride = src_stride;
            job.dst = (uint32_t *)device->vbuf[index].data;
            job.handle = device->handle;
            job.queue = device->evt_queue;
            job.index = index;
            job.frame_id = device->frame_id;
            if (!PS5_RunPresentJob(&job)) {
                return 0;
            }
            ++device->frame_id;
            return 1;
        }
        ps5_present_started = 1;
    }
    HAMOOPI_PS5_FinishPresent();
    if (ps5_present_error) {
        return 0;
    }
    ps5_present_job.src = src;
    ps5_present_job.src_stride = src_stride;
    ps5_present_job.dst = (uint32_t *)device->vbuf[index].data;
    ps5_present_job.handle = device->handle;
    ps5_present_job.queue = device->evt_queue;
    ps5_present_job.index = index;
    ps5_present_job.frame_id = device->frame_id;
    ++device->frame_id;
    SDL_SetAtomicInt(&ps5_present_busy, 1);
    return 1;
}
/* hamoopi: tile draw end */
