#ifndef RR95_SUSPEND_H
#define RR95_SUSPEND_H

#include <stdbool.h>
#include <stdint.h>

/* The clock behind GetTickCount and QueryPerformanceCounter. */
uint64_t rr95_app_ns(void);
void rr95_app_suspend(bool suspended);
/* Follows the background and foreground events of a phone's app lifecycle. Call after SDL_Init. */
bool rr95_app_watch_suspension(void);

#endif
