#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "touch_overlay.h"
#include "touch_controls.h"
#include "paint.h"
#include "panel_kit.h"
#include "../app/display_strings.h"
#include "../shim/shim.h"
#include "../touch/touch_art.h"

enum {
    YELLOW = 0xffd21e, GREEN = 0x6fdc78, RED = 0xff6a5c, BLUE = 0x55c0ff, WHITE = 0xffffff, INK = 0x101014,
    BUTTONS_LAYER = 0, PANEL_LAYER = 1, ATLAS_WIDTH = 2048, ATLAS_LIMIT = 4096, FADE_MS = 90, NITRO_PIPS = 5,
    LABEL_HEIGHT = 14 /* Layout units. */
};

typedef enum Picture {
    PIC_BLOCK,       /* Solid white. */
    PIC_DISC,
    PIC_RING,
    PIC_DISC_SMALL,
    PIC_RING_SMALL,
    PIC_PILL,        /* The pause buttons. */
    PIC_PILL_RING,
    PIC_PILL_SMALL,  /* The layout editor's buttons. */
    PIC_PILL_SMALL_RING,
    PIC_HINT,
    PIC_ICON,
    PIC_LABEL = PIC_ICON + RR_TOUCH_CONTROLS,
    PIC_WALK_UP = PIC_LABEL + RR_TOUCH_CONTROLS,
    PIC_WALK_LEFT,
    PIC_WALK_RIGHT,
    PICTURES
} Picture;

typedef struct Cell {
    uint16_t x, y, width, height;
} Cell;

typedef struct Look {
    int icon; /* RRTouchIcon or -1 */
    int text; /* RRTouchText or -1 */
    uint32_t accent;
} Look;

static const Look looks[RR_TOUCH_CONTROLS] = {
    [RR_TOUCH_STICK] = {-1, -1, WHITE},
    [RR_TOUCH_LEFT] = {RR_TOUCH_ICON_LEFT, -1, WHITE},
    [RR_TOUCH_RIGHT] = {RR_TOUCH_ICON_RIGHT, -1, WHITE},
    [RR_TOUCH_GAS] = {RR_TOUCH_ICON_GAS, RR_TOUCH_TEXT_GAS, GREEN},
    [RR_TOUCH_BRAKE] = {RR_TOUCH_ICON_BRAKE, RR_TOUCH_TEXT_BRAKE, RED},
    [RR_TOUCH_SWING] = {RR_TOUCH_ICON_SWING, RR_TOUCH_TEXT_SWING, WHITE},
    [RR_TOUCH_KICK] = {RR_TOUCH_ICON_KICK, RR_TOUCH_TEXT_KICK, WHITE},
    [RR_TOUCH_BACKHAND] = {RR_TOUCH_ICON_BACKHAND, RR_TOUCH_TEXT_BACKHAND, WHITE},
    [RR_TOUCH_NITRO] = {RR_TOUCH_ICON_NITRO, RR_TOUCH_TEXT_NITRO, BLUE},
    [RR_TOUCH_TAUNT] = {RR_TOUCH_ICON_TAUNT, RR_TOUCH_TEXT_TAUNT, WHITE},
    [RR_TOUCH_DISMOUNT] = {RR_TOUCH_ICON_DISMOUNT, RR_TOUCH_TEXT_DISMOUNT, WHITE},
    [RR_TOUCH_PAUSE] = {RR_TOUCH_ICON_PAUSE, -1, WHITE},
    [RR_TOUCH_BACK] = {RR_TOUCH_ICON_BACK, -1, WHITE},
    [RR_TOUCH_OPTIONS] = {RR_TOUCH_ICON_OPTIONS, RR_TOUCH_TEXT_OPTIONS, WHITE},
    [RR_TOUCH_RESUME] = {RR_TOUCH_ICON_PLAY, RR_TOUCH_TEXT_RESUME, YELLOW},
    [RR_TOUCH_QUIT] = {RR_TOUCH_ICON_QUIT, RR_TOUCH_TEXT_QUIT, WHITE},
    [RR_TOUCH_EDIT_DONE] = {-1, RR_TOUCH_TEXT_DONE, YELLOW},
    [RR_TOUCH_EDIT_RESET] = {-1, RR_TOUCH_TEXT_RESET, WHITE},
    [RR_TOUCH_EXIT] = {RR_TOUCH_ICON_EXIT, -1, WHITE},
    [RR_TOUCH_OK] = {RR_TOUCH_ICON_OK, -1, GREEN},
    [RR_TOUCH_PAD_UP] = {RR_TOUCH_ICON_UP, -1, WHITE},
    [RR_TOUCH_PAD_DOWN] = {RR_TOUCH_ICON_DOWN, -1, WHITE},
    [RR_TOUCH_PAD_LEFT] = {RR_TOUCH_ICON_LEFT, -1, WHITE},
    [RR_TOUCH_PAD_RIGHT] = {RR_TOUCH_ICON_RIGHT, -1, WHITE},
};

