/* The on-screen controls between SDL's screen and the game's input bits. The last argument keeps the pictures. */
#include "../src/features/touch_controls.h"
#include "../src/features/taunt.h"
#include "../src/features/vibration.h"
#include "../src/app/display_strings.h"
#include "../src/compat/race_state.h"
#include "../src/compat/touch_bridge.h"
#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/input_source.h"
#include "../src/shim/shim.h"
#include "../src/touch/touch_core.h"
#include "RACEINPUT.H"
#include "RACERFLOW.H"
#include "RACERCONTROL.H"
#include "RACERMOUNT.H"
#include "SCREENFLOW.H"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
enum { THROTTLE = 1, BRAKE = 2, LEFT = 4, LEAN_LEFT_BIT = 8, NITRO_BIT = 16, SWING_BIT = 32, RIGHT = 512, WIDTH = 2340, HEIGHT = 1080,
       RACE_WIDTH = 1040 };

ShimState g_shim;
static struct Racer player;
struct Racer *g_pPlayerRacer = &player;
DWORD g_dwRaceLoopActive, g_dwGameMode = 1;
BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver;
int g_nCountdownRemaining, g_nGameRaceState = 1, g_nJoySteerAxis, g_nJoyThrottleAxis = 32;
int g_anNitroParams[6] = {0, 0, 0, 3, 0, 0}, g_nNitroCharge = 25600;
int g_dwCurrentScreen = 18;
HWND g_dwMainWindow = (HWND)(uintptr_t)5;
static uint64_t clock_ms = 1000;
static int failures, ticks_felt, posted_key;
static bool vibration, video, dirty;
static RRTouchScreen glass = {WIDTH, HEIGHT, 96, 0, 0, 0, 2.6f, true};
static RRSurface *race_frame, *menu_frame;

void shim_log(const char *format, ...) { (void)format; }
void shim_trace(const char *format, ...) { (void)format; }
void shim_mark_display_dirty(void) { dirty = true; }
bool shim_mci_clip_playing(void) { return video; }
static int close_requests;

BOOL shim_window_post(HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_CLOSE) {
        CHECK(window == g_dwMainWindow && !key && !data);
        ++close_requests;
        return TRUE;
    }
    CHECK(window == g_dwMainWindow && message == WM_KEYUP && data);
    posted_key = (int)key;
    return TRUE;
}
int rr95_race_pause_holds_message(void) { return 0; }
void rr95_vibration_tick(void) { ++ticks_felt; }
bool rr95_vibration_enabled(void) { return vibration; }
bool rr95_vibration_select(bool on) { vibration = on; return true; }
static bool demo_timer;
static UINT_PTR WINAPI shim_SetTimer(HWND window, UINT_PTR id, UINT ms, TIMERPROC proc)
{
    CHECK(window == g_dwMainWindow && id == MENU_SCREEN_MAIN && ms == 60000 && !proc);
    demo_timer = true;
    return id;
}
SHIM_IMPORT(SetTimer, 16);
static BOOL WINAPI shim_KillTimer(HWND window, UINT_PTR id)
{
    CHECK(window == g_dwMainWindow && id == MENU_SCREEN_MAIN);
    bool active = demo_timer;
    demo_timer = false;
    return active;
}
SHIM_IMPORT(KillTimer, 8);
static uint64_t fake_ticks(RRPlatform *platform) { (void)platform; return clock_ms; }
static RRStatus fake_screen(RRWindow *window, RRTouchScreen *out) { (void)window; *out = glass; return RR_OK; }
static float tilt;
static RRStatus fake_tilt(RRPlatform *platform, float *out) { (void)platform; *out = tilt; return RR_OK; }
static RRStatus fake_tilt_enable(RRPlatform *platform, bool on) { (void)platform; (void)on; return RR_OK; }
static RRKey keys_sent[32];
static int key_count, keys_down;
static RRStatus fake_inject(RRPlatform *platform, RRWindow *window, RRKey key, bool down, bool from_pad)
{
    (void)platform;
    CHECK(window == g_shim.window && from_pad); /* As a controller sends them, so the controls stay. */
    if (down && key_count < 32) keys_sent[key_count++] = key;
    keys_down += down ? 1 : -1;
    return RR_OK;
}
static int sent(RRKey key)
{
    int count = 0;
    for (int i = 0; i < key_count; ++i) count += keys_sent[i] == key;
    return count;
}

