#include "touch_art.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* Icons live in a box from -100 to 100 each way, y down. Shapes are painted in order; CUT shapes
 * erase what is under them. */
typedef enum Shape {
    END,
    LINE,     /* x0, y0, x1, y1, half width at each end */
    CUT_LINE,
    ARC,      /* center, radius, from and to degrees (0 right, 90 down), half width */
    POLYGON,  /* corner count, first corner in points[], rounding */
    CUT_POLYGON
} Shape;

typedef struct Part {
    Shape shape;
    float v[6];
} Part;

typedef struct Corner {
    float x, y;
} Corner;

static const Corner points[] = {
    /* 0: boot, 12 corners */
    {-46, -84}, {10, -84}, {12, -10}, {26, 6}, {66, 18}, {80, 34}, {82, 52}, {-24, 52}, {-28, 40}, {-46, 52}, {-52, 52}, {-52, -10},
    /* 12: sole, 6 corners */
    {-54, 64}, {-26, 64}, {-22, 64}, {84, 64}, {82, 78}, {-54, 78},
    /* 18: flame, 14 corners */
    {4, -96}, {22, -62}, {50, -26}, {62, 14}, {56, 52}, {32, 82}, {0, 92}, {-32, 82}, {-56, 52}, {-60, 16}, {-44, -14}, {-32, 8}, {-18, -8}, {-10, -52},
    /* 32: flame's core, 8 corners */
    {4, 12}, {20, 36}, {24, 58}, {14, 74}, {0, 78}, {-14, 74}, {-22, 58}, {-14, 38},
    /* 40: speech bubble tail, 3 corners */
    {-40, 30}, {-4, 30}, {-52, 82},
    /* 43: play, 3 corners */
    {-36, -54}, {54, 0}, {-36, 54},
    /* 46: arrow head for the backhand, 3 corners */
    {-78, -4}, {-6, -4}, {-42, 50},
    /* 49: palm, 8 corners */
    {-56, -8}, {52, -8}, {60, 4}, {58, 40}, {40, 66}, {-26, 66}, {-50, 44}, {-60, 20},
    /* 57: left arrow, 3; right arrow, 3 */
    {34, -58}, {34, 58}, {-52, 0}, {-34, -58}, {52, 0}, {-34, 58},
    /* 63: up arrow, 3; down arrow, 3 */
    {-58, 34}, {0, -52}, {58, 34}, {58, -34}, {0, 52}, {-58, -34},
};

#define PARTS(name) static const Part name##_parts[]

PARTS(gas) = {{LINE, {-52, 8, 0, -42, 13, 13}}, {LINE, {0, -42, 52, 8, 13, 13}},
              {LINE, {-52, 60, 0, 10, 13, 13}}, {LINE, {0, 10, 52, 60, 13, 13}}, {END, {0}}};
PARTS(brake) = {{ARC, {0, 0, 46, 0, 360, 9}},      {ARC, {0, 0, 80, 138, 222, 9}}, {ARC, {0, 0, 80, -42, 42, 9}},
                {LINE, {0, -20, 0, 4, 8, 6}},      {LINE, {0, 22, 0, 22, 8, 8}},   {END, {0}}};
PARTS(swing) = {{LINE, {-42, -40, -42, 0, 17, 17}}, {LINE, {-9, -48, -9, 0, 17, 17}}, {LINE, {24, -44, 24, 0, 17, 17}},
                {LINE, {55, -32, 55, 6, 14, 14}},   {POLYGON, {8, 49, 6}},            {CUT_LINE, {-25.5f, -52, -25.5f, 4, 3, 3}},
                {CUT_LINE, {7.5f, -56, 7.5f, 4, 3, 3}}, {CUT_LINE, {40, -50, 40, 4, 3, 3}},
                {CUT_LINE, {-70, 10, 26, 10, 21, 19}},  {LINE, {-56, 10, 22, 10, 16, 14}}, {END, {0}}};
