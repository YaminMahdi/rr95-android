#ifndef RR95_INPUT_SOURCE_H
#define RR95_INPUT_SOURCE_H

#include <stdbool.h>

#include "rr95/platform.h"

void rr_input_source_reset(void);
void rr_input_source_event(const RREvent *event);
void rr_input_source_pad(const RRPadState *pad);
bool rr_input_source_controller(void);
/* Unlike the default choice for prompts, this requires input from the selected pad. */
uint32_t rr_input_source_active_pad(void);
/* On-screen controls count as neither keyboard nor controller, so no button prompts fit them. */
void rr_input_source_set_touch(bool touch);
bool rr_input_source_touch(void);
/* What should rumble: the controller in use, or the device itself under on-screen controls. */
uint32_t rr_input_source_rumble_device(void);

#endif
