#ifndef RR95_TOUCH_CONTROLS_H
#define RR95_TOUCH_CONTROLS_H

#include "rr95/platform.h"
#include "rr95/settings.h"

#include <stdbool.h>
#include <stdint.h>

/* On-screen controls for touch screens: src/touch decides, this feature connects it to the game. */

typedef enum RRTouchText {
    RR_TOUCH_TEXT_GAS, RR_TOUCH_TEXT_BRAKE, RR_TOUCH_TEXT_SWING, RR_TOUCH_TEXT_KICK, RR_TOUCH_TEXT_BACKHAND,
    RR_TOUCH_TEXT_NITRO, RR_TOUCH_TEXT_TAUNT, RR_TOUCH_TEXT_DISMOUNT, RR_TOUCH_TEXT_RESUME, RR_TOUCH_TEXT_OPTIONS,
    RR_TOUCH_TEXT_QUIT, RR_TOUCH_TEXT_DONE, RR_TOUCH_TEXT_RESET, RR_TOUCH_TEXT_EDIT_HINT, RR_TOUCH_TEXT_TITLE,
    RR_TOUCH_TEXT_STEERING, RR_TOUCH_TEXT_SENSITIVITY, RR_TOUCH_TEXT_AUTO_GAS, RR_TOUCH_TEXT_SIZE,
    RR_TOUCH_TEXT_OPACITY, RR_TOUCH_TEXT_VIBRATION, RR_TOUCH_TEXT_LEFT_HANDED, RR_TOUCH_TEXT_STICK,
    RR_TOUCH_TEXT_BUTTONS, RR_TOUCH_TEXT_TILT, RR_TOUCH_TEXT_MOVE, RR_TOUCH_TEXT_DEFAULTS,
    RR_TOUCH_TEXT_EXIT_TITLE, RR_TOUCH_TEXT_CANCEL, RR_TOUCH_TEXT_EXIT, RR_TOUCH_TEXTS
} RRTouchText;

bool rr95_touch_startup(RRSettings *settings);
void rr95_touch_shutdown(void);
/* True when the event was the controls' and the game must not see it. */
bool rr95_touch_event(const RREvent *event);
void rr95_touch_pump(void);
uint32_t rr95_touch_poll(uint32_t input);
/* pausing: another feature already asked the race to pause for this change. */
void rr95_touch_focus(bool focused, bool pausing);
/* The text in the game's language and character set, valid until the language changes. */
const char *rr95_touch_text(RRTouchText text);
/* Test only: a finger at a point given in thousandths of the screen, down for hold_ms. */
bool rr95_touch_add_press(const char *spec);

#endif
