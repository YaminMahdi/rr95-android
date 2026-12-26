#ifndef RR95_TOUCH_CORE_H
#define RR95_TOUCH_CORE_H

#include <stdbool.h>
#include <stdint.h>

/*
 * On-screen race controls: where they sit, which finger holds which, and what they ask of the bike.
 * Nothing here knows about SDL, Windows or the game, so any touch platform can use it. Positions are
 * output pixels from the top left; times are milliseconds from any fixed start.
 */

typedef enum RRTouchControl {
    RR_TOUCH_STICK,
    RR_TOUCH_LEFT,
    RR_TOUCH_RIGHT,
    RR_TOUCH_GAS,
    RR_TOUCH_BRAKE,
    RR_TOUCH_SWING,
    RR_TOUCH_KICK,
    RR_TOUCH_BACKHAND,
    RR_TOUCH_NITRO,
    RR_TOUCH_TAUNT,
    RR_TOUCH_DISMOUNT,
    RR_TOUCH_PAUSE,
    RR_TOUCH_MOVABLE, /* The controls above can be moved by the player. */
    RR_TOUCH_BACK = RR_TOUCH_MOVABLE,
    RR_TOUCH_OPTIONS,
    RR_TOUCH_RESUME,
    RR_TOUCH_QUIT,
    RR_TOUCH_EDIT_DONE,
    RR_TOUCH_EDIT_RESET,
    RR_TOUCH_EXIT,
    RR_TOUCH_OK,
    RR_TOUCH_PAD_UP, /* The menu D-pad, which steps on press and repeats while held. */
    RR_TOUCH_PAD_DOWN,
    RR_TOUCH_PAD_LEFT,
    RR_TOUCH_PAD_RIGHT,
    RR_TOUCH_CONTROLS,
    RR_TOUCH_NONE = RR_TOUCH_CONTROLS
} RRTouchControl;

typedef enum RRTouchMode {
    RR_TOUCH_MODE_OFF,    /* No controls; touches belong to the game. */
    RR_TOUCH_MODE_MENU,   /* A D-pad, OK, Back, options and exit beside the menu; other touches are clicks. */
    RR_TOUCH_MODE_SKIP,   /* Demo races and finished races: a tap anywhere moves on. */
    RR_TOUCH_MODE_RIDE,
    RR_TOUCH_MODE_WALK,   /* Running back to the bike: the stick walks. */
    RR_TOUCH_MODE_PAUSED,
    RR_TOUCH_MODE_PANEL,  /* The options panel is open and owns every touch. */
    RR_TOUCH_MODE_EDIT    /* Moving buttons. */
} RRTouchMode;

typedef enum RRTouchSteering {
    RR_TOUCH_STEER_STICK,
    RR_TOUCH_STEER_BUTTONS,
    RR_TOUCH_STEER_TILT,
    RR_TOUCH_STEER_KINDS
} RRTouchSteering;

typedef enum RRTouchCommand {
    RR_TOUCH_DO_NOTHING,
    RR_TOUCH_DO_PAUSE,
    RR_TOUCH_DO_RESUME,
    RR_TOUCH_DO_QUIT,
    RR_TOUCH_DO_BACK,
    RR_TOUCH_DO_OPTIONS,
    RR_TOUCH_DO_SKIP,
    RR_TOUCH_DO_EDIT_DONE,
    RR_TOUCH_DO_EDIT_RESET,
    RR_TOUCH_DO_EXIT,
    RR_TOUCH_DO_OK,
    RR_TOUCH_DO_UP,
    RR_TOUCH_DO_DOWN,
    RR_TOUCH_DO_LEFT,
    RR_TOUCH_DO_RIGHT
} RRTouchCommand;

enum {
    RR_TOUCH_FINGERS = 10,
    RR_TOUCH_FULL_STEER = 32, /* The game's own steering range each way. */
    RR_TOUCH_SIZE_MIN = 60, RR_TOUCH_SIZE_MAX = 160,
    RR_TOUCH_OPACITY_MIN = 10, RR_TOUCH_OPACITY_MAX = 100,
    RR_TOUCH_SENSITIVITY_MIN = 50, RR_TOUCH_SENSITIVITY_MAX = 200,
    RR_TOUCH_OFFSET_LIMIT = 3000
};

