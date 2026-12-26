#include "../src/touch/touch_core.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(condition) do { \
    if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } \
} while (0)

static const RRTouchView phone = {2400, 1080, 132, 0, 0, 0, 2.625f, 480, 1920};
static const RRTouchView tablet = {2560, 1600, 0, 0, 0, 0, 2.0f, 213, 2347};
static const RRTouchView small = {854, 480, 0, 0, 0, 0, 1.5f, 107, 747};
static const RRTouchView ipad = {2048, 1536, 0, 0, 0, 0, 2.0f, 0, 2048};
static const RRTouchView wide = {3200, 1080, 0, 0, 0, 0, 3.5f, 880, 2320};
static const RRTouchView inset = {2200, 1080, 0, 64, 120, 42, 3.0f, 380, 1820};
static const RRTouchView split = {800, 1080, 0, 0, 0, 0, 2.625f, 0, 800};

static RRTouch touch;

static void begin(const RRTouchView *view, RRTouchMode mode)
{
    rr_touch_start(&touch, NULL);
    rr_touch_set_view(&touch, view);
    rr_touch_set_game(&touch, &(RRTouchGame){mode, false, true}, 1000);
}

static RRTouchPlace at(RRTouchControl control) { return touch.places[control]; }
static void press(int id, RRTouchControl control, uint64_t now)
{
    CHECK(at(control).shown);
    CHECK(rr_touch_down(&touch, id, at(control).x, at(control).y, now) == RR_TOUCH_DO_NOTHING);
}
static RRTouchCommand lift(int id, RRTouchControl control, uint64_t now)
{
    return rr_touch_up(&touch, id, at(control).x, at(control).y, now);
}
static RRTouchDrive drive(uint64_t now)
{
    RRTouchDrive out;
    rr_touch_drive(&touch, now, &out);
    return out;
}

/* Every layout stays on screen, clear of the cutout, with no two controls overlapping. */
static void layouts(void)
{
    static const RRTouchView *const views[] = {&phone, &tablet, &small, &ipad, &split, &inset, &wide};
    for (size_t v = 0; v < sizeof views / sizeof *views; ++v) {
        for (int size = RR_TOUCH_SIZE_MIN; size <= RR_TOUCH_SIZE_MAX; ++size) {
            for (int hand = 0; hand < 2; ++hand) {
                for (int steering = 0; steering < RR_TOUCH_STEER_KINDS; ++steering) {
                    begin(views[v], RR_TOUCH_MODE_RIDE);
                    RRTouchOptions options = touch.options;
                    options.size = size;
                    options.left_handed = hand;
                    options.steering = (RRTouchSteering)steering;
                    rr_touch_set_options(&touch, &options);
                    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_RIDE, true, true}, 1001);
                    CHECK(touch.stick_radius == at(RR_TOUCH_STICK).rx);
                    for (int a = 0; a < RR_TOUCH_CONTROLS; ++a) {
                        RRTouchPlace p = touch.places[a];
                        if (!p.shown) continue;
                        CHECK(p.x - p.rx >= views[v]->inset_left - 0.5f && p.x + p.rx <= views[v]->width - views[v]->inset_right + 0.5f);
                        CHECK(p.y - p.ry >= views[v]->inset_top - 0.5f &&
                              p.y + p.ry <= views[v]->height - views[v]->inset_bottom + 0.5f);
                        for (int b = a + 1; b < RR_TOUCH_CONTROLS; ++b) {
                            RRTouchPlace q = touch.places[b];
                            if (!q.shown) continue;
                            float gap = hypotf(p.x - q.x, p.y - q.y) - p.rx - q.rx;
                            if (gap < -0.5f) {
                                ++failures;
                                fprintf(stderr, "view %zu size %d hand %d steering %d: %d and %d overlap by %.0f\n", v,
                                        size, hand, steering, a, b, (double)-gap);
                            }
                        }
                    }
                }
            }
        }
    }
}