static uint32_t *atlas;
static int atlas_height;
static Cell cells[PICTURES];
static uint64_t atlas_generation;
static float atlas_unit, atlas_size, atlas_menu;
static unsigned atlas_language;
static bool atlas_paused, buttons_shown;
static RRSprite sprites[RR_SPRITE_LIMIT], last_sprites[RR_SPRITE_LIMIT];
static uint32_t sprite_count, last_count;
static uint64_t pressed_at[RR_TOUCH_CONTROLS];
static PanelCanvas scratch, panel_picture;

/* --- the picture sheet -------------------------------------------------------------------------- */

typedef struct Sheet {
    uint8_t *alpha;
    int x, y, row, used;
    bool full;
} Sheet;

static uint8_t *reserve(Sheet *sheet, Picture picture, int width, int height)
{
    width = rr95_at_least_one(width);
    height = rr95_at_least_one(height);
    if (width + 2 > ATLAS_WIDTH) {
        sheet->full = true;
        return NULL;
    }
    if (sheet->x + width + 2 > ATLAS_WIDTH) {
        sheet->x = 0;
        sheet->y += sheet->row;
        sheet->row = 0;
    }
    if (sheet->y + height + 2 > ATLAS_LIMIT) {
        sheet->full = true;
        return NULL;
    }
    int x = sheet->x + 1, y = sheet->y + 1;
    cells[picture] = (Cell){(uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height};
    sheet->x += width + 2;
    if (height + 2 > sheet->row) sheet->row = height + 2;
    if (y + height + 1 > sheet->used) sheet->used = y + height + 1;
    return sheet->alpha + (size_t)y * ATLAS_WIDTH + x;
}

static void add_pill(Sheet *sheet, Picture picture, float width, float height, float stroke)
{
    int w = (int)lroundf(width), h = (int)lroundf(height);
    uint8_t *out = reserve(sheet, picture, w, h);
    if (out) rr_touch_draw_pill(out, rr95_at_least_one(w), rr95_at_least_one(h), ATLAS_WIDTH, stroke);
}

static void add_icon(Sheet *sheet, Picture picture, RRTouchIcon icon, float size)
{
    int s = rr95_at_least_one((int)lroundf(size));
    uint8_t *out = reserve(sheet, picture, s, s);
    if (out) rr_touch_draw_icon(icon, out, s, ATLAS_WIDTH);
}

static void add_text(Sheet *sheet, Picture picture, const char *text, float height, int most)
{
    int px = rr95_at_least_one((int)lroundf(height)), width = panel_text_width(text, PANEL_BOLD, px) + 2;
    if (most > 0 && width > most) {
        px = rr95_at_least_one(px * most / width);
        width = panel_text_width(text, PANEL_BOLD, px) + 2;
    }
    if (width > panel_width) width = panel_width;
    int tall = px + px / 4 + 2;
    uint8_t *out = reserve(sheet, picture, width, tall);
    if (!out) return;
    memset(panel_canvas, 0, (size_t)panel_width * panel_height * 4);
    panel_text(text, 0, 0, width, tall, PANEL_BOLD, px, PANEL_WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    for (int y = 0; y < tall; ++y)
        for (int x = 0; x < width; ++x) out[(size_t)y * ATLAS_WIDTH + x] = (uint8_t)(panel_canvas[(size_t)y * panel_width + x] >> 24);
}

static bool build_atlas(const RRTouch *touch)
{
    bool paused = touch->game.mode == RR_TOUCH_MODE_PAUSED;
    float unit = touch->unit, size = touch->button_unit, menu = touch->places[RR_TOUCH_OK].rx;
    unsigned language = rr_display_language();
    if (atlas && unit == atlas_unit && size == atlas_size && menu == atlas_menu && language == atlas_language &&
        paused == atlas_paused)
        return true;
    Sheet sheet = {calloc((size_t)ATLAS_WIDTH * ATLAS_LIMIT, 1), 0, 0, 0, 0, false};
    if (!sheet.alpha) return false;
    panel_swap(&scratch);
    if (!panel_ensure_canvas((int)(420 * unit) + 8, (int)(40 * unit) + 8)) {
        panel_swap(&scratch);
        free(sheet.alpha);
        return false;
    }
    memset(cells, 0, sizeof cells);
    uint8_t *block = reserve(&sheet, PIC_BLOCK, 8, 8);
    for (int y = 0; block && y < 8; ++y) memset(block + (size_t)y * ATLAS_WIDTH, 255, 8);
    float line = fmaxf(1.5f, 1.8f * unit), large = 2 * 48 * size, little = 2 * 30 * size;
    add_pill(&sheet, PIC_DISC, large, large, 0);
    add_pill(&sheet, PIC_RING, large, large, line);
    add_pill(&sheet, PIC_DISC_SMALL, little, little, 0);
    add_pill(&sheet, PIC_RING_SMALL, little, little, line);
    if (paused) {
        const RRTouchPlace *pill = &touch->places[RR_TOUCH_RESUME];
        add_pill(&sheet, PIC_PILL, pill->rx * 2, pill->ry * 2, 0);
        add_pill(&sheet, PIC_PILL_RING, pill->rx * 2, pill->ry * 2, line);
    }
    const RRTouchPlace *edit = &touch->places[RR_TOUCH_EDIT_DONE];
    add_pill(&sheet, PIC_PILL_SMALL, edit->rx * 2, edit->ry * 2, 0);
    add_pill(&sheet, PIC_PILL_SMALL_RING, edit->rx * 2, edit->ry * 2, line);
    for (int i = 0; i < RR_TOUCH_CONTROLS; ++i) {
        const RRTouchPlace *place = &touch->places[i];
        bool pill = (i >= RR_TOUCH_RESUME && i <= RR_TOUCH_EDIT_RESET) || (i == RR_TOUCH_OPTIONS && paused);
        float icon = pill ? 24 * unit : place->rx * (looks[i].text >= 0 ? 1.02f : 1.15f);
        if (i == RR_TOUCH_OPTIONS && !paused) icon = place->rx * 1.15f;
        if (i >= RR_TOUCH_PAD_UP) icon = place->rx * 0.95f;
        if (looks[i].icon >= 0) add_icon(&sheet, (Picture)(PIC_ICON + i), (RRTouchIcon)looks[i].icon, icon);
        if (looks[i].text < 0) continue;
        float height = pill ? 17 * unit : fminf(LABEL_HEIGHT * unit, place->rx * 0.34f);
        int most = pill ? (int)(place->rx * 2 - (looks[i].icon >= 0 ? 58 : 20) * unit) : (int)(place->rx * 1.45f);
        add_text(&sheet, (Picture)(PIC_LABEL + i), rr95_touch_text((RRTouchText)looks[i].text), height, most);
    }
    add_text(&sheet, PIC_HINT, rr95_touch_text(RR_TOUCH_TEXT_EDIT_HINT), 19 * unit, 0);
    float arrow = 20 * size;
    add_icon(&sheet, PIC_WALK_UP, RR_TOUCH_ICON_GAS, arrow);
    add_icon(&sheet, PIC_WALK_LEFT, RR_TOUCH_ICON_LEFT, arrow);
    add_icon(&sheet, PIC_WALK_RIGHT, RR_TOUCH_ICON_RIGHT, arrow);
    panel_swap(&scratch);
    int height = 64;
    while (height < sheet.used) height *= 2;
    uint32_t *pixels = height == atlas_height && atlas ? atlas : realloc(atlas, (size_t)ATLAS_WIDTH * height * 4);
    if (sheet.full || !pixels) {
        shim_log("touch: the controls do not fit their picture sheet");
        free(sheet.alpha);
        if (pixels) atlas = pixels;
        return false;
    }
    atlas = pixels;
    atlas_height = height;
    for (size_t i = 0; i < (size_t)ATLAS_WIDTH * height; ++i) atlas[i] = (uint32_t)sheet.alpha[i] << 24 | 0xffffff;
    free(sheet.alpha);
    ++atlas_generation;
    atlas_unit = unit;
    atlas_size = size;
    atlas_menu = menu;
    atlas_language = language;
    atlas_paused = paused;
    return true;
}

/* --- drawing ------------------------------------------------------------------------------------ */

static uint32_t tint(uint32_t color, float alpha)
{
    if (alpha < 0) alpha = 0;
    if (alpha > 1) alpha = 1;
    return (uint32_t)lroundf(alpha * 255) << 24 | (color & 0xffffff);
}

static void put(Picture picture, float x, float y, float width, float height, uint32_t color)
{
    const Cell *cell = &cells[picture];
    if (sprite_count == RR_SPRITE_LIMIT || !cell->width || !(color >> 24)) return;
    sprites[sprite_count++] = (RRSprite){x - width / 2, y - height / 2, width, height, cell->x, cell->y, cell->width,
                                         cell->height, color};
}

/* At the size it was drawn, on whole pixels, so small text and icons stay sharp. */
static void put_exact(Picture picture, float x, float y, float scale, uint32_t color)
{
    float width = cells[picture].width, height = cells[picture].height;
    if (scale != 1) put(picture, x, y, width * scale, height * scale, color);
    else put(picture, roundf(x - width / 2) + width / 2, roundf(y - height / 2) + height / 2, width, height, color);
}

static uint32_t mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        float from = (float)(a >> shift & 255), to = (float)(b >> shift & 255);
        out |= (uint32_t)lroundf(from + (to - from) * t) << shift;
    }
    return out;
}

