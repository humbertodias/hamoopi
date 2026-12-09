#include "game/game_loop.h"
#include "game/globals.h"
#include "game/sdl/platform.h"
#include "game/sdl/platform_host.h"

int main(void) {
    if (game_initialize() != 0) {
        return 1;
    }

    while (!game_should_quit() && platform_host_should_continue()) {
        int limit_fps = platform_host_software_fps_limit();
        uint64_t frame_begin = limit_fps ? platform_get_ticks() : 0;

        game_run_frame();

        if (limit_fps) {
            uint64_t frame_time = platform_get_ticks() - frame_begin;
            uint64_t target_frame_time = Ctrl_FPS > 0 ? 1000 / Ctrl_FPS : 1000;
            if (frame_time < target_frame_time) {
                platform_rest((int)(target_frame_time - frame_time));
            }
        }
    }

    game_shutdown();
    return 0;
}
