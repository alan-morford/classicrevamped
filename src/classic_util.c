// Paths, layout, keys, text and scaling for the Palm OS host. No SDL, no
// engine: tests/test_classic_util.c runs all of it on the build host.

#define _GNU_SOURCE
#include "classic_util.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- paths

// Is path prefix itself or something below it? Returns what follows prefix.
static const char *below(const char *path, const char *prefix)
{
    const size_t n = strlen(prefix);
    if (strncmp(path, prefix, n) != 0 || (path[n] != '\0' && path[n] != '/'))
        return NULL;
    return path + n;
}

const char *classic_path(const struct classic_dirs *d, const char *path, char *out, size_t cap)
{
    // the first match wins, so the deeper ones come first. On webOS
    // /var/lib/palmos/tmp was /tmp bound into place.
    const struct { const char *from, *to; } map[] = {
        { "/var/lib/palmos/slot0", d->card },
        { "/var/lib/palmos/tmp",   d->run },
        { "/var/lib/palmos",       d->data },
        { "/usr/lib/palmos",       d->engine },
        { "/tmp",                  d->run },
    };
    if (!path)
        return NULL;
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        const char *rest = below(path, map[i].from);
        if (!rest)
            continue;
        const int n = snprintf(out, cap, "%s%s", map[i].to, rest);
        return n >= 0 && (size_t)n < cap ? out : NULL;
    }
    return path;
}

// ---------------------------------------------------------------- Luna calls

time_t classic_alarm(const char *payload)
{
    struct tm t;
    memset(&t, 0, sizeof(t));
    const char *at = strstr(payload, "\"at\"");
    if (!at || sscanf(at + 4, " : \"%d/%d/%d %d:%d:%d", &t.tm_mon, &t.tm_mday, &t.tm_year, &t.tm_hour,
                      &t.tm_min, &t.tm_sec) != 6)
        return 0;
    t.tm_mon--;
    t.tm_year -= 1900;
    const time_t due = timegm(&t);
    return due > 0 ? due : 0;
}

const char *classic_luna(const char *uri, const char *payload, const char *app_id,
                         char *out, size_t cap)
{
    // Not the power activities: they kept a Pre awake for three minutes at a
    // time whenever Palm OS was used, and ten at each start.
    // webOS 3.x still has the services Classic used on the Pre: they go
    // through as they are.
    static const struct { const char *from, *to; } passed[] = {
        { "palm://com.palm.power/timeout/set",   "palm://com.palm.power/timeout/set" },
        { "palm://com.palm.power/timeout/clear", "palm://com.palm.power/timeout/clear" },
        { "palm://com.palm.audio/systemsounds/playFeedback",
          "palm://com.palm.audio/systemsounds/playFeedback" },
    };
    static const char old_id[] = "com.motionapps.app.classic";
    size_t i = 0;
    while (i < sizeof(passed) / sizeof(passed[0]) && strcmp(uri, passed[i].from) != 0)
        i++;
    if (i == sizeof(passed) / sizeof(passed[0]) || !payload || cap == 0)
        return NULL;
    size_t used = 0;
    const size_t id_len = strlen(app_id);
    while (*payload) {
        const int hit = strncmp(payload, old_id, sizeof(old_id) - 1) == 0;
        const char *add = hit ? app_id : payload;
        const size_t n = hit ? id_len : 1;
        if (n >= cap - used)
            return NULL;
        memcpy(out + used, add, n);
        used += n;
        payload += hit ? sizeof(old_id) - 1 : 1;
    }
    out[used] = '\0';
    return passed[i].to;
}

// ---------------------------------------------------------------- layout

#define MIN_CARD 160
#define MAX_CARD 16384

static struct classic_rect centred(const struct classic_rect *in, int w, int h)
{
    return (struct classic_rect){ in->x + (in->w - w) / 2, in->y + (in->h - h) / 2, w, h };
}

// A cell of a grid, from its edges, so rounding leaves no gaps between cells.
static struct classic_rect cell(const struct classic_rect *g, int cols, int rows, int c, int r)
{
    const int x0 = g->x + g->w * c / cols, x1 = g->x + g->w * (c + 1) / cols;
    const int y0 = g->y + g->h * r / rows, y1 = g->y + g->h * (r + 1) / rows;
    return (struct classic_rect){ x0, y0, x1 - x0, y1 - y0 };
}