/* 1 while held, falling to 0 just after. */
static float glow(const RRTouch *touch, RRTouchControl control, uint64_t now)
{
    if (rr_touch_pressed(touch, control, now) && (control != RR_TOUCH_STICK)) pressed_at[control] = now;
    if (!pressed_at[control] || now - pressed_at[control] >= FADE_MS) return 0;
    return 1 - (float)(now - pressed_at[control]) / FADE_MS;
}

static void draw_round(const RRTouch *touch, RRTouchControl control, float opacity, bool ready, uint64_t now)
{
    const RRTouchPlace *place = &touch->places[control];
    const Look *look = &looks[control];
    float held = glow(touch, control, now), r = place->rx * (1 + 0.07f * held);
    bool small = place->rx < 40 * touch->button_unit;
    uint32_t accent = look->accent == WHITE ? (uint32_t)YELLOW : look->accent;
    float fade = ready ? 1 : 0.4f;
    put(small ? PIC_DISC_SMALL : PIC_DISC, place->x, place->y, r * 2, r * 2,
        tint(mix(INK, accent, held), (0.55f * opacity * (1 - held) + (0.45f + 0.55f * opacity) * held) * fade));
    put(small ? PIC_RING_SMALL : PIC_RING, place->x, place->y, r * 2, r * 2,
        tint(look->accent == WHITE ? WHITE : accent, (0.85f + 0.4f * held) * opacity * fade));
    uint32_t face = mix(look->accent, INK, held);
    float face_alpha = (1.45f * opacity + 0.15f) * fade;
    bool label = look->text >= 0 && control != RR_TOUCH_OPTIONS && cells[PIC_LABEL + control].height;
    float lift = label ? place->rx * 0.17f : 0;
    put_exact((Picture)(PIC_ICON + control), place->x, place->y - lift, 1 + 0.07f * held, tint(face, face_alpha));
    if (label) put_exact((Picture)(PIC_LABEL + control), place->x, place->y + place->rx * 0.56f, 1, tint(face, face_alpha));
}