static void steering(void)
{
    begin(&phone, RR_TOUCH_MODE_RIDE);
    float r = touch.stick_radius;
    CHECK(drive(1000).steer == 0);
    rr_touch_down(&touch, 1, 500, 700, 1000); /* The stick comes to the thumb. */
    CHECK(touch.stick_held && touch.stick_x == 500 && touch.stick_y == 700);
    CHECK(drive(1000).steer == 0);
    int last = 0;
    for (float x = 0; x <= r; x += r / 40) {
        rr_touch_move(&touch, 1, 500 + x, 700, 1010);
        int steer = drive(1010).steer;
        CHECK(steer >= last && steer <= RR_TOUCH_FULL_STEER);
        last = steer;
    }
    rr_touch_move(&touch, 1, 500 + r * 0.95f, 700, 1010);
    CHECK(drive(1010).lean == 0);
    rr_touch_move(&touch, 1, 500 + r * 1.05f, 700, 1010);
    CHECK(drive(1010).steer == RR_TOUCH_FULL_STEER && drive(1010).lean == 1);
    /* The base follows, so coming back from far away turns the other way within one stick width. */
    rr_touch_move(&touch, 1, 500 + r * 4, 700, 1020);
    rr_touch_move(&touch, 1, 500 + r * 4 - r * 2.5f, 700, 1030);
    CHECK(drive(1030).steer == -RR_TOUCH_FULL_STEER && drive(1030).lean == -1);
    rr_touch_up(&touch, 1, 500, 700, 1040);
    CHECK(drive(1040).steer == 0 && drive(1040).lean == 0 && touch.stick_x == at(RR_TOUCH_STICK).x);

    RRTouchOptions options = touch.options;
    options.steering = RR_TOUCH_STEER_BUTTONS;
    rr_touch_set_options(&touch, &options);
    CHECK(!at(RR_TOUCH_STICK).shown);
    press(1, RR_TOUCH_LEFT, 2000);
    CHECK(drive(2001).steer == -RR_TOUCH_FULL_STEER && drive(2001).lean == 0);
    CHECK(drive(2400).lean == -1);
    rr_touch_move(&touch, 1, at(RR_TOUCH_RIGHT).x, at(RR_TOUCH_RIGHT).y, 2500); /* One thumb slides across. */
    CHECK(drive(2501).steer == RR_TOUCH_FULL_STEER && drive(2501).lean == 0);
    lift(1, RR_TOUCH_RIGHT, 2600);
    CHECK(drive(2700).steer == 0);

    options.steering = RR_TOUCH_STEER_TILT;
    rr_touch_set_options(&touch, &options);
    CHECK(!at(RR_TOUCH_LEFT).shown && !at(RR_TOUCH_STICK).shown);
    rr_touch_set_tilt(&touch, 1);
    CHECK(drive(3000).steer == 0);
    rr_touch_set_tilt(&touch, 12);
    int gentle = drive(3000).steer;
    CHECK(gentle > 0 && gentle < RR_TOUCH_FULL_STEER);
    rr_touch_set_tilt(&touch, -40);
    CHECK(drive(3000).steer == -RR_TOUCH_FULL_STEER && drive(3000).lean == -1);
}