typedef struct RRTouchOptions {
    RRTouchSteering steering;
    int sensitivity, size, opacity; /* Percent. */
    bool auto_gas, left_handed;
    int16_t offset[RR_TOUCH_MOVABLE][2]; /* Thousandths of the screen height, before mirroring. */
} RRTouchOptions;

typedef struct RRTouchView {
    float width, height;
    float inset_left, inset_top, inset_right, inset_bottom; /* Cutouts and system bars. */
    float density;                                          /* Pixels per 1/160 inch; 0 if unknown. */
    float picture_left, picture_right;                      /* The menu picture's edges. */
} RRTouchView;

typedef struct RRTouchGame {
    RRTouchMode mode;
    bool can_dismount;
    bool nitro_ready;
} RRTouchGame;

typedef struct RRTouchDrive {
    int steer; /* -RR_TOUCH_FULL_STEER (left) to RR_TOUCH_FULL_STEER. */
    int lean;  /* -1, 0 or 1. */
    bool gas, brake, swing, kick, backhand, nitro, taunt, dismount;
    bool walk_left, walk_right, walk_up, walk_down;
} RRTouchDrive;

typedef struct RRTouchPlace {
    bool shown;
    float x, y;   /* Center. */
    float rx, ry; /* Half size; equal for round controls. */
} RRTouchPlace;

typedef struct RRTouchFinger {
    bool used;
    int64_t id;
    RRTouchControl start, over;
    float x, y, start_x, start_y;
    bool carries_gas; /* Tapping an action straight from the gas keeps the throttle open. */
} RRTouchFinger;

typedef struct RRTouch {
    RRTouchOptions options;
    RRTouchView view;
    RRTouchGame game;
    uint64_t mode_since;
    float unit; /* Pixels per layout unit. */
    float spread, button_unit; /* Spacing and size after fitting both hands on screen. */
    RRTouchPlace places[RR_TOUCH_CONTROLS];
    RRTouchFinger fingers[RR_TOUCH_FINGERS];
    float stick_x, stick_y, knob_x, knob_y, stick_radius;
    bool stick_held;
    int stick_lean;
    uint64_t steer_since; /* When the held steering button went down. */
    int steer_button;
    float tilt;           /* Degrees to the right. */
    uint64_t hold_until[RR_TOUCH_CONTROLS], gas_until;
    RRTouchControl edited;
    float pad_x, pad_y, pad_reach; /* The menu D-pad's center and the reach of its arms. */
    RRTouchControl pad_held;       /* The direction a finger holds, or RR_TOUCH_NONE. */
    int64_t pad_finger;
    uint64_t pad_due;              /* When the held direction steps again. */
    unsigned ticks;       /* Presses since the last rr_touch_take_ticks, for haptics. */
    bool changed;
} RRTouch;

void rr_touch_default_options(RRTouchOptions *options);
void rr_touch_clean_options(RRTouchOptions *options);

void rr_touch_start(RRTouch *touch, const RRTouchOptions *options);
void rr_touch_set_options(RRTouch *touch, const RRTouchOptions *options);
void rr_touch_set_view(RRTouch *touch, const RRTouchView *view);
void rr_touch_set_game(RRTouch *touch, const RRTouchGame *game, uint64_t now);
void rr_touch_set_tilt(RRTouch *touch, float degrees_right);

RRTouchCommand rr_touch_down(RRTouch *touch, int64_t id, float x, float y, uint64_t now);
RRTouchCommand rr_touch_move(RRTouch *touch, int64_t id, float x, float y, uint64_t now);
RRTouchCommand rr_touch_up(RRTouch *touch, int64_t id, float x, float y, uint64_t now);
void rr_touch_release_all(RRTouch *touch);
/* A held D-pad direction stepping again; call it every frame. */
RRTouchCommand rr_touch_repeat(RRTouch *touch, uint64_t now);

/* Whether a touch starting here is the controls' and must not also click the game. */
bool rr_touch_owns(const RRTouch *touch, float x, float y);
bool rr_touch_pressed(const RRTouch *touch, RRTouchControl control, uint64_t now);
void rr_touch_drive(RRTouch *touch, uint64_t now, RRTouchDrive *out);
unsigned rr_touch_take_ticks(RRTouch *touch);
/* True once after anything visible changed. */
bool rr_touch_take_changed(RRTouch *touch);

#endif