static void draw_stick(const RRTouch *touch, float opacity)
{
    float r = touch->stick_radius, x = touch->stick_x, y = touch->stick_y;
    bool held = touch->stick_held, walking = touch->game.mode == RR_TOUCH_MODE_WALK;
    float strength = held ? opacity : opacity * 0.75f;
    put(PIC_DISC, x, y, r * 2, r * 2, tint(INK, 0.40f * strength));
    put(PIC_RING, x, y, r * 2, r * 2, tint(touch->stick_lean ? YELLOW : WHITE, (touch->stick_lean ? 1.5f : 0.7f) * strength));
    float out = r * 0.74f;
    put_exact(PIC_WALK_LEFT, x - out, y, 1, tint(touch->stick_lean < 0 ? YELLOW : WHITE, 0.9f * strength));
    put_exact(PIC_WALK_RIGHT, x + out, y, 1, tint(touch->stick_lean > 0 ? YELLOW : WHITE, 0.9f * strength));
    if (walking) put_exact(PIC_WALK_UP, x, y - out, 1, tint(WHITE, 0.9f * strength));
    float knob = r * 0.92f;
    put(PIC_DISC_SMALL, touch->knob_x, touch->knob_y, knob, knob, tint(held ? YELLOW : WHITE, (held ? 1.1f : 0.6f) * strength));
}

static void draw_pill(const RRTouch *touch, RRTouchControl control, bool small, uint64_t now)
{
    const RRTouchPlace *place = &touch->places[control];
    const Look *look = &looks[control];
    float held = glow(touch, control, now), scale = 1 + 0.04f * held;
    bool bright = look->accent == YELLOW;
    uint32_t face = bright ? (uint32_t)INK : mix(WHITE, INK, held);
    put(small ? PIC_PILL_SMALL : PIC_PILL, place->x, place->y, place->rx * 2 * scale, place->ry * 2 * scale,
        tint(bright ? (uint32_t)YELLOW : mix(INK, YELLOW, held), bright ? 0.95f : 0.8f));
    put(small ? PIC_PILL_SMALL_RING : PIC_PILL_RING, place->x, place->y, place->rx * 2 * scale, place->ry * 2 * scale,
        tint(bright ? YELLOW : WHITE, 0.8f));
    float text = cells[PIC_LABEL + control].width, icon = look->icon >= 0 ? cells[PIC_ICON + control].width : 0;
    float gap = icon ? 7 * touch->unit : 0, left = place->x - (icon + gap + text) / 2;
    if (icon) put_exact((Picture)(PIC_ICON + control), left + icon / 2, place->y, 1, tint(face, 1));
    put_exact((Picture)(PIC_LABEL + control), left + icon + gap + text / 2, place->y, 1, tint(face, 1));
}

