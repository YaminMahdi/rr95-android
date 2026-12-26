#include "touch_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    TAP_HOLD_MS = 60,        /* A quick tap still lasts for a few race frames. */
    GAS_LINGER_MS = 180,     /* The thumb leaving the gas for an attack button. */
    GAS_CARRY_MS = 450,      /* The thumb returning to the gas afterward. */
    BUTTON_LEAN_MS = 350,    /* Holding a steering button this long leans into the turn. */
    SKIP_GUARD_MS = 1200,    /* Taps meant for the race do not skip what follows it. */
    PAD_HOLD_MS = 340,       /* A held D-pad direction waits this long before it repeats, */
    PAD_REPEAT_MS = 140      /* then steps this often. */
};

/* The layout is drawn for a phone screen 390 units high; tablets keep thumb-sized controls. */
static const float LAYOUT_HEIGHT = 390, LAYOUT_WIDTH = 600, TABLET_DENSITY = 1.3f;
static const float STICK_DEADZONE = 0.07f, STICK_FOLLOW = 1.4f;
static const float LEAN_ON = 1.0f, LEAN_OFF = 0.88f, WALK_ON = 0.35f;
static const float TOUCH_SLOP = 1.22f, TILT_FULL = 26, TILT_DEADZONE = 1.5f;
/* The menu D-pad: arms this far from its center and this big, in layout units. A press counts out
 * to PAD_SLOP times its reach, a held thumb keeps steering out to PAD_DRAG, and its middle is dead. */
static const float PAD_ARM = 44, PAD_ARM_RADIUS = 25, PAD_SLOP = 1.15f, PAD_DRAG = 1.9f, PAD_DEAD = 0.2f;
static const float PAD_SHRINK_MOST = 0.72f;

static float clamp(float value, float low, float high)
{
    return value < low ? low : value > high ? high : value;
}