static void throttle(void)
{
    begin(&phone, RR_TOUCH_MODE_RIDE);
    CHECK(!drive(1000).gas);
    press(1, RR_TOUCH_GAS, 1000);
    CHECK(drive(1001).gas && !drive(1001).swing);
    /* The gas thumb slides over an attack without letting go of the gas. */
    rr_touch_move(&touch, 1, at(RR_TOUCH_SWING).x, at(RR_TOUCH_SWING).y, 1100);
    CHECK(drive(1101).gas && drive(1101).swing);
    rr_touch_move(&touch, 1, at(RR_TOUCH_GAS).x, at(RR_TOUCH_GAS).y, 1300);
    CHECK(drive(1301).gas && !drive(1401).swing);
    rr_touch_move(&touch, 1, at(RR_TOUCH_BRAKE).x, at(RR_TOUCH_BRAKE).y, 1500);
    CHECK(drive(1501).brake && !drive(1501).gas);
    lift(1, RR_TOUCH_BRAKE, 1600);
    CHECK(!drive(1700).gas && !drive(1700).brake);

    /* Lifting from the gas to tap nitro and coming back never closes the throttle. */
    press(1, RR_TOUCH_GAS, 2000);
    lift(1, RR_TOUCH_GAS, 2100);
    CHECK(drive(2200).gas);
    press(2, RR_TOUCH_NITRO, 2220);
    CHECK(drive(2230).gas && drive(2230).nitro);
    lift(2, RR_TOUCH_NITRO, 2300);
    CHECK(drive(2600).gas && !drive(2600).nitro);
    press(3, RR_TOUCH_GAS, 2650);
    CHECK(drive(2651).gas);
    lift(3, RR_TOUCH_GAS, 2700);
    CHECK(!drive(2900).gas);

    /* The brake always wins, at once. */
    press(1, RR_TOUCH_GAS, 3000);
    press(2, RR_TOUCH_BRAKE, 3100);
    CHECK(drive(3101).brake && !drive(3101).gas);
    lift(2, RR_TOUCH_BRAKE, 3200);
    CHECK(drive(3300).gas && !drive(3300).brake);
    rr_touch_release_all(&touch);
    CHECK(!drive(3301).gas);

    /* A tap shorter than a race frame still lands. */
    press(1, RR_TOUCH_KICK, 4000);
    lift(1, RR_TOUCH_KICK, 4004);
    CHECK(drive(4020).kick && !drive(4100).kick);

    RRTouchOptions options = touch.options;
    options.auto_gas = true;
    rr_touch_set_options(&touch, &options);
    CHECK(!at(RR_TOUCH_GAS).shown && drive(5000).gas);
    press(1, RR_TOUCH_BRAKE, 5100);
    CHECK(drive(5101).brake && !drive(5101).gas);
    lift(1, RR_TOUCH_BRAKE, 5200);
    CHECK(drive(5300).gas);
}

static void two_hands(void)
{
    begin(&phone, RR_TOUCH_MODE_RIDE);
    rr_touch_down(&touch, 7, 500, 700, 1000);
    rr_touch_move(&touch, 7, 500 - touch.stick_radius, 700, 1010);
    press(8, RR_TOUCH_GAS, 1010);
    press(9, RR_TOUCH_KICK, 1020);
    RRTouchDrive both = drive(1021);
    CHECK(both.steer == -RR_TOUCH_FULL_STEER && both.gas && both.kick);
    /* Thrown from the bike, the same thumb walks. */
    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_WALK, false, false}, 1100);
    CHECK(touch.stick_held && drive(1101).walk_left && !drive(1101).gas && !drive(1101).steer);
    rr_touch_move(&touch, 7, 500, 700 - touch.stick_radius, 1110);
    CHECK(drive(1111).walk_up && !drive(1111).walk_left);
    /* Pausing lets go of everything. */
    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_PAUSED, false, false}, 1200);
    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_RIDE, false, false}, 1300);
    CHECK(!drive(1301).gas && !drive(1301).kick && !drive(1301).steer);
    for (int i = 0; i < 20; ++i) rr_touch_down(&touch, 100 + i, 1200, 500, 1400); /* More than ten fingers. */
    rr_touch_release_all(&touch);
}

