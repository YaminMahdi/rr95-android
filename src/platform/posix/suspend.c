#include "internal.h"

#include <SDL3/SDL.h>
#include <stdatomic.h>

/* The game's clocks leave out the time a phone keeps the app in the background, so a race,
 * its music and its timers carry on from where they stopped. One value holds the whole state
 * for lock-free readers: the time left out so far, or the negated frozen time while suspended. */
static _Atomic int64_t state;

uint64_t rr95_app_ns(void)
{
    int64_t now = atomic_load(&state);
    return now < 0 ? (uint64_t)-now : rr95_monotonic_ns() - (uint64_t)now;
}

void rr95_app_suspend(bool suspended)
{
    int64_t now = atomic_load(&state);
    if (suspended == (now < 0)) return;
    int64_t clock = (int64_t)rr95_monotonic_ns();
    atomic_store(&state, suspended ? now - clock : clock + now);
}

static bool SDLCALL watch(void *user, SDL_Event *event)
{
    (void)user;
    if (event->type == SDL_EVENT_DID_ENTER_BACKGROUND) rr95_app_suspend(true);
    else if (event->type == SDL_EVENT_WILL_ENTER_FOREGROUND) rr95_app_suspend(false);
    return true;
}

bool rr95_app_watch_suspension(void)
{
    return SDL_AddEventWatch(watch, NULL);
}