// On its side: the screen as large as it can be, and the controls in a column
// to its right. There is no room for button 4.
#define SIDE_COLS 3
#define SIDE_ROWS 5
static const signed char beside_screen[SIDE_ROWS][SIDE_COLS] = {
    { BTN_HOME,  BTN_FIND,     BTN_MENU  },
    { BTN_NONE,  BTN_UP,       BTN_NONE  },
    { BTN_LEFT,  BTN_SELECT,   BTN_RIGHT },
    { BTN_NONE,  BTN_DOWN,     BTN_KEYBOARD },
    { BTN_HARD1, BTN_HARD2,    BTN_HARD3 },
};

static void beside(int w, int h, struct classic_layout *l)
{
    const int side = h < w * 3 / 4 ? h : w * 3 / 4;
    const int room = w - side;
    const int bar = room < h * 3 / 5 ? room : h * 3 / 5;
    const int left = (room - bar) / 2;
    const struct classic_rect g = { left + side, 0, bar, h };
    l->screen = (struct classic_rect){ left, (h - side) / 2, side, side };
    for (int r = 0; r < SIDE_ROWS; r++)
        for (int c = 0; c < SIDE_COLS; c++)
            if (beside_screen[r][c] >= 0)
                l->button[(int)beside_screen[r][c]] = cell(&g, SIDE_COLS, SIDE_ROWS, c, r);
    const int y1 = l->button[BTN_UP].y, y2 = l->button[BTN_HARD1].y;
    l->pad = (struct classic_rect){ g.x, y1, bar, y2 - y1 };
    l->actions = (struct classic_rect){ g.x, y2, bar, h - y2 };
}

int classic_layout(int w, int h, struct classic_layout *l)
{
    if (!l || w < MIN_CARD || h < MIN_CARD || w > MAX_CARD || h > MAX_CARD)
        return -1;
    memset(l, 0, sizeof(*l));
    if (w > h) {
        beside(w, h, l);
        return 0;
    }
    // Upright, for two thumbs: a bar below the screen, with the pad in its
    // left corner, buttons 1 to 4 in its right one and the others between.
    const int third = w / 3;
    const int side = w < h - third ? w : h - third;
    const int top = h - third;
    l->screen = (struct classic_rect){ (w - side) / 2, (top - side) / 2, side, side };
    l->pad = (struct classic_rect){ 0, top, third, third };
    l->actions = (struct classic_rect){ w - third, top, third, third };
    const struct classic_rect mid = { (w - third) / 2, top, third, third };
    const struct classic_rect act = centred(&l->actions, third - third / 12, third - third / 12);
    l->button[BTN_UP] = cell(&l->pad, 3, 3, 1, 0);
    l->button[BTN_LEFT] = cell(&l->pad, 3, 3, 0, 1);
    l->button[BTN_SELECT] = cell(&l->pad, 3, 3, 1, 1);
    l->button[BTN_RIGHT] = cell(&l->pad, 3, 3, 2, 1);
    l->button[BTN_DOWN] = cell(&l->pad, 3, 3, 1, 2);
    for (int i = 0; i < 4; i++)
        l->button[BTN_HARD1 + i] = cell(&act, 2, 2, i % 2, i / 2);
    // clear of the thumbs: Home by mistake would leave the game
    const struct classic_rect in = centred(&mid, mid.w * 3 / 4, mid.h * 3 / 4);
    static const signed char others[] = { BTN_HOME, BTN_MENU, BTN_FIND, BTN_KEYBOARD };
    for (int i = 0; i < 4; i++)
        l->button[(int)others[i]] = cell(&in, 2, 2, i % 2, i / 2);
    return 0;
}

static int inside(const struct classic_rect *r, int x, int y)
{
    return x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h;
}

enum classic_zone classic_zone_at(const struct classic_layout *l, int x, int y)
{
    if (inside(&l->screen, x, y))
        return ZONE_PEN;
    // before the pad: on its side the keyboard's button is in the pad's corner
    for (int b = BTN_HOME; b <= BTN_KEYBOARD; b++)
        if (inside(&l->button[b], x, y))
            return ZONE_BUTTON;
    if (inside(&l->pad, x, y))
        return ZONE_PAD;
    if (inside(&l->actions, x, y))
        return ZONE_ACTIONS;
    return ZONE_NONE;
}