static void finger(RREventType type, int id, float x, float y)
{
    RREvent event = {0};
    event.type = type;
    event.data.touch.id = id;
    event.data.touch.x = x * WIDTH;
    event.data.touch.y = y * HEIGHT;
    CHECK(rr95_touch_event(&event));
}

static bool mouse(RREventType type, float x, float y)
{
    RREvent event = {0};
    event.type = type;
    event.data.button.button = RR_MOUSE_LEFT;
    event.data.button.x = x * WIDTH;
    event.data.button.y = y * HEIGHT;
    event.data.button.from_touch = true;
    return rr95_touch_event(&event);
}

static void tap(float x, float y)
{
    finger(RR_EVENT_TOUCH_DOWN, 90, x, y);
    clock_ms += 30;
    finger(RR_EVENT_TOUCH_UP, 90, x, y);
    clock_ms += 300;
    rr95_touch_pump();
}

static void show(const char *name)
{
    (void)name;
    rr95_touch_pump();
    bool menu = !g_dwRaceLoopActive;
    RRRenderMode mode = {menu ? 640 : RACE_WIDTH, 480, RR_PIXEL_XRGB8888};
    RRPresentation presentation = {.widescreen = true, .menu = menu};
    CHECK(g_shim.renderer_api->set_mode(g_shim.renderer, &mode) == RR_OK);
    CHECK(g_shim.renderer_api->set_presentation(g_shim.renderer, &presentation) == RR_OK);
    CHECK(g_shim.renderer_api->present(g_shim.renderer, menu ? menu_frame : race_frame) == RR_OK);
    RRRect picture;
    CHECK(g_shim.renderer_api->picture_rect(g_shim.renderer, &picture) == RR_OK);
    /* Races reach every edge of the screen; menus keep their shape between blurred sides. */
    if (menu) CHECK(picture.x == 450 && !picture.y && picture.width == 1440 && picture.height == HEIGHT);
    else CHECK(!picture.x && !picture.y && picture.width == WIDTH && picture.height == HEIGHT);
}

static void paint_frame(RRSurface *frame, int width)
{
    RRSurfaceMap map;
    CHECK(g_shim.renderer_api->surface_map(frame, RR_MAP_WRITE, &map) == RR_OK);
    for (uint32_t y = 0; y < 480; ++y)
        for (int x = 0; x < width; ++x) {
            uint32_t color = y < 200 ? 0x5a9ad8 - y / 4 : 0x3e6b2e;
            int middle = x - width / 2, half = ((int)y - 190) * 3 / 2;
            if (y >= 200 && middle > -half && middle < half) color = abs(middle) < half / 40 + 1 && y / 12 % 2 ? 0xe0d060 : 0x56565c;
            ((uint32_t *)((uint8_t *)map.pixels + y * map.pitch_bytes))[x] = color;
        }
    CHECK(g_shim.renderer_api->surface_unmap(frame) == RR_OK);
}

