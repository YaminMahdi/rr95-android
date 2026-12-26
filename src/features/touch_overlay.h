#ifndef RR95_TOUCH_OVERLAY_H
#define RR95_TOUCH_OVERLAY_H

#include "../touch/touch_core.h"

/* Draws the on-screen controls through the renderer's sprite layers. */

typedef enum RRTouchPanelAction {
    RR_TOUCH_PANEL_NONE,
    RR_TOUCH_PANEL_CHANGED, /* The options passed in were edited. */
    RR_TOUCH_PANEL_MOVE,
    RR_TOUCH_PANEL_EXIT,
    RR_TOUCH_PANEL_CLOSE
} RRTouchPanelAction;

void rr95_touch_overlay_show(const RRTouch *touch, int nitro_left, uint64_t now);
void rr95_touch_overlay_hide(void);
void rr95_touch_overlay_shutdown(void);

void rr95_touch_panel_show(const RRTouchOptions *options, bool vibration, const RRTouchView *view, float unit,
                           bool confirming_exit);
void rr95_touch_panel_hide(void);
bool rr95_touch_outside_exit(float x, float y);
/* Forgets a finger whose lift may never arrive. */
void rr95_touch_panel_release(void);
RRTouchPanelAction rr95_touch_panel_down(int64_t id, float x, float y, RRTouchOptions *options, bool *vibration);
RRTouchPanelAction rr95_touch_panel_move(int64_t id, float x, float y, RRTouchOptions *options);
RRTouchPanelAction rr95_touch_panel_up(int64_t id, float x, float y);

#endif
