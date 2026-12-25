#ifndef RR95_TOUCH_BRIDGE_H
#define RR95_TOUCH_BRIDGE_H

#include <stdint.h>

/* Adds what the on-screen controls hold to the race input bits; the analog axes are set directly. */
uint32_t rr95_touch_poll(uint32_t input);

#endif