static void commands(void)
{
    begin(&phone, RR_TOUCH_MODE_RIDE);
    press(1, RR_TOUCH_PAUSE, 1000);
    CHECK(lift(1, RR_TOUCH_PAUSE, 1050) == RR_TOUCH_DO_PAUSE);
    press(1, RR_TOUCH_PAUSE, 1100);
    CHECK(rr_touch_up(&touch, 1, 1200, 600, 1150) == RR_TOUCH_DO_NOTHING); /* Slid away: no pause. */
    press(1, RR_TOUCH_GAS, 1200);
    CHECK(rr_touch_up(&touch, 1, at(RR_TOUCH_PAUSE).x, at(RR_TOUCH_PAUSE).y, 1250) == RR_TOUCH_DO_NOTHING);

    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_PAUSED, false, false}, 1300);
    static const struct { RRTouchControl control; RRTouchCommand command; } pills[] = {
        {RR_TOUCH_RESUME, RR_TOUCH_DO_RESUME}, {RR_TOUCH_OPTIONS, RR_TOUCH_DO_OPTIONS}, {RR_TOUCH_QUIT, RR_TOUCH_DO_QUIT}};
    for (size_t i = 0; i < sizeof pills / sizeof *pills; ++i) {
        press(1, pills[i].control, 1400);
        CHECK(lift(1, pills[i].control, 1450) == pills[i].command);
    }
    CHECK(rr_touch_owns(&touch, 1200, 300));
    begin(&split, RR_TOUCH_MODE_PAUSED);
    CHECK(at(RR_TOUCH_RESUME).x - at(RR_TOUCH_RESUME).rx > 0 && at(RR_TOUCH_QUIT).x + at(RR_TOUCH_QUIT).rx < split.width);
    begin(&phone, RR_TOUCH_MODE_PAUSED);

    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_MENU, false, false}, 1500);
    CHECK(!rr_touch_owns(&touch, 1200, 540));
    CHECK(rr_touch_owns(&touch, at(RR_TOUCH_BACK).x, at(RR_TOUCH_BACK).y));
    CHECK(at(RR_TOUCH_EXIT).x + at(RR_TOUCH_EXIT).rx <= phone.picture_left);
    CHECK(at(RR_TOUCH_OPTIONS).x - at(RR_TOUCH_OPTIONS).rx >= phone.picture_right);
    CHECK(at(RR_TOUCH_EXIT).shown);
    CHECK(at(RR_TOUCH_EXIT).y == at(RR_TOUCH_OPTIONS).y); /* Exit is up in a corner, away from OK. */
    CHECK(at(RR_TOUCH_EXIT).y < phone.height / 4);
    CHECK(at(RR_TOUCH_EXIT).rx == at(RR_TOUCH_EXIT).ry);
    CHECK(rr_touch_owns(&touch, at(RR_TOUCH_EXIT).x, at(RR_TOUCH_EXIT).y));
    press(1, RR_TOUCH_BACK, 1600);
    CHECK(lift(1, RR_TOUCH_BACK, 1650) == RR_TOUCH_DO_BACK);
    press(1, RR_TOUCH_EXIT, 1700);
    CHECK(lift(1, RR_TOUCH_EXIT, 1750) == RR_TOUCH_DO_EXIT);

    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_SKIP, false, false}, 2000);
    CHECK(rr_touch_down(&touch, 1, 1200, 500, 2500) == RR_TOUCH_DO_NOTHING); /* Still mashing Kick. */
    CHECK(rr_touch_down(&touch, 2, 1200, 500, 3300) == RR_TOUCH_DO_SKIP);

    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_OFF, false, false}, 4000);
    CHECK(!rr_touch_owns(&touch, 100, 100));
    CHECK(rr_touch_down(&touch, 1, 100, 1000, 4000) == RR_TOUCH_DO_NOTHING && !drive(4001).gas);
}