unsigned classic_held(const struct classic_layout *l, enum classic_zone zone, int x, int y,
                      unsigned was, int landed)
{
    if (zone == ZONE_PAD) {
        const struct classic_rect *c = &l->button[BTN_SELECT];
        const int dx = x - (c->x + c->w / 2), dy = y - (c->y + c->h / 2);
        // in keys, not pixels: on its side they are taller than they are wide
        const float ax = (float)abs(dx) / c->w, ay = (float)abs(dy) / c->h;
        if (ax * ax + ay * ay < 0.25f)
            return landed ? BTN_BIT(BTN_SELECT) : was & BTN_BIT(BTN_SELECT);
        // a direction counts until the other is twice as far: straight ones
        // are the wider, so a thumb a little off its mark presses one alone
        unsigned held = 0;
        if (ax * 2 > ay)
            held |= BTN_BIT(dx < 0 ? BTN_LEFT : BTN_RIGHT);
        if (ay * 2 > ax)
            held |= BTN_BIT(dy < 0 ? BTN_UP : BTN_DOWN);
        return held;
    }
    if (zone == ZONE_ACTIONS) {
        int best = BTN_HARD1, least = INT_MAX;      // the nearest one shown
        for (int b = BTN_HARD1; b <= BTN_HARD4; b++) {
            const struct classic_rect *r = &l->button[b];
            const int far = abs(x - (r->x + r->w / 2)) + abs(y - (r->y + r->h / 2));
            if (r->w > 0 && far < least) {
                least = far;
                best = b;
            }
        }
        return BTN_BIT(best);
    }
    if (zone == ZONE_BUTTON) {
        if (!landed)
            return was;
        for (int b = 0; b < BTN_COUNT; b++)
            if (inside(&l->button[b], x, y))
                return BTN_BIT(b);
    }
    return 0;
}

// ---------------------------------------------------------------- turning

void classic_turn_rect(int turn, int w, int h, const struct classic_rect *in,
                       struct classic_rect *out)
{
    const struct classic_rect r = *in;
    switch (turn & 3) {
    case 0: *out = r; break;
    case 1: *out = (struct classic_rect){ w - r.y - r.h, r.x, r.h, r.w }; break;
    case 2: *out = (struct classic_rect){ w - r.x - r.w, h - r.y - r.h, r.w, r.h }; break;
    case 3: *out = (struct classic_rect){ r.y, h - r.x - r.w, r.h, r.w }; break;
    }
}

void classic_unturn_point(int turn, int w, int h, int *x, int *y)
{
    const int px = *x, py = *y;
    switch (turn & 3) {
    case 0: break;
    case 1: *x = py;         *y = w - 1 - px; break;
    case 2: *x = w - 1 - px; *y = h - 1 - py; break;
    case 3: *x = h - 1 - py; *y = px;         break;
    }
}

void classic_turn_screen(int turn, const uint16_t *src, uint16_t *dst)
{
    // where the first pixel goes, and the steps to the next one and next row
    int at = 0, right = 1, down = PALM_W;
    switch (turn & 3) {
    case 0: memcpy(dst, src, PALM_FB_BYTES); return;
    case 1: at = PALM_W - 1;                right = PALM_W;  down = -1;      break;
    case 2: at = PALM_W * PALM_H - 1;       right = -1;      down = -PALM_W; break;
    case 3: at = PALM_W * (PALM_H - 1);     right = -PALM_W; down = 1;       break;
    }
    for (int y = 0; y < PALM_H; y++, at += down)
        for (int x = 0, to = at; x < PALM_W; x++, to += right)
            dst[to] = *src++;
}

int classic_normal_turn(const char *build)
{
    // Both tablets' pictures are landscape. The TouchPad's (Topaz) natural way
    // up is portrait, a quarter off its picture; the TouchPad Go's (Opal) is
    // landscape. As vitayt found, on both.
    return strstr(build, "Topaz") ? 1 : 0;
}

int classic_turn_for(int sensor, int normal)
{
    switch (sensor) {                       // PDL_SENSOR_ORIENTATION_...
    case 3:  return normal & 3;             // NORMAL
    case 5:  return (normal + 1) & 3;       // LEFT_SIDE_DOWN
    case 4:  return (normal + 2) & 3;       // UP_SIDE_DOWN
    case 6:  return (normal + 3) & 3;       // RIGHT_SIDE_DOWN
    default: return -1;                     // lying flat, or not known
    }
}

static int to_palm(int v, int origin, int size, int palm)
{
    // the Palm pixel the card pixel lies in
    const long p = v < origin ? 0 : (long)(v - origin) * palm / size;
    return p >= palm ? palm - 1 : (int)p;
}

