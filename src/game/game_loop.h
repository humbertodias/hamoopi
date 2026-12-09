#ifndef HAMOOPI_GAME_LOOP_H
#define HAMOOPI_GAME_LOOP_H

int game_initialize(void);
void game_restart(void);
void game_run_frame(void);
int game_should_quit(void);
void game_shutdown(void);

#endif
