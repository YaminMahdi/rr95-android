#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "touch_controls.h"
#include "touch_overlay.h"
#include "taunt.h"
#include "vibration.h"
#include "../compat/race_pause_bridge.h"
#include "../compat/race_state.h"
#include "../compat/touch_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/input_source.h"
#include "../shim/shim.h"
#include "../touch/touch_core.h"
#include "RACEINPUT.H"
#include "RACERFLOW.H"
#include "RACERCONTROL.H"
#include "RACERMOUNT.H"
#include "SCREENFLOW.H"

enum {
    THROTTLE = 0x001, BRAKE = 0x002, TURN_LEFT = 0x004, LEAN_LEFT = 0x008, NITRO = 0x010, SWING = 0x020, KICK = 0x040,
    BACKHAND = 0x080, DISMOUNT = 0x100, TURN_RIGHT = 0x200, LEAN_RIGHT = 0x400,
    DISMOUNT_SPEED = 1000, DISMOUNT_AFTER_MS = 700, TEST_PRESSES = 64,
    SHOW_AUTO = 0, SHOW_ON, SHOW_OFF
};

extern struct Racer *g_pPlayerRacer;
extern DWORD g_dwRaceLoopActive, g_dwGameMode;
extern BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver;
extern int g_nCountdownRemaining;

typedef struct TestPress {
    uint32_t at_ms, hold_ms;
    float x, y, to_x, to_y;
    int stage;
} TestPress;

static RRSettings *store;
static RRTouch touch;
static uint32_t show = SHOW_AUTO;
static bool outside_click;
static bool fingers_last, panel_open, confirming_exit, editing, click_owned, swallow_escape, tilting, screen_known, started;
static bool demo_timer_stopped;
static RRTouchScreen screen;
static uint64_t slow_since, tilt_at, start_ms;
static float tilt;
static TestPress presses[TEST_PRESSES];
static int press_count;

/* On Android the left mouse button also sends touches, so its clicks stop at the controls too. */
#ifdef __ANDROID__
enum { MOUSE_TOUCHES = 1 };
#else
enum { MOUSE_TOUCHES = 0 };
#endif

static uint64_t now_ms(void)
{
    return g_shim.platform && g_shim.platform_api ? g_shim.platform_api->ticks_ms(g_shim.platform) : GetTickCount64();
}

/* --- settings ------------------------------------------------------------------------------- */

static uint32_t number(RRSettingsKey *key, const char *name, uint32_t fallback)
{
    uint32_t value = fallback;
    if (rr_feature_value_get(key, name, &value, false) != RR_OK) {
        value = fallback;
        rr_feature_value_put(key, name, value, false);
    }
    return value;
}

static bool save(void)
{
    RRSettingsKey *key = NULL;
    if (!store || rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    const RRTouchOptions *options = &touch.options;
    RRStatus status = rr_feature_value_put(key, "RR95TouchSteering", (uint32_t)options->steering, false);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95TouchSensitivity", (uint32_t)options->sensitivity, false);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95TouchSize", (uint32_t)options->size, false);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95TouchOpacity", (uint32_t)options->opacity, false);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95TouchAutoGas", options->auto_gas, true);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95TouchLeftHanded", options->left_handed, true);
    uint8_t layout[RR_TOUCH_MOVABLE * 4];
    for (int i = 0; i < RR_TOUCH_MOVABLE * 2; ++i) {
        uint16_t value = (uint16_t)options->offset[i / 2][i % 2];
        layout[i * 2] = (uint8_t)value;
        layout[i * 2 + 1] = (uint8_t)(value >> 8);
    }
    if (status == RR_OK) status = rr_settings_set(key, "RR95TouchLayout", RR_SETTING_BINARY, layout, sizeof layout);
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) shim_log("touch: could not save the options");
    return status == RR_OK;
}