PARTS(kick) = {{POLYGON, {12, 0, 5}}, {POLYGON, {6, 12, 3}}, {CUT_LINE, {-56, -58, 14, -58, 4, 4}},
               {CUT_LINE, {22, 2, 8, 20, 3, 3}}, {CUT_LINE, {38, 8, 24, 27, 3, 3}}, {END, {0}}};
PARTS(backhand) = {{ARC, {10, -4, 52, 180, 400, 14}}, {POLYGON, {3, 46, 6}}, {END, {0}}};
PARTS(nitro) = {{POLYGON, {14, 18, 3}}, {CUT_POLYGON, {8, 32, 2}}, {END, {0}}};
PARTS(taunt) = {{LINE, {-46, -16, 46, -16, 46, 46}}, {POLYGON, {3, 40, 3}}, {CUT_LINE, {-26, -44, -26, -10, 8, 6}},
                {CUT_LINE, {-26, 8, -26, 8, 8, 8}}, {CUT_LINE, {2, -44, 2, -10, 8, 6}}, {CUT_LINE, {2, 8, 2, 8, 8, 8}},
                {CUT_LINE, {30, -44, 30, -10, 8, 6}}, {CUT_LINE, {30, 8, 30, 8, 8, 8}}, {END, {0}}};
PARTS(dismount) = {{LINE, {6, -72, 6, -72, 17, 17}}, {LINE, {2, -36, -6, 14, 14, 12}}, {LINE, {2, -34, 38, -10, 9, 8}},
                   {LINE, {0, -34, -34, -22, 9, 8}}, {LINE, {-34, -22, -42, 6, 8, 7}},  {LINE, {-6, 14, 24, 38, 11, 9}},
                   {LINE, {24, 38, 28, 80, 9, 9}},   {LINE, {-6, 14, -18, 50, 11, 9}},  {LINE, {-18, 50, -50, 72, 9, 9}}, {END, {0}}};
PARTS(pause) = {{LINE, {-26, -42, -26, 42, 14, 14}}, {LINE, {26, -42, 26, 42, 14, 14}}, {END, {0}}};
PARTS(back) = {{LINE, {-46, 0, 50, 0, 12, 12}}, {LINE, {-50, 0, -8, -42, 12, 12}}, {LINE, {-50, 0, -8, 42, 12, 12}}, {END, {0}}};
PARTS(options) = {{LINE, {-60, -44, 60, -44, 7, 7}}, {LINE, {-60, 0, 60, 0, 7, 7}}, {LINE, {-60, 44, 60, 44, 7, 7}},
                  {CUT_LINE, {24, -44, 24, -44, 24, 24}}, {CUT_LINE, {-28, 0, -28, 0, 24, 24}}, {CUT_LINE, {8, 44, 8, 44, 24, 24}},
                  {LINE, {24, -44, 24, -44, 17, 17}}, {LINE, {-28, 0, -28, 0, 17, 17}}, {LINE, {8, 44, 8, 44, 17, 17}}, {END, {0}}};
PARTS(play) = {{POLYGON, {3, 43, 9}}, {END, {0}}};
PARTS(quit) = {{LINE, {-44, -44, 44, 44, 13, 13}}, {LINE, {-44, 44, 44, -44, 13, 13}}, {END, {0}}};
PARTS(left) = {{POLYGON, {3, 57, 8}}, {END, {0}}};
PARTS(right) = {{POLYGON, {3, 60, 8}}, {END, {0}}};
PARTS(up) = {{POLYGON, {3, 63, 8}}, {END, {0}}};
PARTS(down) = {{POLYGON, {3, 66, 8}}, {END, {0}}};
PARTS(ok) = {{LINE, {-52, 4, -16, 40, 13, 13}}, {LINE, {-16, 40, 54, -32, 13, 13}}, {END, {0}}};
PARTS(exit) = {{LINE, {-56, -56, -6, -56, 10, 10}}, {LINE, {-56, -56, -56, 56, 10, 10}},
               {LINE, {-56, 56, -6, 56, 10, 10}},   {LINE, {-16, 0, 56, 0, 10, 10}},
               {LINE, {58, 0, 24, -32, 10, 10}},    {LINE, {58, 0, 24, 32, 10, 10}}, {END, {0}}};