void rr95_touch_overlay_show(const RRTouch *touch, int nitro_left, uint64_t now)
{
    if (!g_shim.renderer || !g_shim.renderer_api->sprites_set || !build_atlas(touch)) return;
    sprite_count = 0;
    RRTouchMode mode = touch->game.mode;
    bool editor = mode == RR_TOUCH_MODE_EDIT;
    float opacity = (float)touch->options.opacity / 100;
    if (editor) {
        opacity = fmaxf(opacity, 0.6f);
        put(PIC_BLOCK, touch->view.width / 2, touch->view.height / 2, touch->view.width, touch->view.height, tint(0, 0.62f));
        put_exact(PIC_HINT, touch->view.width / 2, touch->view.height * 0.30f, 1, tint(WHITE, 0.95f));
    }
    if (touch->places[RR_TOUCH_STICK].shown) draw_stick(touch, opacity);
    if (touch->places[RR_TOUCH_PAD_UP].shown) {
        /* A faint base ties the four arms into one D-pad. */
        float across = touch->pad_reach * 2;
        put(PIC_DISC, touch->pad_x, touch->pad_y, across, across, tint(INK, 0.28f));
        put(PIC_RING, touch->pad_x, touch->pad_y, across, across, tint(WHITE, 0.30f));
    }
    for (int i = RR_TOUCH_LEFT; i < RR_TOUCH_CONTROLS; ++i) {
        RRTouchControl control = (RRTouchControl)i;
        const RRTouchPlace *place = &touch->places[i];
        if (!place->shown || place->rx <= 0) continue;
        if (place->rx != place->ry) {
            draw_pill(touch, control, control >= RR_TOUCH_EDIT_DONE, now);
            continue;
        }
        bool nitro = control == RR_TOUCH_NITRO, chosen = editor && touch->edited == control;
        draw_round(touch, control, i >= RR_TOUCH_MOVABLE ? 0.6f : chosen ? 1 : opacity,
                   !nitro || touch->game.nitro_ready || mode != RR_TOUCH_MODE_RIDE, now);
        if (nitro && mode == RR_TOUCH_MODE_RIDE) {
            /* One dot over the button for each boost left. */
            int dots = nitro_left < NITRO_PIPS ? nitro_left : NITRO_PIPS;
            float step = 9 * touch->unit, size = 5.5f * touch->unit;
            for (int dot = 0; dot < dots; ++dot)
                put(PIC_DISC_SMALL, place->x + ((float)dot - (float)(dots - 1) / 2) * step, place->y - place->rx - size, size,
                    size, tint(BLUE, opacity * 1.5f));
        }
    }
    static uint64_t sent_generation;
    if (buttons_shown && sprite_count == last_count && sent_generation == atlas_generation &&
        !memcmp(sprites, last_sprites, sprite_count * sizeof *sprites))
        return;
    RRSpriteLayer layer = {atlas, ATLAS_WIDTH, (uint32_t)atlas_height, atlas_generation, sprites, sprite_count};
    if (g_shim.renderer_api->sprites_set(g_shim.renderer, BUTTONS_LAYER, &layer) != RR_OK) {
        static bool reported;
        if (!reported) shim_log("touch: %s", g_shim.renderer_api->last_error(g_shim.renderer));
        reported = true;
        return;
    }
    memcpy(last_sprites, sprites, sprite_count * sizeof *sprites);
    last_count = sprite_count;
    sent_generation = atlas_generation;
    buttons_shown = true;
    shim_mark_display_dirty();
}

void rr95_touch_overlay_hide(void)
{
    if (!buttons_shown) return;
    buttons_shown = false;
    last_count = 0;
    if (g_shim.renderer && g_shim.renderer_api->sprites_set) g_shim.renderer_api->sprites_set(g_shim.renderer, BUTTONS_LAYER, NULL);
    shim_mark_display_dirty();
}

/* --- the options panel ----------------------------------------------------------------------------- */

enum {
    PANEL_WIDE = 460, HEAD = 40, ROW = 37, FOOT = 56, PAD = 18,
    ROW_STEERING = 0, ROW_SENSITIVITY, ROW_AUTO_GAS, ROW_SIZE, ROW_OPACITY, ROW_VIBRATION, ROW_LEFT_HANDED, ROWS,
    PANEL_TALL = HEAD + ROWS * ROW + FOOT, SLIDER_LEFT = 214, SLIDER_RIGHT = 392, SWITCH_WIDE = 52, SWITCH_TALL = 26,
    PANEL_RADIUS = 12, EXIT_WIDE = 356, EXIT_PAD = 28, EXIT_GAP = 20, EXIT_TOP = 76, EXIT_BOTTOM = EXIT_TOP + 44,
    EXIT_TALL = EXIT_BOTTOM + EXIT_PAD, CANCEL_RIGHT = (EXIT_WIDE - EXIT_GAP) / 2, EXIT_LEFT = CANCEL_RIGHT + EXIT_GAP,
    SEGMENTS_LEFT = 184
};

static const struct { RRTouchText text; int low, high; } sliders[ROWS] = {
    [ROW_SENSITIVITY] = {RR_TOUCH_TEXT_SENSITIVITY, RR_TOUCH_SENSITIVITY_MIN, RR_TOUCH_SENSITIVITY_MAX},
    [ROW_SIZE] = {RR_TOUCH_TEXT_SIZE, RR_TOUCH_SIZE_MIN, RR_TOUCH_SIZE_MAX},
    [ROW_OPACITY] = {RR_TOUCH_TEXT_OPACITY, RR_TOUCH_OPACITY_MIN, RR_TOUCH_OPACITY_MAX},
};
static const struct { float left, right; } feet[3] = {{PAD, 190}, {200, 318}, {328, PANEL_WIDE - PAD}};

static struct {
    bool shown, dragging, confirming_exit, exit_armed;
    float left, top, unit;
    RRTouchOptions options;
    bool vibration;
    unsigned language;
    int row;
    int64_t finger;
    uint64_t generation;
} panel;