/* The menu D-pad steps at once, repeats while held, follows a rolling thumb and stops on release. */
static void menu_pad(void)
{
    static const RRTouchView *const views[] = {&phone, &tablet, &small, &ipad, &split, &inset, &wide};
    static const RRTouchControl menu[] = {RR_TOUCH_EXIT, RR_TOUCH_OPTIONS, RR_TOUCH_BACK, RR_TOUCH_OK, RR_TOUCH_PAD_UP,
                                          RR_TOUCH_PAD_DOWN, RR_TOUCH_PAD_LEFT, RR_TOUCH_PAD_RIGHT};
    for (size_t v = 0; v < sizeof views / sizeof *views; ++v) {
        for (int size = RR_TOUCH_SIZE_MIN; size <= RR_TOUCH_SIZE_MAX; size += 10) {
            for (int hand = 0; hand < 2; ++hand) {
                begin(views[v], RR_TOUCH_MODE_MENU);
                RRTouchOptions options = touch.options;
                options.size = size;
                options.left_handed = hand;
                rr_touch_set_options(&touch, &options);
                const RRTouchView *view = views[v];
                for (size_t a = 0; a < sizeof menu / sizeof *menu; ++a) {
                    RRTouchPlace p = at(menu[a]);
                    CHECK(p.shown);
                    CHECK(p.x - p.rx >= view->inset_left - 0.5f && p.x + p.rx <= view->width - view->inset_right + 0.5f);
                    CHECK(p.y - p.ry >= view->inset_top - 0.5f && p.y + p.ry <= view->height - view->inset_bottom + 0.5f);
                    for (size_t b = a + 1; b < sizeof menu / sizeof *menu; ++b) {
                        RRTouchPlace q = at(menu[b]);
                        float gap = hypotf(p.x - q.x, p.y - q.y) - p.rx - q.rx;
                        if (gap < -0.5f) {
                            ++failures;
                            fprintf(stderr, "menu view %zu size %d hand %d: %d and %d overlap by %.0f\n", v, size, hand,
                                    (int)menu[a], (int)menu[b], (double)-gap);
                        }
                    }
                }
                /* The D-pad goes under the left thumb, or the right one when left-handed. */
                CHECK((at(RR_TOUCH_PAD_UP).x < view->width / 2) == !hand);
                CHECK((at(RR_TOUCH_OK).x < view->width / 2) == (bool)hand);
                CHECK(at(RR_TOUCH_OK).rx > at(RR_TOUCH_BACK).rx);
                /* Squeezing beside the picture never takes off more than a little of the chosen size. */
                CHECK(at(RR_TOUCH_PAD_UP).rx >= 25 * 0.72f * (float)size / 100 * touch.unit - 0.01f);
            }
        }
    }
    /* A phone has room for the D-pad and the buttons beside the menu picture. */
    begin(&phone, RR_TOUCH_MODE_MENU);
    CHECK(at(RR_TOUCH_PAD_RIGHT).x + at(RR_TOUCH_PAD_RIGHT).rx <= phone.picture_left + 0.5f);
    CHECK(at(RR_TOUCH_BACK).x - at(RR_TOUCH_BACK).rx >= phone.picture_right - 0.5f);
    CHECK(!at(RR_TOUCH_PAD_UP).shown || touch.game.mode == RR_TOUCH_MODE_MENU);

    RRTouchPlace up = at(RR_TOUCH_PAD_UP), left = at(RR_TOUCH_PAD_LEFT), right = at(RR_TOUCH_PAD_RIGHT);
    CHECK(rr_touch_owns(&touch, touch.pad_x, touch.pad_y)); /* The dead middle is still the pad's. */
    CHECK(rr_touch_down(&touch, 1, touch.pad_x, touch.pad_y, 2000) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_move(&touch, 1, up.x, up.y, 2010) == RR_TOUCH_DO_UP);
    CHECK(rr_touch_up(&touch, 1, up.x, up.y, 2020) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_repeat(&touch, 5000) == RR_TOUCH_DO_NOTHING);

    CHECK(rr_touch_down(&touch, 2, up.x, up.y, 3000) == RR_TOUCH_DO_UP);
    CHECK(rr_touch_pressed(&touch, RR_TOUCH_PAD_UP, 3001));
    CHECK(rr_touch_repeat(&touch, 3100) == RR_TOUCH_DO_NOTHING); /* Waits before repeating. */
    CHECK(rr_touch_repeat(&touch, 3340) == RR_TOUCH_DO_UP);
    CHECK(rr_touch_repeat(&touch, 3400) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_repeat(&touch, 3480) == RR_TOUCH_DO_UP);
    CHECK(rr_touch_repeat(&touch, 9000) == RR_TOUCH_DO_UP); /* A stall does not burst. */
    CHECK(rr_touch_repeat(&touch, 9001) == RR_TOUCH_DO_NOTHING);
    /* Rolling to another arm steps that way at once and starts its own wait. */
    CHECK(rr_touch_move(&touch, 2, right.x, right.y, 9010) == RR_TOUCH_DO_RIGHT);
    CHECK(rr_touch_move(&touch, 2, right.x + 2, right.y + 2, 9020) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_repeat(&touch, 9200) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_repeat(&touch, 9350) == RR_TOUCH_DO_RIGHT);
    /* A thumb that drifts past the arm keeps steering; one that wanders off stops. */
    CHECK(rr_touch_move(&touch, 2, right.x + right.rx * 1.4f, right.y, 9400) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_move(&touch, 2, phone.width / 2, phone.height / 2, 9410) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_repeat(&touch, 12000) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_move(&touch, 2, left.x, left.y, 12010) == RR_TOUCH_DO_LEFT);
    CHECK(rr_touch_up(&touch, 2, left.x, left.y, 12020) == RR_TOUCH_DO_NOTHING);
    CHECK(rr_touch_repeat(&touch, 15000) == RR_TOUCH_DO_NOTHING);

    /* OK and Back act on release, and only where they were pressed. */
    press(3, RR_TOUCH_OK, 16000);
    CHECK(lift(3, RR_TOUCH_OK, 16050) == RR_TOUCH_DO_OK);
    press(3, RR_TOUCH_OK, 16100);
    CHECK(rr_touch_up(&touch, 3, phone.width / 2, phone.height / 2, 16150) == RR_TOUCH_DO_NOTHING);

    /* Leaving the menus lets go of a held direction. */
    CHECK(rr_touch_down(&touch, 4, up.x, up.y, 17000) == RR_TOUCH_DO_UP);
    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_RIDE, false, true}, 17100);
    CHECK(!at(RR_TOUCH_PAD_UP).shown && !at(RR_TOUCH_OK).shown);
    CHECK(rr_touch_repeat(&touch, 18000) == RR_TOUCH_DO_NOTHING);
}