int classic_pen(const struct classic_layout *l, int x, int y, int *px, int *py)
{
    const struct classic_rect *s = &l->screen;
    if (s->w <= 0 || s->h <= 0) {
        *px = *py = 0;
        return 0;
    }
    *px = to_palm(x, s->x, s->w, PALM_W);
    *py = to_palm(y, s->y, s->h, PALM_H);
    return inside(s, x, y);
}

// ---------------------------------------------------------------- keys

int classic_button_key(enum classic_button b)
{
    // linux/input-event-codes.h numbers, as PalmClassic's own table sent them
    switch (b) {
    case BTN_UP:     return 103;   // KEY_UP
    case BTN_DOWN:   return 108;   // KEY_DOWN
    case BTN_LEFT:   return 105;   // KEY_LEFT
    case BTN_RIGHT:  return 106;   // KEY_RIGHT
    case BTN_SELECT: return 96;    // KEY_KPENTER
    case BTN_HARD1:  return 59;    // KEY_F1
    case BTN_HARD2:  return 60;
    case BTN_HARD3:  return 61;
    case BTN_HARD4:  return 62;
    default:         return 0;
    }
}

int classic_button_chr(enum classic_button b)
{
    switch (b) {
    case BTN_HOME: return 0x108;   // vchrLaunch
    case BTN_MENU: return 0x105;   // vchrMenu
    case BTN_FIND: return 0x10a;   // vchrFind
    default:       return 0;
    }
}

// Windows code page 1252, 0x80 to 0x9f; 0 where it has nothing.
static const uint16_t cp1252[32] = {
    0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
    0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017d, 0,
    0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
    0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178,
};

int classic_next_chr(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    if (!*p)
        return 0;
    uint32_t u;
    int more;
    if (*p < 0x80) {
        u = *p;
        more = 0;
    } else if (*p >= 0xc2 && *p < 0xe0) {
        u = *p & 0x1fu;
        more = 1;
    } else if (*p >= 0xe0 && *p < 0xf0) {
        u = *p & 0x0fu;
        more = 2;
    } else if (*p >= 0xf0 && *p < 0xf5) {
        u = *p & 0x07u;
        more = 3;
    } else {
        *s += 1;
        return -1;
    }
    p++;
    for (; more > 0; more--, p++) {
        if ((*p & 0xc0) != 0x80) {      // cut short, perhaps by the NUL
            *s = (const char *)p;
            return -1;
        }
        u = (u << 6) | (*p & 0x3fu);
    }
    *s = (const char *)p;
    if (u < 0x80 || (u >= 0xa0 && u <= 0xff))
        return (int)u;
    for (int i = 0; i < 32; i++)
        if (cp1252[i] && cp1252[i] == u)
            return 0x80 + i;
    return -1;
}

// ---------------------------------------------------------------- pictures

