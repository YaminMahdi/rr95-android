#ifndef RR95_TILT_H
#define RR95_TILT_H

#include <SDL3/SDL.h>

/* Quarter turns from portrait, in the order Android counts its screen rotations. */
static inline int rr_quarter_turns(SDL_DisplayOrientation orientation)
{
    switch (orientation) {
    case SDL_ORIENTATION_LANDSCAPE: return 1;
    case SDL_ORIENTATION_PORTRAIT_FLIPPED: return 2;
    case SDL_ORIENTATION_LANDSCAPE_FLIPPED: return 3;
    default: return 0;
    }
}

/* How far the screen's right edge dips, in degrees, from an accelerometer at rest. The sensor's axes
 * belong to the device, x to its right and y up as it is naturally held: upright for a phone, on its
 * side for many tablets. Measured against the whole of gravity, so leaning the screen back does not steer. */
static inline float rr_tilt_degrees(const float at_rest[3], SDL_DisplayOrientation natural, SDL_DisplayOrientation current)
{
    float right = at_rest[0], up = at_rest[1];
    switch ((rr_quarter_turns(current) - rr_quarter_turns(natural) + 4) % 4) {
    case 1: right = -at_rest[1]; up = at_rest[0]; break;
    case 2: right = -at_rest[0]; up = -at_rest[1]; break;
    case 3: right = at_rest[1]; up = -at_rest[0]; break;
    default: break;
    }
    float level = SDL_sqrtf(up * up + at_rest[2] * at_rest[2]);
    return SDL_atan2f(-right, level) * (180 / SDL_PI_F);
}

#endif
