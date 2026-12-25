/* The part of okplay's game API that rr_fix.c implements; see src/features/okplay_game.h for the whole of it. */
#ifndef RR95_ONLINE_OKPLAY_GAME_H
#define RR95_ONLINE_OKPLAY_GAME_H

#include <stdint.h>

#define OKPLAY_RR_HISTORY 1
#define OKPLAY_RR_OWNERS 2

int okplay_rr_fixes(void);
void okplay_rr_report(int rider, int32_t step, int32_t across, int32_t height, uint32_t now);
uint32_t okplay_rr_pre(int rider, uint32_t now);
void okplay_rr_post(int rider, int32_t *pose, uint32_t now, int ai);

#endif