static uint64_t screen_hash(void)
{
    SDL_Renderer *renderer = SDL_GetRenderer(rr_platform_sdl3_window_handle(g_shim.window));
    CHECK(SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
    SDL_Surface *picture = SDL_RenderReadPixels(renderer, NULL);
    CHECK(picture && picture->w == WIDTH && picture->h == HEIGHT);
    uint64_t hash = 1469598103934665603ull;
    for (int y = 0; picture && y < picture->h; ++y)
        for (int x = 0; x < picture->w * (int)SDL_BYTESPERPIXEL(picture->format); ++x)
            hash = (hash ^ ((const uint8_t *)picture->pixels)[y * picture->pitch + x]) * 1099511628211ull;
    SDL_DestroySurface(picture);
    return hash;
}

/* A phone may drop the graphics context while the game is in the background: the same picture must return. */
static void check_restore(const char *name)
{
    show(name);
    uint64_t before = screen_hash();
    CHECK(g_shim.renderer_api->restore(g_shim.renderer) == RR_OK);
    show(name);
    CHECK(screen_hash() == before);
}

static uint32_t number_of(RRSettings *settings, const char *name)
{
    RRSettingsKey *key = NULL;
    uint32_t value = 999;
    size_t size = sizeof value;
    RRSettingType type = RR_SETTING_UINT32;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return 999;
    if (rr_settings_get(key, name, &type, &value, &size) != RR_OK) value = 999;
    rr_settings_close_key(key);
    return value;
}

static void test_race(void)
{
    g_dwRaceLoopActive = 1;
    player.nMountState = BIKE_MOUNTED;
    player.nSpeed = 40000;
    check_restore("race");
    CHECK(rr95_touch_poll(0) == 0 && g_nJoyThrottleAxis == 32);
    /* The gas button, bottom right. */
    finger(RR_EVENT_TOUCH_DOWN, 1, 0.915f, 0.80f);
    CHECK(rr95_touch_poll(0) == THROTTLE && g_nJoyThrottleAxis == 0 && ticks_felt == 1);
    CHECK(!g_shim.renderer || rr_input_source_touch());
    /* The stick follows the thumb: half way right, then hard left into a lean. */
    finger(RR_EVENT_TOUCH_DOWN, 2, 0.16f, 0.72f);
    finger(RR_EVENT_TOUCH_MOVE, 2, 0.185f, 0.72f);
    uint32_t input = rr95_touch_poll(0);
    CHECK((input & (RIGHT | LEFT | THROTTLE)) == (RIGHT | THROTTLE) && g_nJoySteerAxis > 0 && g_nJoySteerAxis < 32);
    show("ride");
    finger(RR_EVENT_TOUCH_MOVE, 2, 0.08f, 0.72f);
    input = rr95_touch_poll(0);
    CHECK((input & (RIGHT | LEFT | LEAN_LEFT_BIT)) == (LEFT | LEAN_LEFT_BIT) && g_nJoySteerAxis == 0);
    /* Sliding from the gas onto the punch button keeps the throttle open. */
    finger(RR_EVENT_TOUCH_MOVE, 1, 0.80f, 0.68f);
    input = rr95_touch_poll(0);
    CHECK((input & (THROTTLE | SWING_BIT)) == (THROTTLE | SWING_BIT));
    show("fight");
    finger(RR_EVENT_TOUCH_UP, 1, 0.80f, 0.68f);
    finger(RR_EVENT_TOUCH_UP, 2, 0.08f, 0.72f);
    clock_ms += 1000;
    CHECK(rr95_touch_poll(0) == 0);
    CHECK(rr95_touch_poll(BRAKE) == BRAKE); /* The keyboard still works beside it. */
    /* A finger that belongs to the controls never clicks in the game. */
    CHECK(mouse(RR_EVENT_MOUSE_DOWN, 0.915f, 0.80f) && mouse(RR_EVENT_MOUSE_UP, 0.915f, 0.80f));
    /* On foot. */
    player.nMountState = BIKE_MOUNTED + 1;
    finger(RR_EVENT_TOUCH_DOWN, 2, 0.16f, 0.72f);
    finger(RR_EVENT_TOUCH_MOVE, 2, 0.16f, 0.50f);
    CHECK(rr95_touch_poll(0) & RIDER_WALK_FORWARD);
    show("walk");
    finger(RR_EVENT_TOUCH_UP, 2, 0.16f, 0.50f);
    player.nMountState = BIKE_MOUNTED;
}

static void test_pause_and_panel(RRSettings *settings)
{
    clock_ms += 1000;
    rr95_touch_pump();
    posted_key = 0;
    tap(0.9615f, 0.08f);
    CHECK(posted_key == VK_ESCAPE);
    g_bGamePaused = 1;
    show("paused");
    posted_key = 0;
    tap(0.5f, 0.80f); /* Controls */
    CHECK(!posted_key);
    check_restore("panel");
    /* The steering row's third choice, then a drag along the sensitivity slider. */
    uint32_t before = number_of(settings, "RR95TouchSteering");
    CHECK(before == RR_TOUCH_STEER_STICK);
    tap(0.715f, 0.172f);
    finger(RR_EVENT_TOUCH_DOWN, 5, 0.55f, 0.274f);
    finger(RR_EVENT_TOUCH_MOVE, 5, 0.74f, 0.274f);
    /* Another app takes over before the finger lifts; the panel still listens afterwards. */
    rr95_touch_focus(false, true);
    rr95_touch_focus(true, false);
    tap(0.737f, 0.376f); /* Automatic gas */
    tap(0.737f, 0.682f); /* Vibration */
    show("panel-changed");
    CHECK(vibration);
    g_bGamePaused = 0;
    tap(0.02f, 0.95f); /* Outside: closes and saves. */
    CHECK(rr95_touch_poll(0) & THROTTLE);
    finger(RR_EVENT_TOUCH_DOWN, 4, 0.756f, 0.88f);
    CHECK((rr95_touch_poll(0) & (THROTTLE | BRAKE)) == BRAKE);
    finger(RR_EVENT_TOUCH_UP, 4, 0.756f, 0.88f);
    show("auto-gas");
    g_bGamePaused = 1;
    clock_ms += 400;
    rr95_touch_pump();
    tap(0.5f, 0.80f);
    tap(0.737f, 0.376f);
    tap(0.02f, 0.95f);
    CHECK(number_of(settings, "RR95TouchSteering") == RR_TOUCH_STEER_TILT);
    CHECK(number_of(settings, "RR95TouchSensitivity") == 200);
    show("paused-again");
    /* Moving buttons. */
    tap(0.5f, 0.80f);
    tap(0.34f, 0.908f);
    show("edit");
    finger(RR_EVENT_TOUCH_DOWN, 6, 0.915f, 0.80f);
    finger(RR_EVENT_TOUCH_MOVE, 6, 0.80f, 0.45f);
    show("edit-moved");
    finger(RR_EVENT_TOUCH_UP, 6, 0.80f, 0.45f);
    RREvent back = {.type = RR_EVENT_KEY_DOWN};
    back.data.key.key = RR_KEY_ESCAPE;
    back.data.key.from_pad = true;
    CHECK(rr95_touch_event(&back)); /* Android's Back closes the editor, not the race. */
    back.type = RR_EVENT_KEY_UP;
    CHECK(rr95_touch_event(&back) && !rr95_touch_event(&back));
    RRSettingsKey *key = NULL;
    uint8_t layout[RR_TOUCH_MOVABLE * 4] = {0};
    size_t size = sizeof layout;
    RRSettingType type = RR_SETTING_BINARY;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, "RR95TouchLayout", &type, layout, &size) == RR_OK && size == sizeof layout);
    rr_settings_close_key(key);
    CHECK(layout[RR_TOUCH_GAS * 4] || layout[RR_TOUCH_GAS * 4 + 1]);
    g_bGamePaused = 0;
    /* Tilting steers, with no thumb down. */
    tilt = 60;
    rr95_touch_poll(0);
    clock_ms += 400;
    uint32_t input = rr95_touch_poll(0);
    CHECK((input & RIGHT) && g_nJoySteerAxis == RR_TOUCH_FULL_STEER);
    tilt = 0;
    show("tilt");
}

