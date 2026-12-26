#ifndef RR95_TOUCH_ART_H
#define RR95_TOUCH_ART_H

#include <stdint.h>

/* The on-screen controls' pictures, drawn from outlines at whatever size the screen needs. Every
 * function writes 8-bit coverage into rows pitch bytes apart. */

typedef enum RRTouchIcon {
    RR_TOUCH_ICON_GAS,
    RR_TOUCH_ICON_BRAKE,
    RR_TOUCH_ICON_SWING,
    RR_TOUCH_ICON_KICK,
    RR_TOUCH_ICON_BACKHAND,
    RR_TOUCH_ICON_NITRO,
    RR_TOUCH_ICON_TAUNT,
    RR_TOUCH_ICON_DISMOUNT,
    RR_TOUCH_ICON_PAUSE,
    RR_TOUCH_ICON_BACK,
    RR_TOUCH_ICON_OPTIONS,
    RR_TOUCH_ICON_PLAY,
    RR_TOUCH_ICON_QUIT,
    RR_TOUCH_ICON_LEFT,
    RR_TOUCH_ICON_RIGHT,
    RR_TOUCH_ICON_EXIT,
    RR_TOUCH_ICON_UP,
    RR_TOUCH_ICON_DOWN,
    RR_TOUCH_ICON_OK,
    RR_TOUCH_ICONS
} RRTouchIcon;

void rr_touch_draw_icon(RRTouchIcon icon, uint8_t *alpha, int size, int pitch);
/* A rounded box with fully round ends; stroke 0 fills it. */
void rr_touch_draw_pill(uint8_t *alpha, int width, int height, int pitch, float stroke);

#endif