static bool load(RRSettings *settings, RRTouchOptions *options)
{
    RRSettingsKey *key = NULL;
    rr_touch_default_options(options);
    show = SHOW_AUTO;
    if (!settings || rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    show = number(key, "RR95TouchControls", SHOW_AUTO);
    if (show > SHOW_OFF) show = SHOW_AUTO;
    options->steering = (RRTouchSteering)number(key, "RR95TouchSteering", (uint32_t)options->steering);
    options->sensitivity = (int)number(key, "RR95TouchSensitivity", (uint32_t)options->sensitivity);
    options->size = (int)number(key, "RR95TouchSize", (uint32_t)options->size);
    options->opacity = (int)number(key, "RR95TouchOpacity", (uint32_t)options->opacity);
    uint8_t layout[RR_TOUCH_MOVABLE * 4];
    size_t size = sizeof layout;
    RRSettingType type = RR_SETTING_BINARY;
    if (rr_settings_get(key, "RR95TouchLayout", &type, layout, &size) == RR_OK && type == RR_SETTING_BINARY &&
        size == sizeof layout)
        for (int i = 0; i < RR_TOUCH_MOVABLE * 2; ++i)
            options->offset[i / 2][i % 2] = (int16_t)(uint16_t)(layout[i * 2] | layout[i * 2 + 1] << 8);
    rr_settings_close_key(key);
    bool loaded = rr_feature_flag_load_default(settings, "RR95TouchAutoGas", options->auto_gas, &options->auto_gas);
    loaded &= rr_feature_flag_load_default(settings, "RR95TouchLeftHanded", options->left_handed, &options->left_handed);
    rr_touch_clean_options(options);
    return loaded;
}

bool rr95_touch_startup(RRSettings *settings)
{
    rr95_touch_shutdown();
    store = settings;
    RRTouchOptions options;
    bool loaded = load(settings, &options);
    rr_touch_start(&touch, &options);
#ifdef __ANDROID__
    fingers_last = true;
#endif
    rr_input_source_set_touch(fingers_last);
    start_ms = now_ms();
    started = true;
    return loaded;
}

void rr95_touch_shutdown(void)
{
    if (tilting && g_shim.platform && g_shim.platform_api && g_shim.platform_api->tilt_enable)
        g_shim.platform_api->tilt_enable(g_shim.platform, false);
    rr95_touch_overlay_shutdown();
    memset(&screen, 0, sizeof screen);
    outside_click = fingers_last = panel_open = confirming_exit = editing = click_owned = swallow_escape = tilting = screen_known = started = false;
    slow_since = tilt_at = 0;
    tilt = 0;
    demo_timer_stopped = false;
    store = NULL;
}

/* --- what the game is doing ------------------------------------------------------------------- */

static bool shown(void)
{
    return started && (show == SHOW_ON || (show == SHOW_AUTO && fingers_last));
}

static bool in_menus(void)
{
    return g_dwCurrentScreen != MENU_SCREEN_CREDITS && g_dwCurrentScreen != MENU_SCREEN_END_CREDITS;
}

static RRTouchMode game_mode(void)
{
    if (!shown() || !g_shim.renderer) return RR_TOUCH_MODE_OFF;
    if (editing) return RR_TOUCH_MODE_EDIT;
    if (panel_open) return RR_TOUCH_MODE_PANEL;
    if (shim_mci_clip_playing()) return RR_TOUCH_MODE_OFF;
    if (g_shim.modal_panel) return RR_TOUCH_MODE_MENU;
    if (!g_dwRaceLoopActive) return in_menus() ? RR_TOUCH_MODE_MENU : RR_TOUCH_MODE_OFF;
    if (g_bGamePaused || rr95_race_pause_holds_message()) return RR_TOUCH_MODE_PAUSED;
    if (g_bDemoMode || !g_dwGameMode || g_nGameRaceState != RR95_RACE_ACTIVE || g_bRaceOver) return RR_TOUCH_MODE_SKIP;
    if (!g_pPlayerRacer) return RR_TOUCH_MODE_OFF;
    if (g_pPlayerRacer->bFlags & RACER_FLOW_FINISHED) return RR_TOUCH_MODE_OFF;
    return g_pPlayerRacer->nMountState == BIKE_MOUNTED ? RR_TOUCH_MODE_RIDE : RR_TOUCH_MODE_WALK;
}

static int nitro_left(void)
{
    return g_anNitroParams[3] > 0 ? g_anNitroParams[3] : 0;
}

static void read_screen(void)
{
    if (!g_shim.window || !g_shim.platform_api->touch_screen) return;
    if (g_shim.platform_api->touch_screen(g_shim.window, &screen) != RR_OK) return;
    RRTouchView view = {screen.width,       screen.height,       screen.inset_left, screen.inset_top, screen.inset_right,
                        screen.inset_bottom, screen.density,     0,                 screen.width};
    /* Menus are 4:3 pictures in the middle of the screen, whatever surrounds them. */
    float picture = screen.height * 4 / 3;
    if (picture < screen.width) {
        view.picture_left = (screen.width - picture) / 2;
        view.picture_right = view.picture_left + picture;
    }
    rr_touch_set_view(&touch, &view);
    screen_known = screen.width > 0 && screen.height > 0;
}

static void read_game(uint64_t now)
{
    RRTouchGame game = {game_mode(), false, false};
    if (game.mode == RR_TOUCH_MODE_RIDE) {
        bool slow = g_pPlayerRacer->nSpeed < DISMOUNT_SPEED && !g_nCountdownRemaining;
        if (!slow) slow_since = 0;
        else if (!slow_since) slow_since = now;
        game.can_dismount = slow && now - slow_since >= DISMOUNT_AFTER_MS;
        game.nitro_ready = nitro_left() && g_nNitroCharge / 256 >= g_anNitroParams[4];
    } else slow_since = 0;
    rr_touch_set_game(&touch, &game, now);
}

/* --- doing what the player asked --------------------------------------------------------------- */

static void race_key(WPARAM key)
{
    shim_window_post(g_dwMainWindow, WM_KEYUP, key, SHIM_KEY_UP_LPARAM);
}

/* A whole key press, as a controller sends it, so the on-screen controls stay up. */
static void tap_key(RRKey key)
{
    if (!g_shim.inject_key || !g_shim.window) return;
    g_shim.inject_key(g_shim.platform, g_shim.window, key, true, true);
    g_shim.inject_key(g_shim.platform, g_shim.window, key, false, true);
}

static void close_panel(void)
{
    if (!panel_open && !editing) return;
    panel_open = editing = false;
    if (demo_timer_stopped && !g_dwRaceLoopActive && g_dwCurrentScreen == MENU_SCREEN_MAIN)
        SetTimer(g_dwMainWindow, MENU_SCREEN_MAIN, 60000, NULL);
    demo_timer_stopped = false;
    rr95_touch_panel_hide();
    if (!confirming_exit) save();
    confirming_exit = outside_click = false;
}

static void obey(RRTouchCommand command)
{
    switch (command) {
    case RR_TOUCH_DO_PAUSE:
    case RR_TOUCH_DO_RESUME:
    case RR_TOUCH_DO_SKIP: race_key(VK_ESCAPE); break;
    case RR_TOUCH_DO_QUIT: race_key(VK_BACK); break;
    case RR_TOUCH_DO_BACK: tap_key(RR_KEY_ESCAPE); break;
    case RR_TOUCH_DO_OK: tap_key(RR_KEY_RETURN); break;
    case RR_TOUCH_DO_UP:
    case RR_TOUCH_DO_DOWN:
    case RR_TOUCH_DO_LEFT:
    case RR_TOUCH_DO_RIGHT: {
        static const RRKey arrows[] = {RR_KEY_UP, RR_KEY_DOWN, RR_KEY_LEFT, RR_KEY_RIGHT};
        tap_key(arrows[command - RR_TOUCH_DO_UP]);
        shim_trace("touch: D-pad %d", (int)(command - RR_TOUCH_DO_UP));
        return;
    }
    case RR_TOUCH_DO_EXIT:
    case RR_TOUCH_DO_OPTIONS:
        confirming_exit = command == RR_TOUCH_DO_EXIT;
        /* The main menu starts a demo after a minute. Pause it while a panel is open. */
        if (!g_dwRaceLoopActive && g_dwCurrentScreen == MENU_SCREEN_MAIN)
            demo_timer_stopped = KillTimer(g_dwMainWindow, MENU_SCREEN_MAIN) != FALSE;
        panel_open = true;
        break;
    case RR_TOUCH_DO_EDIT_DONE:
        editing = false;
        panel_open = true;
        save();
        break;
    case RR_TOUCH_DO_EDIT_RESET: {
        RRTouchOptions options = touch.options;
        memset(options.offset, 0, sizeof options.offset);
        rr_touch_set_options(&touch, &options);
        break;
    }
    default: return;
    }
    shim_log("touch: command %d", (int)command);
}

static void panel_did(RRTouchPanelAction action, const RRTouchOptions *options, bool vibration)
{
    if (action == RR_TOUCH_PANEL_CHANGED) {
        rr_touch_set_options(&touch, options);
        if (vibration != rr95_vibration_enabled()) rr95_vibration_select(vibration);
    } else if (action == RR_TOUCH_PANEL_MOVE) {
        panel_open = false;
        editing = true;
        rr95_touch_panel_hide();
    } else if (action == RR_TOUCH_PANEL_CLOSE || action == RR_TOUCH_PANEL_EXIT) {
        close_panel();
        if (action == RR_TOUCH_PANEL_EXIT) shim_window_post(g_dwMainWindow, WM_CLOSE, 0, 0);
    }
}

static void refresh(uint64_t now)
{
    read_screen();
    read_game(now);
}

static void finger(const RREvent *event, uint64_t now)
{
    int64_t id = event->data.touch.id;
    float x = event->data.touch.x, y = event->data.touch.y;
    if (event->type == RR_EVENT_TOUCH_DOWN) {
        fingers_last = true;
        rr_input_source_set_touch(true);
        refresh(now);
    }
    if (panel_open) {
        RRTouchOptions options = touch.options;
        bool vibration = rr95_vibration_enabled();
        RRTouchPanelAction action = RR_TOUCH_PANEL_NONE;
        if (event->type == RR_EVENT_TOUCH_DOWN) action = rr95_touch_panel_down(id, x, y, &options, &vibration);
        else if (event->type == RR_EVENT_TOUCH_MOVE) action = rr95_touch_panel_move(id, x, y, &options);
        else if (event->type == RR_EVENT_TOUCH_UP) action = rr95_touch_panel_up(id, x, y);
        else rr95_touch_panel_release();
        panel_did(action, &options, vibration);
        return;
    }
    RRTouchCommand command = RR_TOUCH_DO_NOTHING;
    switch (event->type) {
    case RR_EVENT_TOUCH_DOWN: command = rr_touch_down(&touch, id, x, y, now); break;
    case RR_EVENT_TOUCH_MOVE: command = rr_touch_move(&touch, id, x, y, now); break;
    case RR_EVENT_TOUCH_UP: command = rr_touch_up(&touch, id, x, y, now); break;
    default: rr_touch_release_all(&touch); break; /* The system took the touch away. */
    }
    obey(command);
    if (rr_touch_take_ticks(&touch)) rr95_vibration_tick();
}

/* A finger also moves the mouse, so menus can be tapped. Those clicks stop at the controls. */
static bool click(const RREvent *event)
{
    if (event->type == RR_EVENT_MOUSE_DOWN) {
        float x = 0, y = 0;
        refresh(now_ms());
        click_owned = shown() && g_shim.renderer && g_shim.renderer_api->window_to_output &&
                      g_shim.renderer_api->window_to_output(g_shim.renderer, event->data.button.x, event->data.button.y,
                                                            &x, &y) == RR_OK &&
                      rr_touch_owns(&touch, x, y);
        return click_owned;
    }
    if (event->type == RR_EVENT_MOUSE_UP) {
        bool owned = click_owned;
        click_owned = false;
        return owned;
    }
    return click_owned || (shown() && touch.game.mode != RR_TOUCH_MODE_MENU && touch.game.mode != RR_TOUCH_MODE_OFF);
}

bool rr95_touch_event(const RREvent *event)
{
    if (!started || show == SHOW_OFF) return false;
    if (confirming_exit) {
        switch (event->type) {
        case RR_EVENT_MOUSE_DOWN: {
            click_owned = true;
            /* Wait for release so a paired Android finger event cannot hit the menu underneath. */
            float x, y;
            outside_click = !event->data.button.from_touch && event->data.button.button == RR_MOUSE_LEFT &&
                            g_shim.renderer_api->window_to_output &&
                            g_shim.renderer_api->window_to_output(g_shim.renderer, event->data.button.x,
                                                                  event->data.button.y, &x, &y) == RR_OK &&
                            rr95_touch_outside_exit(x, y);
            return true;
        }
        case RR_EVENT_MOUSE_UP:
            if (outside_click && event->data.button.button == RR_MOUSE_LEFT) close_panel();
            click_owned = false;
            return true;
        case RR_EVENT_MOUSE_MOVE:
        case RR_EVENT_PAD_INPUT:
        case RR_EVENT_KEY_UP: return true;
        case RR_EVENT_KEY_DOWN:
            if (event->data.key.key == RR_KEY_ESCAPE) {
                close_panel();
                swallow_escape = true;
            }
            return true;
        default: break;
        }
    }
    switch (event->type) {
    case RR_EVENT_TOUCH_DOWN:
    case RR_EVENT_TOUCH_MOVE:
    case RR_EVENT_TOUCH_UP:
    case RR_EVENT_TOUCH_CANCEL: finger(event, now_ms()); return true;
    case RR_EVENT_MOUSE_MOVE: return event->data.motion.from_touch && click(event);
    case RR_EVENT_MOUSE_DOWN:
    case RR_EVENT_MOUSE_UP:
        if (event->type == RR_EVENT_MOUSE_UP && click_owned) return click(event);
        return (event->data.button.from_touch || (MOUSE_TOUCHES && event->data.button.button == RR_MOUSE_LEFT)) &&
               click(event);
    case RR_EVENT_KEY_DOWN:
        if (panel_open || editing) {
            if (event->data.key.key == RR_KEY_ESCAPE) {
                close_panel();
                swallow_escape = true;
                return true;
            }
        } else if (!event->data.key.repeat && !event->data.key.from_pad && fingers_last) {
            fingers_last = false;
            rr_touch_release_all(&touch);
        }
        return false;
    case RR_EVENT_KEY_UP:
        if (!swallow_escape || event->data.key.key != RR_KEY_ESCAPE) return false;
        swallow_escape = false;
        return true;
    case RR_EVENT_PAD_INPUT:
        /* Picking up a controller puts the on-screen one away until the next touch. */
        if (fingers_last && !panel_open && !editing && abs(event->data.pad.value) > (event->data.pad.axis ? 16000 : 0)) {
            fingers_last = false;
            rr_touch_release_all(&touch);
        }
        return false;
    default: return false;
    }
}

void rr95_touch_focus(bool focused, bool pausing)
{
    rr_touch_release_all(&touch);
    rr95_touch_panel_release();
    outside_click = click_owned = false;
#ifdef __ANDROID__
    /* A call or the home screen should not cost the race. A second Escape would resume it. */
    if (!focused && !pausing && started && (touch.game.mode == RR_TOUCH_MODE_RIDE || touch.game.mode == RR_TOUCH_MODE_WALK) &&
        g_dwRaceLoopActive && !g_bGamePaused && g_dwGameMode != GAME_MODE_NETWORK)
        race_key(VK_ESCAPE);
#else
    (void)focused;
    (void)pausing;
#endif
}

/* --- driving ---------------------------------------------------------------------------------- */

/* The sensor costs battery, so it only runs while it steers. */
static void power_tilt(uint64_t now)
{
    bool wanted = shown() && touch.options.steering == RR_TOUCH_STEER_TILT && touch.game.mode == RR_TOUCH_MODE_RIDE;
    if (wanted != tilting && g_shim.platform_api->tilt_enable) {
        tilting = wanted;
        tilt = 0;
        tilt_at = now;
        if (g_shim.platform_api->tilt_enable(g_shim.platform, wanted) != RR_OK && wanted)
            shim_log("touch: this device has no tilt sensor");
    }
}

static void read_tilt(uint64_t now)
{
    power_tilt(now);
    float degrees = 0;
    if (!tilting || g_shim.platform_api->tilt_read(g_shim.platform, &degrees) != RR_OK) degrees = 0;
    /* Smooth hand tremor without adding noticeable delay. */
    float step = 1 - expf(-(float)(now - tilt_at) / 35);
    tilt += (degrees - tilt) * step;
    tilt_at = now;
    rr_touch_set_tilt(&touch, tilt);
}

uint32_t rr95_touch_poll(uint32_t input)
{
    if (!shown() || !g_shim.platform_api) return input;
    uint64_t now = now_ms();
    read_game(now);
    read_tilt(now);
    RRTouchDrive drive;
    rr_touch_drive(&touch, now, &drive);
    if (drive.gas) {
        input |= THROTTLE;
        g_nJoyThrottleAxis = 0; /* Fully open. */
    }
    if (drive.brake) input |= BRAKE;
    if (drive.nitro) input |= NITRO;
    if (drive.swing) input |= SWING;
    if (drive.kick) input |= KICK;
    if (drive.backhand) input |= BACKHAND;
    if (drive.taunt) input |= RR95_TAUNT_INPUT;
    if (drive.dismount) input |= DISMOUNT;
    if (drive.steer) {
        /* The axis runs from 0 (hard left) up to a full turn right, as the game reads a joystick. */
        input = (input & ~(uint32_t)(TURN_LEFT | TURN_RIGHT)) | (drive.steer < 0 ? TURN_LEFT : TURN_RIGHT);
        g_nJoySteerAxis = drive.steer < 0 ? RR_TOUCH_FULL_STEER + drive.steer : drive.steer;
    }
    if (drive.lean) input |= drive.lean < 0 ? LEAN_LEFT : LEAN_RIGHT;
    if (drive.walk_up) input |= RIDER_WALK_FORWARD;
    if (drive.walk_down) input |= RIDER_WALK_BACKWARD;
    if (drive.walk_left) input |= RIDER_WALK_LEFT;
    if (drive.walk_right) input |= RIDER_WALK_RIGHT;
    return input;
}

/* --- each pass of the message loop --------------------------------------------------------------- */

bool rr95_touch_add_press(const char *spec)
{
    unsigned at = 0, x = 0, y = 0, to_x = 0, to_y = 0, hold = 0;
    int used = 0;
    if (!spec || press_count == TEST_PRESSES) return false;
    if (sscanf(spec, "%u:%u,%u>%u,%u:%u%n", &at, &x, &y, &to_x, &to_y, &hold, &used) != 6 || spec[used]) {
        used = 0;
        if (sscanf(spec, "%u:%u,%u:%u%n", &at, &x, &y, &hold, &used) != 4 || spec[used]) return false;
        to_x = x;
        to_y = y;
    }
    if (x > 1000 || y > 1000 || to_x > 1000 || to_y > 1000 || !hold) return false;
    presses[press_count++] = (TestPress){at, hold, (float)x / 1000, (float)y / 1000, (float)to_x / 1000,
                                         (float)to_y / 1000, 0};
    return true;
}

static void test_presses(uint64_t now)
{
    if (!press_count || !screen_known) return;
    uint64_t elapsed = now - start_ms;
    for (int i = 0; i < press_count; ++i) {
        TestPress *press = &presses[i];
        RREvent event = {0};
        event.data.touch.id = 1000 + i;
        event.data.touch.x = (press->stage ? press->to_x : press->x) * screen.width;
        event.data.touch.y = (press->stage ? press->to_y : press->y) * screen.height;
        if (press->stage == 0 && elapsed >= press->at_ms) event.type = RR_EVENT_TOUCH_DOWN;
        else if (press->stage == 1) event.type = RR_EVENT_TOUCH_MOVE;
        else if (press->stage == 2 && elapsed >= (uint64_t)press->at_ms + press->hold_ms) event.type = RR_EVENT_TOUCH_UP;
        else continue;
        ++press->stage;
        shim_log("--touch: finger %d %s", i, press->stage == 1 ? "down" : press->stage == 2 ? "moved" : "up");
        rr95_touch_event(&event);
    }
}

void rr95_touch_pump(void)
{
    if (!started || !g_shim.renderer || !g_shim.platform_api || !g_shim.renderer_api->sprites_set) return;
    static uint64_t drawn_ms;
    static int drawn_nitro = -1;
    uint64_t now = now_ms();
    RRTouchMode before = touch.game.mode;
    bool known = screen_known;
    refresh(now);
    if (!known && screen_known && !screen.available && fingers_last) {
        /* A television: controls wait for a first touch that may never come. */
        fingers_last = false;
        rr_input_source_set_touch(false);
        refresh(now);
    }
    power_tilt(now);
    test_presses(now);
    if (!panel_open) obey(rr_touch_repeat(&touch, now));
    if (touch.game.mode != before) shim_trace("touch: mode %d", (int)touch.game.mode);
    if (!screen_known) return;
    if (touch.game.mode == RR_TOUCH_MODE_OFF || touch.game.mode == RR_TOUCH_MODE_SKIP) {
        rr95_touch_overlay_hide();
        rr95_touch_panel_hide();
        rr_touch_take_changed(&touch);
        return;
    }
    /* Presses fade out over a few frames, so redraw for a little while after the last change. */
    int nitro = nitro_left();
    if (rr_touch_take_changed(&touch) || nitro != drawn_nitro) {
        drawn_ms = now;
        drawn_nitro = nitro;
    }
    if (confirming_exit) rr95_touch_overlay_hide();
    else if (now - drawn_ms <= 150 || !drawn_ms) rr95_touch_overlay_show(&touch, nitro, now);
    if (panel_open) rr95_touch_panel_show(&touch.options, rr95_vibration_enabled(), &touch.view, touch.unit, confirming_exit);
}