static void test_other_input(void)
{
    /* A controller puts the controls away; the next touch brings them back. */
    RREvent pad = {.type = RR_EVENT_PAD_INPUT};
    pad.data.pad.value = 1;
    CHECK(!rr95_touch_event(&pad));
    CHECK(rr95_touch_poll(0) == 0);
    show("controller");
    CHECK(!mouse(RR_EVENT_MOUSE_DOWN, 0.5f, 0.3f));
    finger(RR_EVENT_TOUCH_DOWN, 7, 0.5f, 0.3f);
    CHECK(rr_input_source_touch());
    finger(RR_EVENT_TOUCH_UP, 7, 0.5f, 0.3f);
    /* A video or the credits belong to the game. */
    video = true;
    CHECK(!mouse(RR_EVENT_MOUSE_DOWN, 0.915f, 0.80f));
    show("video");
    video = false;
}

static void test_menus_and_languages(void)
{
    static const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    g_dwRaceLoopActive = 0;
    g_dwCurrentScreen = MENU_SCREEN_MAIN;
    demo_timer = true;
    show("menu");
    tap(0.10f, 0.09f);
    show("exit");
    CHECK(!demo_timer && !close_requests);
    tap(0.50f, 0.40f); /* The title is inside the dialog. */
    CHECK(!demo_timer && !close_requests);
    tap(0.50f, 0.90f); /* Outside, over a menu item. */
    CHECK(demo_timer && !close_requests);
    tap(0.10f, 0.09f);
    tap(0.274f, 0.297f); /* Transparent corner of the rounded panel. */
    CHECK(demo_timer && !close_requests);
    tap(0.10f, 0.09f);
    RREvent outside = {.type = RR_EVENT_MOUSE_DOWN};
    outside.data.button.button = RR_MOUSE_LEFT;
    outside.data.button.x = WIDTH / 2;
    outside.data.button.y = HEIGHT - 10;
    CHECK(rr95_touch_event(&outside));
    outside.type = RR_EVENT_MOUSE_UP;
    CHECK(rr95_touch_event(&outside));
    CHECK(demo_timer && !close_requests);
    tap(0.10f, 0.09f);
    tap(0.41f, 0.55f);
    CHECK(demo_timer && !close_requests);
    tap(0.10f, 0.09f);
    finger(RR_EVENT_TOUCH_DOWN, 91, 0.59f, 0.55f);
    finger(RR_EVENT_TOUCH_CANCEL, 91, 0.59f, 0.55f);
    CHECK(!demo_timer && !close_requests);
    finger(RR_EVENT_TOUCH_DOWN, 91, 0.59f, 0.55f);
    finger(RR_EVENT_TOUCH_UP, 91, 0.41f, 0.55f);
    CHECK(!demo_timer && !close_requests);
    RREvent back = {.type = RR_EVENT_KEY_DOWN};
    back.data.key.key = RR_KEY_ESCAPE;
    CHECK(rr95_touch_event(&back));
    back.type = RR_EVENT_KEY_UP;
    CHECK(rr95_touch_event(&back));
    CHECK(demo_timer && !close_requests);
    tap(0.10f, 0.09f);
    tap(0.59f, 0.55f);
    CHECK(demo_timer && close_requests == 1);
    tap(0.94f, 0.09f);
    CHECK(!demo_timer);
    clock_ms += 61000;
    rr95_touch_pump();
    CHECK(!demo_timer);
    tap(0.02f, 0.95f);
    CHECK(demo_timer);
    CHECK(!mouse(RR_EVENT_MOUSE_DOWN, 0.5f, 0.5f));
    CHECK(!mouse(RR_EVENT_MOUSE_UP, 0.5f, 0.5f));
    /* The D-pad beside the picture steps through the menu like arrow keys, OK and Back like Enter and Escape. */
    g_shim.inject_key = fake_inject;
    key_count = 0;
    CHECK(mouse(RR_EVENT_MOUSE_DOWN, 0.117f, 0.80f) && mouse(RR_EVENT_MOUSE_UP, 0.117f, 0.80f));
    tap(0.117f, 0.705f);
    CHECK(key_count == 1 && sent(RR_KEY_UP) == 1);
    finger(RR_EVENT_TOUCH_DOWN, 8, 0.157f, 0.80f);
    show("menu-pad");
    for (int i = 0; i < 12; ++i) {
        clock_ms += 50;
        rr95_touch_pump();
    }
    finger(RR_EVENT_TOUCH_MOVE, 8, 0.117f, 0.90f);
    finger(RR_EVENT_TOUCH_UP, 8, 0.117f, 0.90f);
    clock_ms += 1000;
    rr95_touch_pump();
    CHECK(sent(RR_KEY_RIGHT) == 3 && sent(RR_KEY_DOWN) == 1);
    tap(0.928f, 0.845f);
    CHECK(sent(RR_KEY_RETURN) == 1);
    tap(0.876f, 0.731f);
    CHECK(sent(RR_KEY_ESCAPE) == 1);
    CHECK(!keys_down);
    g_shim.inject_key = NULL;
    g_dwRaceLoopActive = 1;
    for (int i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(locales[i], (void *)(uintptr_t)1);
        for (int text = 0; text < RR_TOUCH_TEXTS; ++text) {
            const char *words = rr95_touch_text((RRTouchText)text);
            /* Only the final punctuation of the exit question may be a question mark. */
            const char *question = strchr(words, '?');
            CHECK(*words && (text == RR_TOUCH_TEXT_EXIT_TITLE ? question && !question[1] : !question));
        }
        show("language-race");
        g_bGamePaused = 1;
        clock_ms += 400;
        show("language-paused");
        tap(0.5f, 0.80f);
        show("language-panel");
        tap(0.02f, 0.95f);
        g_bGamePaused = 0;
        clock_ms += 400;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    remove(argv[1]);
    RRPlatformApi platform_api = *rr_platform_sdl3();
    platform_api.ticks_ms = fake_ticks;
    platform_api.touch_screen = fake_screen;
    platform_api.tilt_read = fake_tilt;
    platform_api.tilt_enable = fake_tilt_enable;
    g_shim.platform_api = &platform_api;
    g_shim.renderer_api = rr_renderer_sdl3();
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(argv[1], &settings) == RR_OK);
    RRPlatformDesc platform_desc = {"data"};
    CHECK(platform_api.initialize(&platform_desc, &g_shim.platform) == RR_OK);
    RRWindowDesc desc = {"touch", WIDTH, HEIGHT, 0};
    CHECK(platform_api.window_create(g_shim.platform, &desc, &g_shim.window) == RR_OK);
    RRRenderMode mode = {RACE_WIDTH, 480, RR_PIXEL_XRGB8888};
    CHECK(g_shim.renderer_api->initialize(g_shim.window, &mode, &g_shim.renderer) == RR_OK);
    RRSurfaceDesc race = {RACE_WIDTH, 480, RR_PIXEL_XRGB8888}, menu = {640, 480, RR_PIXEL_XRGB8888};
    CHECK(g_shim.renderer_api->surface_create(g_shim.renderer, &race, &race_frame) == RR_OK);
    CHECK(g_shim.renderer_api->surface_create(g_shim.renderer, &menu, &menu_frame) == RR_OK);
    if (failures) return 1;
    paint_frame(race_frame, RACE_WIDTH);
    paint_frame(menu_frame, 640);
    if (argc > 2) CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, argv[2], 100) == RR_OK);
    CHECK(rr95_touch_startup(settings));
    /* On a PC nothing shows until the screen is touched. */
    finger(RR_EVENT_TOUCH_DOWN, 1, 0.5f, 0.5f);
    finger(RR_EVENT_TOUCH_UP, 1, 0.5f, 0.5f);
    test_race();
    test_pause_and_panel(settings);
    test_other_input();
    test_menus_and_languages();
    CHECK(dirty);
    rr95_touch_shutdown();
    CHECK(g_shim.renderer_api->surface_destroy(race_frame) == RR_OK);
    CHECK(g_shim.renderer_api->surface_destroy(menu_frame) == RR_OK);
    g_shim.renderer_api->shutdown(g_shim.renderer);
    platform_api.window_destroy(g_shim.window);
    platform_api.shutdown(g_shim.platform);
    CHECK(rr_settings_close(settings) == RR_OK);
    if (failures) fprintf(stderr, "%d touch control checks failed\n", failures);
    else puts("Touch steering, gas and fighting, the pause buttons, the options panel, moving buttons and every language passed.");
    return failures != 0;
}