static const uint16_t icons[BTN_COUNT][16] = {
    [BTN_HOME] = { 0x0000, 0x0180, 0x03c0, 0x07e0, 0x0ff0, 0x1ff8, 0x3ffc, 0x7ffe,
                   0x1ff8, 0x1ff8, 0x1e78, 0x1e78, 0x1e78, 0x1e78, 0x0000, 0x0000 },
    [BTN_MENU] = { 0x0000, 0x0000, 0x0000, 0x3ffc, 0x3ffc, 0x0000, 0x0000, 0x3ffc,
                   0x3ffc, 0x0000, 0x0000, 0x3ffc, 0x3ffc, 0x0000, 0x0000, 0x0000 },
    [BTN_FIND] = { 0x0000, 0x0f80, 0x1fc0, 0x3060, 0x3060, 0x3060, 0x3060, 0x3060,
                   0x1fc0, 0x0fe0, 0x0070, 0x0038, 0x001c, 0x000c, 0x0000, 0x0000 },
    [BTN_KEYBOARD] = { 0x0000, 0x0000, 0x0000, 0x7ffe, 0x4002, 0x56aa, 0x4002, 0x56aa,
                       0x4002, 0x4ff2, 0x4002, 0x7ffe, 0x0000, 0x0000, 0x0000, 0x0000 },
    [BTN_UP] = { 0x0000, 0x0000, 0x0000, 0x0000, 0x0180, 0x03c0, 0x07e0, 0x0ff0,
                 0x1ff8, 0x3ffc, 0x7ffe, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
    [BTN_DOWN] = { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x7ffe, 0x3ffc, 0x1ff8,
                   0x0ff0, 0x07e0, 0x03c0, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000 },
    [BTN_LEFT] = { 0x0000, 0x0020, 0x0060, 0x00e0, 0x01e0, 0x03e0, 0x07e0, 0x0fe0,
                   0x0fe0, 0x07e0, 0x03e0, 0x01e0, 0x00e0, 0x0060, 0x0020, 0x0000 },
    [BTN_RIGHT] = { 0x0000, 0x0400, 0x0600, 0x0700, 0x0780, 0x07c0, 0x07e0, 0x07f0,
                    0x07f0, 0x07e0, 0x07c0, 0x0780, 0x0700, 0x0600, 0x0400, 0x0000 },
    [BTN_SELECT] = { 0x0000, 0x0000, 0x07e0, 0x0ff0, 0x1ff8, 0x3ffc, 0x3ffc, 0x3ffc,
                     0x3ffc, 0x3ffc, 0x3ffc, 0x1ff8, 0x0ff0, 0x07e0, 0x0000, 0x0000 },
    // numbers: what each starts is set in Palm OS's own Prefs, Buttons
    [BTN_HARD1] = { 0x0000, 0x0000, 0x0180, 0x0380, 0x0780, 0x0f80, 0x0180, 0x0180,
                      0x0180, 0x0180, 0x0180, 0x0180, 0x0ff0, 0x0ff0, 0x0000, 0x0000 },
    [BTN_HARD2] = { 0x0000, 0x0000, 0x07e0, 0x0ff0, 0x1c38, 0x1838, 0x0038, 0x0070,
                      0x00e0, 0x01c0, 0x0380, 0x0700, 0x1ff8, 0x1ff8, 0x0000, 0x0000 },
    [BTN_HARD3] = { 0x0000, 0x0000, 0x0fe0, 0x1ff0, 0x1838, 0x0018, 0x0038, 0x03f0,
                      0x03f0, 0x0038, 0x0018, 0x1838, 0x1ff0, 0x0fe0, 0x0000, 0x0000 },
    [BTN_HARD4] = { 0x0000, 0x0000, 0x0070, 0x00f0, 0x01f0, 0x03b0, 0x0730, 0x0e30,
                      0x1c30, 0x1ff8, 0x1ff8, 0x0030, 0x0030, 0x0030, 0x0000, 0x0000 },
};

const uint16_t *classic_icon(enum classic_button b)
{
    return (int)b >= 0 && b < BTN_COUNT ? icons[b] : NULL;
}

static uint32_t rgb(uint16_t p)
{
    const uint32_t r = p >> 11, g = (p >> 5) & 63, b = p & 31;
    return 0xff000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

// a and b mixed, f/256 of b
static uint32_t mix(uint32_t a, uint32_t b, uint32_t f)
{
    const uint32_t rb = ((a & 0xff00ffu) * (256 - f) + (b & 0xff00ffu) * f) >> 8;
    const uint32_t g = ((a & 0x00ff00u) * (256 - f) + (b & 0x00ff00u) * f) >> 8;
    return 0xff000000u | (rb & 0xff00ffu) | (g & 0x00ff00u);
}

// Output pixel i of side covers [i, i+1) * 320 / side of the source. While
// side >= 320 that touches at most two source pixels: from, and from + 1 for
// the part (of 256) of it past their edge. Below 320 the nearest is taken.
static void span(int i, int side, int *from, uint32_t *part)
{
    const int at = i * PALM_W, end = at + PALM_W;      // in 1/side of a pixel
    *from = at / side;
    *part = 0;
    const int edge = (*from + 1) * side;
    if (side >= PALM_W && end > edge && *from + 1 < PALM_W)
        *part = (uint32_t)((end - edge) * 256 / PALM_W);
}

void classic_scale(const uint16_t *src, uint32_t *dst, int side, int pitch)
{
    if (side < 1 || side > CLASSIC_MAX_SIDE || pitch < side)
        return;
    for (int y = 0; y < side; y++) {
        int sy;
        uint32_t fy;
        span(y, side, &sy, &fy);
        uint32_t *out = dst + (size_t)y * (size_t)pitch;
        // a row inside one Palm row is the one above it again
        if (y > 0 && fy == 0) {
            int py;
            uint32_t pf;
            span(y - 1, side, &py, &pf);
            if (py == sy && pf == 0) {
                memcpy(out, out - pitch, (size_t)side * sizeof(*out));
                continue;
            }
        }
        const uint16_t *r0 = src + sy * PALM_W, *r1 = fy ? r0 + PALM_W : r0;
        for (int x = 0; x < side; x++) {
            int sx;
            uint32_t fx;
            span(x, side, &sx, &fx);
            uint32_t c = rgb(r0[sx]);
            if (fx)
                c = mix(c, rgb(r0[sx + 1]), fx);
            if (fy) {
                uint32_t d = rgb(r1[sx]);
                if (fx)
                    d = mix(d, rgb(r1[sx + 1]), fx);
                c = mix(c, d, fy);
            }
            out[x] = c;
        }
    }
}

// ---------------------------------------------------------------- fast path


static struct {
    int side;
    int *from;          // the source pixel of each output column
    uint8_t *part;      // and how much of the next one, of 256
} cols;

static int make_cols(int side)
{
    if (cols.side == side)
        return 0;
    free(cols.from);
    free(cols.part);
    cols.from = malloc((size_t)side * sizeof(*cols.from));
    cols.part = malloc((size_t)side);
    cols.side = 0;
    if (!cols.from || !cols.part)
        return -1;
    for (int x = 0; x < side; x++) {
        uint32_t f;
        span(x, side, &cols.from[x], &f);
        cols.part[x] = (uint8_t)(f > 255 ? 255 : f);
    }
    cols.side = side;
    return 0;
}

static void row_rgb(const uint16_t *src, uint32_t *out)
{
    for (int x = 0; x < PALM_W; x++)
        out[x] = rgb(src[x]);
}

static void row_scale(const uint32_t *in, uint32_t *out, int side)
{
    for (int x = 0; x < side; x++) {
        const int sx = cols.from[x];
        const uint32_t f = cols.part[x];
        out[x] = f ? mix(in[sx], in[sx + 1], f) : in[sx];
    }
}

void classic_rows_out(int side, int r0, int r1, int *y0, int *y1)
{
    // a row mixes with the one above it, so the change reaches one row up
    int a = (r0 > 0 ? r0 - 1 : 0) * side / PALM_H;
    int b = ((r1 + 1) * side + PALM_H - 1) / PALM_H;
    *y0 = a < 0 ? 0 : a;
    *y1 = b > side ? side : b;
}

void classic_scale_rows(const uint16_t *src, uint32_t *dst, int side, int pitch, int y0, int y1)
{
    static uint32_t line[2][PALM_W];
    static uint32_t *wide[2];
    static int wide_side;
    if (side < PALM_W || side > CLASSIC_MAX_SIDE || pitch < side || make_cols(side) != 0) {
        classic_scale(src, dst, side, pitch);
        return;
    }
    if (wide_side != side) {
        free(wide[0]);
        free(wide[1]);
        wide[0] = malloc((size_t)side * sizeof(uint32_t));
        wide[1] = malloc((size_t)side * sizeof(uint32_t));
        wide_side = wide[0] && wide[1] ? side : 0;
        if (!wide_side) {
            classic_scale(src, dst, side, pitch);
            return;
        }
    }
    if (y0 < 0)
        y0 = 0;
    if (y1 > side)
        y1 = side;
    int have[2] = { -1, -1 };   // the Palm rows in wide[0] and wide[1]
    for (int y = y0; y < y1; y++) {
        int sy;
        uint32_t fy;
        span(y, side, &sy, &fy);
        uint32_t *out = dst + (size_t)y * (size_t)pitch;
        for (int k = 0; k < (fy ? 2 : 1); k++) {
            const int want = sy + k;
            if (have[0] == want || have[1] == want)
                continue;
            // keep the row the next output row still needs
            const int slot = have[0] == sy ? 1 : 0;
            row_rgb(src + want * PALM_W, line[slot]);
            row_scale(line[slot], wide[slot], side);
            have[slot] = want;
        }
        const uint32_t *a = wide[have[0] == sy ? 0 : 1];
        if (!fy) {
            memcpy(out, a, (size_t)side * sizeof(*out));
            continue;
        }
        const uint32_t *b = wide[have[0] == sy + 1 ? 0 : 1];
        for (int x = 0; x < side; x++)
            out[x] = a[x] == b[x] ? a[x] : mix(a[x], b[x], fy);
    }
}