static const Part *const icons[RR_TOUCH_ICONS] = {
    gas_parts,   brake_parts,    swing_parts, kick_parts, backhand_parts, nitro_parts, taunt_parts, dismount_parts,
    pause_parts, back_parts,     options_parts, play_parts, quit_parts,   left_parts,  right_parts, exit_parts,
    up_parts,    down_parts,     ok_parts};

static float line_distance(const float *v, float x, float y)
{
    float ex = v[2] - v[0], ey = v[3] - v[1], length = ex * ex + ey * ey, t = 0;
    if (length > 0) t = fminf(1, fmaxf(0, ((x - v[0]) * ex + (y - v[1]) * ey) / length));
    return hypotf(x - v[0] - t * ex, y - v[1] - t * ey) - (v[4] + t * (v[5] - v[4]));
}

static float arc_distance(const float *v, float x, float y)
{
    float dx = x - v[0], dy = y - v[1], radians = 3.14159265f / 180, middle = (v[3] + v[4]) / 2, half = (v[4] - v[3]) / 2;
    float turn = atan2f(dy, dx) / radians - middle;
    turn -= 360 * floorf((turn + 180) / 360);
    if (fabsf(turn) <= half) return fabsf(hypotf(dx, dy) - v[2]) - v[5];
    float end = (turn < 0 ? v[3] : v[4]) * radians;
    return hypotf(dx - v[2] * cosf(end), dy - v[2] * sinf(end)) - v[5];
}

static float polygon_distance(const float *v, float x, float y)
{
    int count = (int)v[0];
    const Corner *corner = points + (int)v[1];
    float nearest = 1e9f;
    int inside = 0;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        const float edge[6] = {corner[j].x, corner[j].y, corner[i].x, corner[i].y, 0, 0};
        nearest = fminf(nearest, line_distance(edge, x, y));
        if ((corner[i].y > y) != (corner[j].y > y) &&
            x < (corner[j].x - corner[i].x) * (y - corner[i].y) / (corner[j].y - corner[i].y) + corner[i].x)
            inside = !inside;
    }
    return (inside ? -nearest : nearest) - v[2];
}

static float coverage(float distance)
{
    return fminf(1, fmaxf(0, 0.5f - distance));
}

void rr_touch_draw_icon(RRTouchIcon icon, uint8_t *alpha, int size, int pitch)
{
    if ((int)icon < 0 || icon >= RR_TOUCH_ICONS || size <= 0) return;
    float scale = (float)size / 200;
    for (int row = 0; row < size; ++row) {
        for (int column = 0; column < size; ++column) {
            float x = ((float)column + 0.5f) / scale - 100, y = ((float)row + 0.5f) / scale - 100, shade = 0;
            for (const Part *part = icons[icon]; part->shape != END; ++part) {
                float distance = part->shape == LINE || part->shape == CUT_LINE ? line_distance(part->v, x, y)
                                 : part->shape == ARC                          ? arc_distance(part->v, x, y)
                                                                               : polygon_distance(part->v, x, y);
                float covered = coverage(distance * scale);
                if (part->shape == CUT_LINE || part->shape == CUT_POLYGON) shade = fminf(shade, 1 - covered);
                else shade = fmaxf(shade, covered);
            }
            alpha[(ptrdiff_t)row * pitch + column] = (uint8_t)lroundf(shade * 255);
        }
    }
}

void rr_touch_draw_pill(uint8_t *alpha, int width, int height, int pitch, float stroke)
{
    if (width <= 0 || height <= 0) return;
    float radius = (float)(width < height ? width : height) / 2;
    const float body[6] = {radius, radius, (float)width - radius, (float)height - radius, radius, radius};
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            float distance = line_distance(body, (float)column + 0.5f, (float)row + 0.5f) + 0.5f;
            float shade = coverage(distance);
            if (stroke > 0) shade -= coverage(distance + stroke);
            alpha[(ptrdiff_t)row * pitch + column] = (uint8_t)lroundf(fmaxf(0, shade) * 255);
        }
    }
}