static void editing(void)
{
    begin(&phone, RR_TOUCH_MODE_EDIT);
    CHECK(at(RR_TOUCH_DISMOUNT).shown);
    RRTouchPlace before = at(RR_TOUCH_KICK);
    rr_touch_down(&touch, 1, before.x, before.y, 1000);
    for (int step = 1; step <= 50; ++step) rr_touch_move(&touch, 1, before.x - step * 4, before.y - step, 1000);
    CHECK(rr_touch_up(&touch, 1, before.x - 200, before.y - 50, 1100) == RR_TOUCH_DO_NOTHING);
    CHECK(fabsf(at(RR_TOUCH_KICK).x - (before.x - 200)) < 3 && fabsf(at(RR_TOUCH_KICK).y - (before.y - 50)) < 3);
    /* Dragged past the edge, it stops there and comes straight back. */
    RRTouchPlace moved = at(RR_TOUCH_KICK);
    rr_touch_down(&touch, 1, moved.x, moved.y, 1200);
    rr_touch_move(&touch, 1, 5000, moved.y, 1210);
    CHECK(at(RR_TOUCH_KICK).x + at(RR_TOUCH_KICK).rx <= phone.width + 0.5f);
    rr_touch_up(&touch, 1, 5000, moved.y, 1220);
    float edge = at(RR_TOUCH_KICK).x;
    rr_touch_down(&touch, 1, edge, moved.y, 1300);
    rr_touch_move(&touch, 1, edge - 100, moved.y, 1310);
    CHECK(fabsf(at(RR_TOUCH_KICK).x - (edge - 100)) < 5);
    rr_touch_up(&touch, 1, edge - 100, moved.y, 1320);
    /* The same offsets mirror for the other hand. */
    float from_right = phone.width - at(RR_TOUCH_KICK).x;
    RRTouchOptions options = touch.options;
    options.left_handed = true;
    rr_touch_set_options(&touch, &options);
    CHECK(fabsf(at(RR_TOUCH_KICK).x - phone.inset_left - from_right) < 3);
    press(1, RR_TOUCH_EDIT_DONE, 1400);
    CHECK(lift(1, RR_TOUCH_EDIT_DONE, 1410) == RR_TOUCH_DO_EDIT_DONE);
    press(1, RR_TOUCH_EDIT_RESET, 1500);
    CHECK(lift(1, RR_TOUCH_EDIT_RESET, 1510) == RR_TOUCH_DO_EDIT_RESET);
}

static void bad_options(void)
{
    RRTouchOptions options;
    memset(&options, 0x7f, sizeof options);
    rr_touch_clean_options(&options);
    CHECK(options.steering == RR_TOUCH_STEER_STICK && options.size == RR_TOUCH_SIZE_MAX);
    CHECK(options.offset[3][1] == RR_TOUCH_OFFSET_LIMIT);
    rr_touch_start(&touch, NULL);
    rr_touch_set_game(&touch, &(RRTouchGame){RR_TOUCH_MODE_RIDE, true, true}, 0); /* No screen size yet. */
    for (int i = 0; i < RR_TOUCH_CONTROLS; ++i) CHECK(!touch.places[i].shown);
}

int main(void)
{
    layouts();
    steering();
    throttle();
    two_hands();
    commands();
    menu_pad();
    editing();
    bad_options();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else puts("touch core: all checks passed");
    return failures != 0;
}