static int *slider_value(RRTouchOptions *options, int row)
{
    return row == ROW_SENSITIVITY ? &options->sensitivity : row == ROW_SIZE ? &options->size : &options->opacity;
}

static void panel_button(float left, float top, float right, float bottom, const char *text, bool bright)
{
    int x = panel_u(left), y = panel_u(top), w = panel_u(right) - x, h = panel_u(bottom) - y, r = panel_u(7);
    panel_fill_rounded(x, y, w, h, r, bright ? PANEL_YELLOW : 0xff2a2a32u);
    int px = panel_u(15), most = w - panel_u(10), width = panel_text_width(text, PANEL_BOLD, px);
    if (width > most) px = px * most / width;
    panel_text(text, x, y, x + w, y + h, PANEL_BOLD, px, bright ? 0xff101014u : PANEL_WHITE,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void panel_switch(float top, bool on)
{
    int x = panel_u(PANEL_WIDE - PAD - SWITCH_WIDE), y = panel_u(top + (ROW - SWITCH_TALL) / 2.0);
    int w = panel_u(SWITCH_WIDE), h = panel_u(SWITCH_TALL), gap = panel_u(3), knob = h - 2 * gap;
    panel_fill_rounded(x, y, w, h, h / 2, on ? PANEL_YELLOW : 0xff3a3a44u);
    panel_fill_rounded(on ? x + w - gap - knob : x + gap, y + gap, knob, knob, knob / 2, on ? 0xff101014u : 0xffc8c8d0u);
}

static void draw_panel(void)
{
    int width = panel_width, height = panel_height;
    memset(panel_canvas, 0, (size_t)width * height * 4);
    panel_fill_rounded(0, 0, width, height, panel_u(PANEL_RADIUS), 0xf2101014u);
    panel_stroke_rounded(0, 0, width, height, panel_u(PANEL_RADIUS), rr95_at_least_one(panel_u(1)), 0xff44444eu, 0);
    if (panel.confirming_exit) {
        panel_text(rr95_touch_text(RR_TOUCH_TEXT_EXIT_TITLE), panel_u(PAD), 0, width - panel_u(PAD), panel_u(EXIT_TOP),
                   PANEL_BOLD, panel_u(22), PANEL_YELLOW, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        panel_button(EXIT_PAD, EXIT_TOP, CANCEL_RIGHT, EXIT_BOTTOM, rr95_touch_text(RR_TOUCH_TEXT_CANCEL), false);
        panel_button(EXIT_LEFT, EXIT_TOP, EXIT_WIDE - EXIT_PAD, EXIT_BOTTOM, rr95_touch_text(RR_TOUCH_TEXT_EXIT), true);
        return;
    }
    panel_text(rr95_touch_text(RR_TOUCH_TEXT_TITLE), panel_u(PAD), 0, width - panel_u(PAD), panel_u(HEAD), PANEL_BOLD,
               panel_u(20), PANEL_YELLOW, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    static const RRTouchText names[ROWS] = {RR_TOUCH_TEXT_STEERING, RR_TOUCH_TEXT_SENSITIVITY, RR_TOUCH_TEXT_AUTO_GAS,
                                            RR_TOUCH_TEXT_SIZE, RR_TOUCH_TEXT_OPACITY, RR_TOUCH_TEXT_VIBRATION,
                                            RR_TOUCH_TEXT_LEFT_HANDED};
    for (int row = 0; row < ROWS; ++row) {
        int top = HEAD + row * ROW;
        panel_fill_rect(panel_u(PAD), panel_u(top), width - panel_u(PAD), panel_u(top) + rr95_at_least_one(panel_u(0.6)), 0xff2a2a32u);
        int right = row == ROW_STEERING ? SEGMENTS_LEFT - 6 : sliders[row].high ? SLIDER_LEFT - 12 : PANEL_WIDE - PAD - SWITCH_WIDE - 8;
        const char *name = rr95_touch_text(names[row]);
        int px = panel_u(17), most = panel_u(right) - panel_u(PAD), measured = panel_text_width(name, PANEL_REGULAR, px);
        if (measured > most) px = px * most / measured;
        panel_text(name, panel_u(PAD), panel_u(top), panel_u(right), panel_u(top + ROW), PANEL_REGULAR, px, PANEL_WHITE,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (sliders[row].high) {
            int value = *slider_value(&panel.options, row), y = panel_u(top + ROW / 2.0), thick = panel_u(5);
            int x0 = panel_u(SLIDER_LEFT), x1 = panel_u(SLIDER_RIGHT), knob = panel_u(20);
            int at = x0 + (x1 - x0) * (value - sliders[row].low) / (sliders[row].high - sliders[row].low);
            panel_fill_rounded(x0, y - thick / 2, x1 - x0, thick, thick / 2, 0xff3a3a44u);
            panel_fill_rounded(x0, y - thick / 2, at - x0, thick, thick / 2, PANEL_YELLOW);
            panel_fill_rounded(at - knob / 2, y - knob / 2, knob, knob, knob / 2, PANEL_WHITE);
            char text[16];
            snprintf(text, sizeof text, "%d%%", value);
            panel_text(text, x1 + panel_u(10), panel_u(top), width - panel_u(PAD), panel_u(top + ROW), PANEL_BOLD, panel_u(15),
                       PANEL_DIM, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }
    static const RRTouchText kinds[RR_TOUCH_STEER_KINDS] = {RR_TOUCH_TEXT_STICK, RR_TOUCH_TEXT_BUTTONS, RR_TOUCH_TEXT_TILT};
    float segment = (float)(PANEL_WIDE - PAD - SEGMENTS_LEFT) / RR_TOUCH_STEER_KINDS;
    for (int i = 0; i < RR_TOUCH_STEER_KINDS; ++i) {
        float left = SEGMENTS_LEFT + (float)i * segment;
        panel_button(left + 2, HEAD + 5, left + segment - 2, HEAD + ROW - 5, rr95_touch_text(kinds[i]),
                     (int)panel.options.steering == i);
    }
    panel_switch(HEAD + ROW_AUTO_GAS * ROW, panel.options.auto_gas);
    panel_switch(HEAD + ROW_VIBRATION * ROW, panel.vibration);
    panel_switch(HEAD + ROW_LEFT_HANDED * ROW, panel.options.left_handed);
    static const RRTouchText buttons[3] = {RR_TOUCH_TEXT_MOVE, RR_TOUCH_TEXT_DEFAULTS, RR_TOUCH_TEXT_DONE};
    for (int i = 0; i < 3; ++i)
        panel_button(feet[i].left, PANEL_TALL - 46, feet[i].right, PANEL_TALL - 12, rr95_touch_text(buttons[i]), i == 2);
}

void rr95_touch_panel_show(const RRTouchOptions *options, bool vibration, const RRTouchView *view, float unit,
                           bool confirming_exit)
{
    if (!g_shim.renderer || !g_shim.renderer_api->sprites_set || unit <= 0) return;
    unit = fminf(unit * 1.08f, (view->height - view->inset_top - view->inset_bottom) / (PANEL_TALL + 8));
    unit = fminf(unit, (view->width - view->inset_left - view->inset_right) / (PANEL_WIDE + 8));
    int width = (int)((confirming_exit ? EXIT_WIDE : PANEL_WIDE) * unit);
    int height = (int)((confirming_exit ? EXIT_TALL : PANEL_TALL) * unit);
    float left = floorf((view->width - (float)width) / 2), top = floorf((view->height - (float)height) / 2);
    bool same = panel.shown && panel.confirming_exit == confirming_exit &&
                !memcmp(options, &panel.options, sizeof *options) && vibration == panel.vibration &&
                unit == panel.unit && left == panel.left && top == panel.top && panel.language == rr_display_language();
    if (same || width < 64 || height < 64) return;
    panel.confirming_exit = confirming_exit;
    panel.options = *options;
    panel.vibration = vibration;
    panel.unit = unit;
    panel.left = left;
    panel.top = top;
    panel.language = rr_display_language();
    panel_swap(&panel_picture);
    if (panel_ensure_canvas(width, height)) {
        panel_unit = unit;
        draw_panel();
        /* The panel kit leaves colors multiplied by alpha. */
        for (size_t i = 0; i < (size_t)width * height; ++i) {
            uint32_t pixel = panel_canvas[i], alpha = pixel >> 24;
            if (!alpha || alpha == 255) continue;
            uint32_t red = (pixel >> 16 & 255) * 255 / alpha, green = (pixel >> 8 & 255) * 255 / alpha;
            uint32_t blue = (pixel & 255) * 255 / alpha;
            panel_canvas[i] = alpha << 24 | (red > 255 ? 255 : red) << 16 | (green > 255 ? 255 : green) << 8 |
                              (blue > 255 ? 255 : blue);
        }
        RRSprite sprites[2];
        unsigned count = 0;
        /* Stretch a patch of the panel background behind the prompt to dim the menu. */
        if (confirming_exit)
            sprites[count++] = (RRSprite){0, 0, view->width, view->height, panel_u(14), panel_u(6), 2, 2, 0x88ffffffu};
        sprites[count++] = (RRSprite){left, top, (float)width, (float)height, 0, 0, (uint16_t)width, (uint16_t)height, 0xffffffffu};
        RRSpriteLayer layer = {panel_canvas, (uint32_t)width, (uint32_t)height, ++panel.generation, sprites, count};
        panel.shown = g_shim.renderer_api->sprites_set(g_shim.renderer, PANEL_LAYER, &layer) == RR_OK;
    }
    panel_swap(&panel_picture);
    shim_mark_display_dirty();
}

void rr95_touch_panel_hide(void)
{
    if (!panel.shown) return;
    panel.shown = panel.dragging = panel.exit_armed = false;
    if (g_shim.renderer && g_shim.renderer_api->sprites_set) g_shim.renderer_api->sprites_set(g_shim.renderer, PANEL_LAYER, NULL);
    shim_mark_display_dirty();
}

void rr95_touch_panel_release(void)
{
    panel.dragging = panel.exit_armed = false;
}

static RRTouchPanelAction slide(float x, RRTouchOptions *options)
{
    int low = sliders[panel.row].low, high = sliders[panel.row].high;
    float t = ((x - panel.left) / panel.unit - SLIDER_LEFT) / (SLIDER_RIGHT - SLIDER_LEFT);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    int value = low + 5 * (int)lroundf(t * (float)(high - low) / 5), *current = slider_value(options, panel.row);
    if (value == *current) return RR_TOUCH_PANEL_NONE;
    *current = value;
    return RR_TOUCH_PANEL_CHANGED;
}

bool rr95_touch_outside_exit(float x, float y)
{
    if (!panel.shown || !panel.confirming_exit) return false;
    return !panel_rounded_coverage((int)floorf(x - panel.left), (int)floorf(y - panel.top), 0, 0,
                                   (int)(EXIT_WIDE * panel.unit), (int)(EXIT_TALL * panel.unit),
                                   (int)lroundf(PANEL_RADIUS * panel.unit));
}

static bool on_exit_button(float px, float py)
{
    return px >= EXIT_LEFT && px <= EXIT_WIDE - EXIT_PAD && py >= EXIT_TOP && py <= EXIT_BOTTOM;
}

RRTouchPanelAction rr95_touch_panel_down(int64_t id, float x, float y, RRTouchOptions *options, bool *vibration)
{
    if (!panel.shown || panel.dragging) return RR_TOUCH_PANEL_NONE;
    float px = (x - panel.left) / panel.unit, py = (y - panel.top) / panel.unit;
    if (panel.confirming_exit) {
        if (rr95_touch_outside_exit(x, y)) return RR_TOUCH_PANEL_CLOSE;
        if (panel.exit_armed) return RR_TOUCH_PANEL_NONE;
        if (px >= EXIT_PAD && px <= CANCEL_RIGHT && py >= EXIT_TOP && py <= EXIT_BOTTOM)
            return RR_TOUCH_PANEL_CLOSE;
        if (on_exit_button(px, py)) {
            panel.finger = id;
            panel.exit_armed = true;
        }
        return RR_TOUCH_PANEL_NONE;
    }
    if (px < -12 || py < -12 || px > PANEL_WIDE + 12 || py > PANEL_TALL + 12) return RR_TOUCH_PANEL_CLOSE;
    if (py >= HEAD + ROWS * ROW) {
        for (int i = 0; i < 3; ++i) {
            if (px < feet[i].left - 5 || px > feet[i].right + 5) continue;
            if (i == 0) return RR_TOUCH_PANEL_MOVE;
            if (i == 2) return RR_TOUCH_PANEL_CLOSE;
            rr_touch_default_options(options);
            return RR_TOUCH_PANEL_CHANGED;
        }
        return RR_TOUCH_PANEL_NONE;
    }
    if (py < HEAD) return RR_TOUCH_PANEL_NONE;
    int row = (int)((py - HEAD) / ROW);
    if (row < 0 || row >= ROWS) return RR_TOUCH_PANEL_NONE;
    if (sliders[row].high) {
        if (px < SLIDER_LEFT - 24) return RR_TOUCH_PANEL_NONE;
        panel.dragging = true;
        panel.row = row;
        panel.finger = id;
        return slide(x, options);
    }
    switch (row) {
    case ROW_STEERING: {
        int kind = (int)((px - SEGMENTS_LEFT) * RR_TOUCH_STEER_KINDS / (PANEL_WIDE - PAD - SEGMENTS_LEFT));
        if (px < SEGMENTS_LEFT || kind >= RR_TOUCH_STEER_KINDS) return RR_TOUCH_PANEL_NONE;
        options->steering = (RRTouchSteering)kind;
        break;
    }
    case ROW_AUTO_GAS: options->auto_gas = !options->auto_gas; break;
    case ROW_VIBRATION: *vibration = !*vibration; break;
    default: options->left_handed = !options->left_handed; break;
    }
    return RR_TOUCH_PANEL_CHANGED;
}

RRTouchPanelAction rr95_touch_panel_move(int64_t id, float x, float y, RRTouchOptions *options)
{
    (void)y;
    return panel.dragging && id == panel.finger ? slide(x, options) : RR_TOUCH_PANEL_NONE;
}

RRTouchPanelAction rr95_touch_panel_up(int64_t id, float x, float y)
{
    if (id != panel.finger) return RR_TOUCH_PANEL_NONE;
    bool exit = panel.exit_armed && on_exit_button((x - panel.left) / panel.unit, (y - panel.top) / panel.unit);
    rr95_touch_panel_release();
    return exit ? RR_TOUCH_PANEL_EXIT : RR_TOUCH_PANEL_NONE;
}

void rr95_touch_overlay_shutdown(void)
{
    rr95_touch_overlay_hide();
    rr95_touch_panel_hide();
    free(atlas);
    atlas = NULL;
    atlas_height = 0;
    atlas_unit = 0;
    memset(pressed_at, 0, sizeof pressed_at);
}