static int clamp_int(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

void rr_touch_default_options(RRTouchOptions *options)
{
    memset(options, 0, sizeof *options);
    options->steering = RR_TOUCH_STEER_STICK;
    options->sensitivity = 100;
    options->size = 100;
    options->opacity = 55;
}

void rr_touch_clean_options(RRTouchOptions *options)
{
    if ((int)options->steering < 0 || options->steering >= RR_TOUCH_STEER_KINDS) options->steering = RR_TOUCH_STEER_STICK;
    options->sensitivity = clamp_int(options->sensitivity, RR_TOUCH_SENSITIVITY_MIN, RR_TOUCH_SENSITIVITY_MAX);
    options->size = clamp_int(options->size, RR_TOUCH_SIZE_MIN, RR_TOUCH_SIZE_MAX);
    options->opacity = clamp_int(options->opacity, RR_TOUCH_OPACITY_MIN, RR_TOUCH_OPACITY_MAX);
    for (int i = 0; i < RR_TOUCH_MOVABLE; ++i)
        for (int axis = 0; axis < 2; ++axis)
            options->offset[i][axis] =
                (int16_t)clamp_int(options->offset[i][axis], -RR_TOUCH_OFFSET_LIMIT, RR_TOUCH_OFFSET_LIMIT);
}

static bool racing_mode(RRTouchMode mode)
{
    return mode == RR_TOUCH_MODE_RIDE || mode == RR_TOUCH_MODE_WALK || mode == RR_TOUCH_MODE_EDIT;
}

static bool wanted(const RRTouch *touch, RRTouchControl control)
{
    RRTouchMode mode = touch->game.mode;
    /* The options panel shows the race controls behind it, so size and opacity can be judged. */
    bool ride = mode == RR_TOUCH_MODE_RIDE || mode == RR_TOUCH_MODE_EDIT || mode == RR_TOUCH_MODE_PANEL;
    switch (control) {
    case RR_TOUCH_STICK:
        return mode == RR_TOUCH_MODE_WALK || (ride && touch->options.steering == RR_TOUCH_STEER_STICK);
    case RR_TOUCH_LEFT:
    case RR_TOUCH_RIGHT: return ride && touch->options.steering == RR_TOUCH_STEER_BUTTONS;
    case RR_TOUCH_GAS: return ride && !touch->options.auto_gas;
    case RR_TOUCH_BRAKE:
    case RR_TOUCH_SWING:
    case RR_TOUCH_KICK:
    case RR_TOUCH_BACKHAND:
    case RR_TOUCH_NITRO:
    case RR_TOUCH_TAUNT: return ride;
    case RR_TOUCH_DISMOUNT: return mode == RR_TOUCH_MODE_EDIT || (ride && touch->game.can_dismount);
    case RR_TOUCH_PAUSE: return racing_mode(mode);
    case RR_TOUCH_BACK:
    case RR_TOUCH_EXIT:
    case RR_TOUCH_OK:
    case RR_TOUCH_PAD_UP:
    case RR_TOUCH_PAD_DOWN:
    case RR_TOUCH_PAD_LEFT:
    case RR_TOUCH_PAD_RIGHT: return mode == RR_TOUCH_MODE_MENU;
    case RR_TOUCH_OPTIONS: return mode == RR_TOUCH_MODE_MENU || mode == RR_TOUCH_MODE_PAUSED;
    case RR_TOUCH_RESUME:
    case RR_TOUCH_QUIT: return mode == RR_TOUCH_MODE_PAUSED;
    case RR_TOUCH_EDIT_DONE:
    case RR_TOUCH_EDIT_RESET: return mode == RR_TOUCH_MODE_EDIT;
    default: return false;
    }
}

/* Offsets from the corner the hand holds, for a right-handed player: x from the right edge for the
 * action thumb and from the left edge for the steering thumb, y from the bottom. */
typedef struct Spot {
    float x, y, radius;
    bool steering_side, top;
} Spot;

static const Spot spots[RR_TOUCH_MOVABLE] = {
    [RR_TOUCH_STICK] = {104, 98, 58, true, false},     [RR_TOUCH_LEFT] = {62, 74, 44, true, false},
    [RR_TOUCH_RIGHT] = {166, 74, 44, true, false},     [RR_TOUCH_GAS] = {76, 76, 48, false, false},
    [RR_TOUCH_BRAKE] = {206, 46, 35, false, false},    [RR_TOUCH_SWING] = {172, 128, 37, false, false},
    [RR_TOUCH_KICK] = {102, 186, 34, false, false},    [RR_TOUCH_BACKHAND] = {37, 207, 31, false, false},
    [RR_TOUCH_NITRO] = {258, 118, 29, false, false},   [RR_TOUCH_TAUNT] = {186, 214, 24, false, false},
    [RR_TOUCH_DISMOUNT] = {46, 216, 28, true, false},  [RR_TOUCH_PAUSE] = {32, 32, 21, false, true},
};

/* Keeps a round control on the screen and out of the cutout. */
static void fit_round(const RRTouchView *view, float radius, float *x, float *y)
{
    float left = view->inset_left + radius, right = view->width - view->inset_right - radius;
    float top = view->inset_top + radius, bottom = view->height - view->inset_bottom - radius;
    *x = clamp(*x, left, fmaxf(left, right));
    *y = clamp(*y, top, fmaxf(top, bottom));
}

static void place_round(RRTouch *touch, RRTouchControl control, float x, float y, float radius)
{
    radius = fmaxf(radius, 1);
    fit_round(&touch->view, radius, &x, &y);
    touch->places[control] = (RRTouchPlace){wanted(touch, control), x, y, radius, radius};
}

static void place_pill(RRTouch *touch, RRTouchControl control, float x, float y, float rx, float ry)
{
    touch->places[control] = (RRTouchPlace){wanted(touch, control), x, y, rx, ry};
}

static float scale_of(const RRTouch *touch)
{
    const RRTouchView *view = &touch->view;
    float unit = (view->height - view->inset_top - view->inset_bottom) / LAYOUT_HEIGHT;
    /* A split screen can be narrower than the reach of both hands. */
    unit = fminf(unit, (view->width - view->inset_left - view->inset_right) / LAYOUT_WIDTH);
    if (view->density > 0) unit = fminf(unit, view->density * TABLET_DENSITY);
    return fmaxf(unit, 0.25f);
}

/* Where a control sits before the player moves it. */
static void home_of(const RRTouch *touch, RRTouchControl control, float *x, float *y, float *radius)
{
    const RRTouchView *view = &touch->view;
    const Spot *spot = &spots[control];
    float spread = spot->top ? touch->unit : touch->spread;
    float size = spot->top ? touch->unit : touch->button_unit;
    bool at_left = spot->steering_side != touch->options.left_handed;
    *x = at_left ? view->inset_left + spot->x * spread : view->width - view->inset_right - spot->x * spread;
    *y = spot->top ? view->inset_top + spot->y * spread : view->height - view->inset_bottom - spot->y * spread;
    *radius = spot->radius * size;
}

/* Room beside the menu picture: centered in it when the controls fit, otherwise near the edge. */
static float from_edge(float room, float reach, float margin)
{
    return room >= 2 * reach + margin ? fminf(room / 2, reach * 1.6f) : reach + margin / 2;
}

/* The D-pad sits under the steering thumb and OK and Back under the other, like a controller. */
static void lay_out_pad(RRTouch *touch, float left_room, float right_room)
{
    const RRTouchView *view = &touch->view;
    float size = touch->unit * (float)touch->options.size / 100;
    float need = (2 * (PAD_ARM + PAD_ARM_RADIUS) + 12) * size, room = fminf(left_room, right_room);
    /* Shrink a little to stay beside the picture, then overlap it rather than get too small to hit. */
    if (room < need) size *= fmaxf(room / need, PAD_SHRINK_MOST);
    float reach = (PAD_ARM + PAD_ARM_RADIUS) * size, margin = 12 * size;
    bool pad_left = !touch->options.left_handed;
    float pad_x = pad_left ? view->inset_left + from_edge(left_room, reach, margin)
                           : view->width - view->inset_right - from_edge(right_room, reach, margin);
    float buttons_x = pad_left ? view->width - view->inset_right - from_edge(right_room, reach, margin)
                               : view->inset_left + from_edge(left_room, reach, margin);
    float y = view->height - view->inset_bottom - reach - 22 * size;
    pad_x = clamp(pad_x, view->inset_left + reach, fmaxf(view->inset_left + reach, view->width - view->inset_right - reach));
    y = fmaxf(y, view->inset_top + reach);
    touch->pad_x = pad_x;
    touch->pad_y = y;
    touch->pad_reach = reach;
    float arm = PAD_ARM * size, radius = PAD_ARM_RADIUS * size;
    place_round(touch, RR_TOUCH_PAD_UP, pad_x, y - arm, radius);
    place_round(touch, RR_TOUCH_PAD_DOWN, pad_x, y + arm, radius);
    place_round(touch, RR_TOUCH_PAD_LEFT, pad_x - arm, y, radius);
    place_round(touch, RR_TOUCH_PAD_RIGHT, pad_x + arm, y, radius);
    /* OK is the larger button toward the outer edge, Back up and in from it. */
    float out = pad_left ? 1.0f : -1.0f;
    place_round(touch, RR_TOUCH_OK, buttons_x + out * 24 * size, y + 20 * size, 31 * size);
    place_round(touch, RR_TOUCH_BACK, buttons_x - out * 28 * size, y - 32 * size, 25 * size);
}

static void lay_out(RRTouch *touch)
{
    const RRTouchView *view = &touch->view;
    if (view->width <= 0 || view->height <= 0) {
        for (int i = 0; i < RR_TOUCH_CONTROLS; ++i) touch->places[i].shown = false;
        return;
    }
    float unit = touch->unit = scale_of(touch), size = unit * (float)touch->options.size / 100;
    /* Reserve the top row for pause and the editor. The bottom controls reach 244 units up. */
    float across = (view->width - view->inset_left - view->inset_right) / LAYOUT_WIDTH;
    float up = (view->height - view->inset_top - view->inset_bottom - 56 * unit) / 246;
    touch->spread = fminf(size, fmaxf(unit, fminf(across, up)));
    /* A little extra size fits in the gaps even when the centers cannot spread further. */
    touch->button_unit = fminf(size, touch->spread * 1.05f);
    float mirror = touch->options.left_handed ? -1.0f : 1.0f;
    for (int i = 0; i < RR_TOUCH_MOVABLE; ++i) {
        float x, y, radius;
        home_of(touch, (RRTouchControl)i, &x, &y, &radius);
        place_round(touch, (RRTouchControl)i, x + mirror * touch->options.offset[i][0] * view->height / 1000,
                    y + touch->options.offset[i][1] * view->height / 1000, radius);
    }
    touch->stick_radius = touch->places[RR_TOUCH_STICK].rx;
    if (!touch->stick_held) {
        touch->stick_x = touch->knob_x = touch->places[RR_TOUCH_STICK].x;
        touch->stick_y = touch->knob_y = touch->places[RR_TOUCH_STICK].y;
    }
    /* Exit and the options in the top corners, beside the menu picture when there is room. */
    float r = 25 * unit, edge = 34 * unit;
    float left_room = view->picture_left - view->inset_left, right_room = view->width - view->inset_right - view->picture_right;
    place_round(touch, RR_TOUCH_EXIT, view->inset_left + (left_room > edge * 2 ? fminf(left_room / 2, edge * 1.6f) : edge),
                view->inset_top + edge, r);
    float options_x = view->width - view->inset_right - (right_room > edge * 2 ? fminf(right_room / 2, edge * 1.6f) : edge);
    float options_y = view->inset_top + edge;
    lay_out_pad(touch, fmaxf(left_room, 0), fmaxf(right_room, 0));
    float middle = view->width / 2, row = view->height * 0.80f;
    if (touch->game.mode == RR_TOUCH_MODE_PAUSED) {
        float rx = 78 * unit, ry = 25 * unit, gap = 2 * rx + 14 * unit;
        place_pill(touch, RR_TOUCH_RESUME, middle - gap, row, rx, ry);
        place_pill(touch, RR_TOUCH_OPTIONS, middle, row, rx, ry);
        place_pill(touch, RR_TOUCH_QUIT, middle + gap, row, rx, ry);
    } else {
        place_round(touch, RR_TOUCH_OPTIONS, options_x, options_y, r);
        place_pill(touch, RR_TOUCH_RESUME, middle, row, 0, 0);
        place_pill(touch, RR_TOUCH_QUIT, middle, row, 0, 0);
    }
    place_pill(touch, RR_TOUCH_EDIT_DONE, middle - 76 * unit, view->inset_top + 34 * unit, 68 * unit, 22 * unit);
    place_pill(touch, RR_TOUCH_EDIT_RESET, middle + 76 * unit, view->inset_top + 34 * unit, 68 * unit, 22 * unit);
    touch->changed = true;
}

void rr_touch_start(RRTouch *touch, const RRTouchOptions *options)
{
    memset(touch, 0, sizeof *touch);
    if (options) touch->options = *options;
    else rr_touch_default_options(&touch->options);
    rr_touch_clean_options(&touch->options);
    touch->edited = RR_TOUCH_NONE;
    touch->pad_held = RR_TOUCH_NONE;
}

void rr_touch_set_options(RRTouch *touch, const RRTouchOptions *options)
{
    RRTouchOptions clean = *options;
    rr_touch_clean_options(&clean);
    if (!memcmp(&clean, &touch->options, sizeof clean)) return;
    if (clean.steering != touch->options.steering || clean.left_handed != touch->options.left_handed)
        rr_touch_release_all(touch);
    touch->options = clean;
    lay_out(touch);
}

void rr_touch_set_view(RRTouch *touch, const RRTouchView *view)
{
    if (!memcmp(view, &touch->view, sizeof *view)) return;
    bool resized = view->width != touch->view.width || view->height != touch->view.height;
    touch->view = *view;
    if (resized) rr_touch_release_all(touch);
    lay_out(touch);
}

void rr_touch_set_game(RRTouch *touch, const RRTouchGame *game, uint64_t now)
{
    RRTouchMode before = touch->game.mode;
    if (game->mode == before && game->can_dismount == touch->game.can_dismount &&
        game->nitro_ready == touch->game.nitro_ready)
        return;
    touch->game = *game;
    if (game->mode != before) {
        touch->mode_since = now;
        bool thrown = (before == RR_TOUCH_MODE_RIDE && game->mode == RR_TOUCH_MODE_WALK) ||
                      (before == RR_TOUCH_MODE_WALK && game->mode == RR_TOUCH_MODE_RIDE);
        /* Falling off keeps the thumbs where they are; other changes start with none down. */
        if (!thrown) rr_touch_release_all(touch);
        memset(touch->hold_until, 0, sizeof touch->hold_until);
        touch->gas_until = 0;
    }
    lay_out(touch);
}

void rr_touch_set_tilt(RRTouch *touch, float degrees_right)
{
    touch->tilt = degrees_right;
}

void rr_touch_release_all(RRTouch *touch)
{
    memset(touch->fingers, 0, sizeof touch->fingers);
    memset(touch->hold_until, 0, sizeof touch->hold_until);
    touch->gas_until = 0;
    touch->stick_held = false;
    touch->stick_lean = 0;
    touch->steer_button = 0;
    touch->edited = RR_TOUCH_NONE;
    touch->pad_held = RR_TOUCH_NONE;
    touch->stick_x = touch->knob_x = touch->places[RR_TOUCH_STICK].x;
    touch->stick_y = touch->knob_y = touch->places[RR_TOUCH_STICK].y;
    touch->changed = true;
}

static bool is_command(RRTouchControl control)
{
    return control >= RR_TOUCH_PAUSE && control <= RR_TOUCH_OK;
}

static bool is_pad(RRTouchControl control)
{
    return control >= RR_TOUCH_PAD_UP && control <= RR_TOUCH_PAD_RIGHT;
}

/* The D-pad is one disc split into four by the diagonals, so a thumb can roll between directions. */
static RRTouchControl pad_hit(const RRTouch *touch, float x, float y, float stretch)
{
    if (!touch->places[RR_TOUCH_PAD_UP].shown || touch->pad_reach <= 0) return RR_TOUCH_NONE;
    float dx = x - touch->pad_x, dy = y - touch->pad_y, span = hypotf(dx, dy);
    if (span > touch->pad_reach * stretch || span < touch->pad_reach * PAD_DEAD) return RR_TOUCH_NONE;
    if (fabsf(dx) > fabsf(dy)) return dx < 0 ? RR_TOUCH_PAD_LEFT : RR_TOUCH_PAD_RIGHT;
    return dy < 0 ? RR_TOUCH_PAD_UP : RR_TOUCH_PAD_DOWN;
}

static bool on_pad(const RRTouch *touch, float x, float y)
{
    return touch->places[RR_TOUCH_PAD_UP].shown &&
           hypotf(x - touch->pad_x, y - touch->pad_y) <= touch->pad_reach * PAD_SLOP;
}

static bool is_action(RRTouchControl control)
{
    return control == RR_TOUCH_SWING || control == RR_TOUCH_KICK || control == RR_TOUCH_BACKHAND ||
           control == RR_TOUCH_NITRO || control == RR_TOUCH_TAUNT;
}

/* The control nearest its own center, so neighbors with overlapping slop share the space fairly. */
static RRTouchControl hit(const RRTouch *touch, float x, float y)
{
    RRTouchControl best = RR_TOUCH_NONE;
    float nearest = 1;
    for (int i = 0; i < RR_TOUCH_CONTROLS; ++i) {
        const RRTouchPlace *place = &touch->places[i];
        if (!place->shown || i == RR_TOUCH_STICK || is_pad((RRTouchControl)i) || place->rx <= 0) continue;
        float slop = i < RR_TOUCH_MOVABLE ? TOUCH_SLOP : 1.1f, distance;
        float dx = fabsf(x - place->x), dy = fabsf(y - place->y);
        if (place->rx == place->ry) distance = sqrtf(dx * dx + dy * dy) / (place->rx * slop);
        else distance = fmaxf(dx / (place->rx * slop), dy / (place->ry * slop * 1.15f));
        if (distance < nearest) {
            nearest = distance;
            best = (RRTouchControl)i;
        }
    }
    return best != RR_TOUCH_NONE ? best : pad_hit(touch, x, y, PAD_SLOP);
}

static bool in_stick_zone(const RRTouch *touch, float x, float y)
{
    if (!touch->places[RR_TOUCH_STICK].shown || touch->game.mode == RR_TOUCH_MODE_EDIT) return false;
    float across = touch->options.left_handed ? touch->view.width - x : x;
    return across < touch->view.width * 0.42f && y > touch->view.height * 0.2f;
}

bool rr_touch_owns(const RRTouch *touch, float x, float y)
{
    switch (touch->game.mode) {
    case RR_TOUCH_MODE_OFF: return false;
    case RR_TOUCH_MODE_MENU: return hit(touch, x, y) != RR_TOUCH_NONE || on_pad(touch, x, y);
    default: return true;
    }
}

static RRTouchFinger *finger_of(RRTouch *touch, int64_t id)
{
    for (int i = 0; i < RR_TOUCH_FINGERS; ++i)
        if (touch->fingers[i].used && touch->fingers[i].id == id) return &touch->fingers[i];
    return NULL;
}

static bool finger_on(const RRTouch *touch, RRTouchControl control)
{
    for (int i = 0; i < RR_TOUCH_FINGERS; ++i) {
        const RRTouchFinger *finger = &touch->fingers[i];
        if (finger->used && finger->over == control) return true;
    }
    return false;
}

static bool gas_held(const RRTouch *touch, uint64_t now)
{
    if (touch->options.auto_gas) return true;
    for (int i = 0; i < RR_TOUCH_FINGERS; ++i) {
        const RRTouchFinger *finger = &touch->fingers[i];
        if (finger->used && (finger->over == RR_TOUCH_GAS || finger->carries_gas ||
                             (finger->start == RR_TOUCH_GAS && finger->over != RR_TOUCH_BRAKE)))
            return true;
    }
    return now < touch->gas_until;
}

bool rr_touch_pressed(const RRTouch *touch, RRTouchControl control, uint64_t now)
{
    if (control == RR_TOUCH_STICK) return touch->stick_held;
    if (control == RR_TOUCH_GAS) {
        for (int i = 0; i < RR_TOUCH_FINGERS; ++i)
            if (touch->fingers[i].used && touch->fingers[i].start == RR_TOUCH_GAS &&
                touch->fingers[i].over != RR_TOUCH_BRAKE)
                return true;
    }
    return finger_on(touch, control) || now < touch->hold_until[control];
}

static void hold_stick(RRTouch *touch, float x, float y)
{
    float r = touch->stick_radius, dx = x - touch->stick_x, dy = y - touch->stick_y;
    float reach = sqrtf(dx * dx + dy * dy);
    if (reach > r * STICK_FOLLOW) {
        /* The base follows a thumb that wanders off, so turning back always answers at once. */
        float pull = (reach - r * STICK_FOLLOW) / reach;
        touch->stick_x += dx * pull;
        touch->stick_y += dy * pull;
        dx = x - touch->stick_x;
        dy = y - touch->stick_y;
        reach = r * STICK_FOLLOW;
    }
    float limit = reach > r ? r / reach : 1;
    touch->knob_x = touch->stick_x + dx * limit;
    touch->knob_y = touch->stick_y + dy * limit;
    float across = r > 0 ? dx / r : 0;
    int side = across < 0 ? -1 : 1, before = touch->stick_lean;
    if (fabsf(across) >= LEAN_ON) touch->stick_lean = side;
    else if (fabsf(across) < LEAN_OFF || touch->stick_lean != side) touch->stick_lean = 0;
    if (touch->game.mode == RR_TOUCH_MODE_RIDE && touch->stick_lean && touch->stick_lean != before) ++touch->ticks;
    touch->changed = true;
}

static void enter(RRTouch *touch, RRTouchFinger *finger, RRTouchControl control, uint64_t now)
{
    if (finger->over == control) return;
    bool gas = gas_held(touch, now);
    finger->over = control;
    touch->changed = true;
    if (control == RR_TOUCH_NONE) return;
    if (!is_command(control)) touch->hold_until[control] = now + TAP_HOLD_MS;
    if (is_action(control) && gas && !touch->options.auto_gas) finger->carries_gas = true;
    if (control == RR_TOUCH_BRAKE) {
        touch->gas_until = 0;
        for (int i = 0; i < RR_TOUCH_FINGERS; ++i) touch->fingers[i].carries_gas = false;
    }
    if (control == RR_TOUCH_LEFT || control == RR_TOUCH_RIGHT) {
        touch->steer_button = control == RR_TOUCH_LEFT ? -1 : 1;
        touch->steer_since = now;
    }
    ++touch->ticks;
}

static RRTouchCommand step_of(RRTouchControl control)
{
    switch (control) {
    case RR_TOUCH_PAD_UP: return RR_TOUCH_DO_UP;
    case RR_TOUCH_PAD_DOWN: return RR_TOUCH_DO_DOWN;
    case RR_TOUCH_PAD_LEFT: return RR_TOUCH_DO_LEFT;
    case RR_TOUCH_PAD_RIGHT: return RR_TOUCH_DO_RIGHT;
    default: return RR_TOUCH_DO_NOTHING;
    }
}

/* A D-pad direction steps the moment a thumb reaches it, then repeats while the thumb stays. */
static RRTouchCommand pad_step(RRTouch *touch, RRTouchFinger *finger, RRTouchControl control, uint64_t now)
{
    if (control == finger->over) return RR_TOUCH_DO_NOTHING;
    enter(touch, finger, control, now);
    touch->pad_finger = finger->id;
    touch->pad_held = control;
    touch->pad_due = now + PAD_HOLD_MS;
    return step_of(control);
}

RRTouchCommand rr_touch_repeat(RRTouch *touch, uint64_t now)
{
    if (touch->pad_held == RR_TOUCH_NONE || touch->game.mode != RR_TOUCH_MODE_MENU || now < touch->pad_due)
        return RR_TOUCH_DO_NOTHING;
    /* Keep the beat through a late frame, but do not catch up on a long stall. */
    touch->pad_due = now - touch->pad_due < PAD_REPEAT_MS ? touch->pad_due + PAD_REPEAT_MS : now + PAD_REPEAT_MS;
    return step_of(touch->pad_held);
}

RRTouchCommand rr_touch_down(RRTouch *touch, int64_t id, float x, float y, uint64_t now)
{
    if (touch->game.mode == RR_TOUCH_MODE_OFF) return RR_TOUCH_DO_NOTHING;
    if (touch->game.mode == RR_TOUCH_MODE_SKIP)
        return now - touch->mode_since >= SKIP_GUARD_MS ? RR_TOUCH_DO_SKIP : RR_TOUCH_DO_NOTHING;
    if (touch->game.mode == RR_TOUCH_MODE_PANEL) return RR_TOUCH_DO_NOTHING;
    RRTouchFinger *finger = finger_of(touch, id);
    for (int i = 0; !finger && i < RR_TOUCH_FINGERS; ++i)
        if (!touch->fingers[i].used) finger = &touch->fingers[i];
    if (!finger) return RR_TOUCH_DO_NOTHING;
    *finger = (RRTouchFinger){true, id, RR_TOUCH_NONE, RR_TOUCH_NONE, x, y, x, y, false};
    RRTouchControl control = hit(touch, x, y);
    if (touch->game.mode == RR_TOUCH_MODE_EDIT && control == RR_TOUCH_NONE) {
        const RRTouchPlace *stick = &touch->places[RR_TOUCH_STICK];
        if (stick->shown && hypotf(x - stick->x, y - stick->y) < stick->rx) control = RR_TOUCH_STICK;
    }
    if (touch->game.mode == RR_TOUCH_MODE_EDIT) {
        if (control < RR_TOUCH_MOVABLE && touch->edited == RR_TOUCH_NONE) {
            touch->edited = control;
            finger->start = finger->over = control;
            finger->start_x = x - touch->places[control].x;
            finger->start_y = y - touch->places[control].y;
            ++touch->ticks;
            touch->changed = true;
        } else if (control >= RR_TOUCH_MOVABLE) {
            finger->start = control;
            enter(touch, finger, control, now);
        }
        return RR_TOUCH_DO_NOTHING;
    }
    if (is_pad(control) || (control == RR_TOUCH_NONE && on_pad(touch, x, y))) {
        /* Any part of the D-pad, its dead middle too, makes this a D-pad thumb. */
        finger->start = RR_TOUCH_PAD_UP;
        return pad_step(touch, finger, control, now);
    }
    if (control == RR_TOUCH_NONE && !touch->stick_held && in_stick_zone(touch, x, y)) {
        finger->start = finger->over = RR_TOUCH_STICK;
        touch->stick_held = true;
        /* The stick appears under the thumb, a little inside the screen edges. */
        float edge = touch->stick_radius * 0.55f;
        touch->stick_x = clamp(x, touch->view.inset_left + edge, touch->view.width - touch->view.inset_right - edge);
        touch->stick_y = clamp(y, touch->view.inset_top + edge, touch->view.height - touch->view.inset_bottom - edge);
        touch->stick_lean = 0;
        ++touch->ticks;
        hold_stick(touch, x, y);
        return RR_TOUCH_DO_NOTHING;
    }
    finger->start = control;
    enter(touch, finger, control, now);
    return RR_TOUCH_DO_NOTHING;
}

static void drag_control(RRTouch *touch, RRTouchFinger *finger, float x, float y)
{
    int16_t *offset = touch->options.offset[touch->edited];
    float per_pixel = 1000 / touch->view.height, mirror = touch->options.left_handed ? -1.0f : 1.0f;
    float home_x, home_y, radius;
    home_of(touch, touch->edited, &home_x, &home_y, &radius);
    /* start is where the finger holds the control, measured from its center. */
    float target_x = x - finger->start_x, target_y = y - finger->start_y;
    fit_round(&touch->view, radius, &target_x, &target_y);
    offset[0] = (int16_t)clamp_int((int)lroundf(mirror * (target_x - home_x) * per_pixel), -RR_TOUCH_OFFSET_LIMIT,
                                   RR_TOUCH_OFFSET_LIMIT);
    offset[1] = (int16_t)clamp_int((int)lroundf((target_y - home_y) * per_pixel), -RR_TOUCH_OFFSET_LIMIT,
                                   RR_TOUCH_OFFSET_LIMIT);
    lay_out(touch);
}

RRTouchCommand rr_touch_move(RRTouch *touch, int64_t id, float x, float y, uint64_t now)
{
    RRTouchFinger *finger = finger_of(touch, id);
    if (!finger) return RR_TOUCH_DO_NOTHING;
    if (touch->game.mode == RR_TOUCH_MODE_EDIT && finger->start < RR_TOUCH_MOVABLE) {
        if (finger->start == touch->edited) drag_control(touch, finger, x, y);
        return RR_TOUCH_DO_NOTHING;
    }
    finger->x = x;
    finger->y = y;
    if (is_pad(finger->start)) return pad_step(touch, finger, pad_hit(touch, x, y, PAD_DRAG), now);
    if (finger->start == RR_TOUCH_STICK) {
        hold_stick(touch, x, y);
        return RR_TOUCH_DO_NOTHING;
    }
    RRTouchControl control = hit(touch, x, y);
    if (is_command(finger->start)) {
        /* A command fires on release, and only where it was pressed. */
        if (control != finger->start) control = RR_TOUCH_NONE;
        if (finger->over != control) {
            finger->over = control;
            touch->changed = true;
        }
        return RR_TOUCH_DO_NOTHING;
    }
    if (is_command(control)) control = RR_TOUCH_NONE;
    enter(touch, finger, control, now);
    return RR_TOUCH_DO_NOTHING;
}

static RRTouchCommand command_of(RRTouchControl control)
{
    switch (control) {
    case RR_TOUCH_PAUSE: return RR_TOUCH_DO_PAUSE;
    case RR_TOUCH_BACK: return RR_TOUCH_DO_BACK;
    case RR_TOUCH_OPTIONS: return RR_TOUCH_DO_OPTIONS;
    case RR_TOUCH_RESUME: return RR_TOUCH_DO_RESUME;
    case RR_TOUCH_QUIT: return RR_TOUCH_DO_QUIT;
    case RR_TOUCH_EDIT_DONE: return RR_TOUCH_DO_EDIT_DONE;
    case RR_TOUCH_EDIT_RESET: return RR_TOUCH_DO_EDIT_RESET;
    case RR_TOUCH_EXIT: return RR_TOUCH_DO_EXIT;
    case RR_TOUCH_OK: return RR_TOUCH_DO_OK;
    default: return RR_TOUCH_DO_NOTHING;
    }
}

RRTouchCommand rr_touch_up(RRTouch *touch, int64_t id, float x, float y, uint64_t now)
{
    RRTouchFinger *finger = finger_of(touch, id);
    if (!finger) return RR_TOUCH_DO_NOTHING;
    rr_touch_move(touch, id, x, y, now);
    RRTouchFinger ended = *finger;
    memset(finger, 0, sizeof *finger);
    touch->changed = true;
    if (touch->game.mode == RR_TOUCH_MODE_EDIT && ended.start == touch->edited) touch->edited = RR_TOUCH_NONE;
    if (ended.start == RR_TOUCH_STICK) {
        touch->stick_held = false;
        touch->stick_lean = 0;
        touch->stick_x = touch->knob_x = touch->places[RR_TOUCH_STICK].x;
        touch->stick_y = touch->knob_y = touch->places[RR_TOUCH_STICK].y;
        return RR_TOUCH_DO_NOTHING;
    }
    if (is_pad(ended.start)) {
        if (ended.id == touch->pad_finger) touch->pad_held = RR_TOUCH_NONE;
        return RR_TOUCH_DO_NOTHING;
    }
    if (is_command(ended.start) && touch->game.mode != RR_TOUCH_MODE_EDIT)
        return ended.over == ended.start ? command_of(ended.start) : RR_TOUCH_DO_NOTHING;
    if (touch->game.mode == RR_TOUCH_MODE_EDIT)
        return ended.start >= RR_TOUCH_MOVABLE && ended.over == ended.start ? command_of(ended.start) : RR_TOUCH_DO_NOTHING;
    if (ended.carries_gas) touch->gas_until = now + GAS_CARRY_MS;
    else if (ended.over != RR_TOUCH_BRAKE && (ended.over == RR_TOUCH_GAS || ended.start == RR_TOUCH_GAS))
        touch->gas_until = now + GAS_LINGER_MS;
    return RR_TOUCH_DO_NOTHING;
}

static int steer_from(float amount, float deadzone, int sensitivity)
{
    float size = fabsf(amount);
    if (size <= deadzone) return 0;
    size = fminf(1, (size - deadzone) / (1 - deadzone) * (float)sensitivity / 100);
    /* Fine near the middle, full at the rim. */
    size = 0.7f * size + 0.3f * size * size * size;
    int steer = (int)lroundf(size * RR_TOUCH_FULL_STEER);
    return amount < 0 ? -steer : steer;
}

void rr_touch_drive(RRTouch *touch, uint64_t now, RRTouchDrive *out)
{
    memset(out, 0, sizeof *out);
    if (touch->game.mode == RR_TOUCH_MODE_WALK) {
        if (!touch->stick_held || touch->stick_radius <= 0) return;
        float dx = (touch->knob_x - touch->stick_x) / touch->stick_radius;
        float dy = (touch->knob_y - touch->stick_y) / touch->stick_radius;
        out->walk_left = dx < -WALK_ON;
        out->walk_right = dx > WALK_ON;
        out->walk_up = dy < -WALK_ON;
        out->walk_down = dy > WALK_ON;
        return;
    }
    if (touch->game.mode != RR_TOUCH_MODE_RIDE) return;
    if (touch->options.steering == RR_TOUCH_STEER_STICK) {
        if (touch->stick_held && touch->stick_radius > 0) {
            out->steer = steer_from((touch->knob_x - touch->stick_x) / touch->stick_radius, STICK_DEADZONE,
                                    touch->options.sensitivity);
            out->lean = touch->stick_lean;
        }
    } else if (touch->options.steering == RR_TOUCH_STEER_BUTTONS) {
        bool left = rr_touch_pressed(touch, RR_TOUCH_LEFT, now), right = rr_touch_pressed(touch, RR_TOUCH_RIGHT, now);
        int side = left && right ? touch->steer_button : left ? -1 : right ? 1 : 0;
        out->steer = side * RR_TOUCH_FULL_STEER;
        if (side && side == touch->steer_button && now - touch->steer_since >= BUTTON_LEAN_MS) out->lean = side;
    } else {
        out->steer = steer_from(touch->tilt / TILT_FULL, TILT_DEADZONE / TILT_FULL, touch->options.sensitivity);
        if (abs(out->steer) == RR_TOUCH_FULL_STEER) out->lean = out->steer < 0 ? -1 : 1;
    }
    out->brake = rr_touch_pressed(touch, RR_TOUCH_BRAKE, now);
    out->nitro = rr_touch_pressed(touch, RR_TOUCH_NITRO, now);
    /* The game only fires nitro with the throttle open. */
    out->gas = (gas_held(touch, now) && !out->brake) || out->nitro;
    out->swing = rr_touch_pressed(touch, RR_TOUCH_SWING, now);
    out->kick = rr_touch_pressed(touch, RR_TOUCH_KICK, now);
    out->backhand = rr_touch_pressed(touch, RR_TOUCH_BACKHAND, now);
    out->taunt = rr_touch_pressed(touch, RR_TOUCH_TAUNT, now);
    out->dismount = touch->game.can_dismount && rr_touch_pressed(touch, RR_TOUCH_DISMOUNT, now);
}

unsigned rr_touch_take_ticks(RRTouch *touch)
{
    unsigned ticks = touch->ticks;
    touch->ticks = 0;
    return ticks;
}

bool rr_touch_take_changed(RRTouch *touch)
{
    bool changed = touch->changed;
    touch->changed = false;
    return changed;
}
