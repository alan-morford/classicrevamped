// Layout, fingers and turning: what the card does with two thumbs, whichever
// way up it is. Runs on the build machine: make test.
#include "../src/classic_util.h"

#include <stdio.h>
#include <string.h>

static int failed;
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); failed = 1; } } while (0)

static int overlap(const struct classic_rect *a, const struct classic_rect *b)
{
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

static void middle(const struct classic_rect *r, int *x, int *y)
{
    *x = r->x + r->w / 2;
    *y = r->y + r->h / 2;
}

static void layout(int w, int h, int side)
{
    struct classic_layout l;
    CHECK(classic_layout(w, h, &l) == 0);
    CHECK(l.screen.w == side && l.screen.h == side);
    for (int a = 0; a < BTN_COUNT; a++) {
        const struct classic_rect *r = &l.button[a];
        int x, y;
        if (a == BTN_HARD4 && w > h)
            continue;           // no room for it
        CHECK(r->w >= 40 && r->h >= 40);
        CHECK(r->x >= 0 && r->y >= 0 && r->x + r->w <= w && r->y + r->h <= h);
        CHECK(!overlap(r, &l.screen));
        for (int b = 0; b < a; b++)
            CHECK(!overlap(r, &l.button[b]));
        // a tap in the middle of what is drawn presses that, and only that
        middle(r, &x, &y);
        const enum classic_zone z = classic_zone_at(&l, x, y);
        CHECK(classic_held(&l, z, x, y, 0, 1) == BTN_BIT(a));
        CHECK(z == (a >= BTN_HARD1 ? ZONE_ACTIONS : a >= BTN_UP ? ZONE_PAD : ZONE_BUTTON));
    }
    CHECK(l.actions.x + l.actions.w == w && l.actions.y + l.actions.h == h);
    CHECK(!overlap(&l.pad, &l.screen) && !overlap(&l.actions, &l.screen));
    // the pad: corners hold two, the centre only for a finger that landed there
    const struct classic_rect *u = &l.button[BTN_UP], *r = &l.button[BTN_RIGHT];
    int cx, cy;
    middle(&l.button[BTN_SELECT], &cx, &cy);
    const unsigned ur = BTN_BIT(BTN_UP) | BTN_BIT(BTN_RIGHT);
    CHECK(classic_held(&l, ZONE_PAD, r->x + r->w / 2, u->y + u->h / 2, 0, 1) == ur);
    CHECK(classic_held(&l, ZONE_PAD, cx, cy, BTN_BIT(BTN_LEFT), 0) == 0);
    CHECK(classic_held(&l, ZONE_PAD, cx, cy, BTN_BIT(BTN_SELECT), 0) == BTN_BIT(BTN_SELECT));
    // a thumb that slid off the pad still steers
    CHECK(classic_held(&l, ZONE_PAD, w - 1, cy, BTN_BIT(BTN_RIGHT), 0) == BTN_BIT(BTN_RIGHT));
    CHECK(classic_held(&l, ZONE_BUTTON, 0, 0, BTN_BIT(BTN_HOME), 0) == BTN_BIT(BTN_HOME));
}

// On its side: 1.0.0's layout, to the pixel.
static void on_side(void)
{
    static const struct { int b; struct classic_rect r; } want[] = {
        { BTN_HOME,   { 768, 0, 85, 153 } },    { BTN_FIND,   { 853, 0, 85, 153 } },
        { BTN_MENU,   { 938, 0, 86, 153 } },    { BTN_UP,     { 853, 153, 85, 154 } },
        { BTN_LEFT,   { 768, 307, 85, 153 } },  { BTN_SELECT, { 853, 307, 85, 153 } },
        { BTN_RIGHT,  { 938, 307, 86, 153 } },  { BTN_DOWN,   { 853, 460, 85, 154 } },
        { BTN_KEYBOARD, { 938, 460, 86, 154 } }, { BTN_HARD1, { 768, 614, 85, 154 } },
        { BTN_HARD2,  { 853, 614, 85, 154 } },  { BTN_HARD3,  { 938, 614, 86, 154 } },
        { BTN_HARD4,  { 0, 0, 0, 0 } },
    };
    struct classic_layout l;
    classic_layout(1024, 768, &l);
    CHECK(l.screen.x == 0 && l.screen.y == 0);
    for (int i = 0; i < BTN_COUNT; i++)
        CHECK(memcmp(&l.button[want[i].b], &want[i].r, sizeof(want[i].r)) == 0);
}

static void turning(void)
{
    enum { W = 1024, H = 768 };
    static uint16_t a[PALM_W * PALM_H], b[PALM_W * PALM_H];
    for (int i = 0; i < PALM_W * PALM_H; i++)
        a[i] = (uint16_t)(i * 40503u >> 3);
    for (int t = 0; t < 4; t++) {
        // a drawn point is touched where it is seen
        const int w = t & 1 ? H : W, h = t & 1 ? W : H;
        for (int y = 0; y < h; y += 37)
            for (int x = 0; x < w; x += 41) {
                struct classic_rect r = { x, y, 1, 1 };
                classic_turn_rect(t, W, H, &r, &r);
                CHECK(r.x >= 0 && r.y >= 0 && r.x < W && r.y < H);
                int px = r.x, py = r.y;
                classic_unturn_point(t, W, H, &px, &py);
                CHECK(px == x && py == y);
            }
        // Palm OS's screen turns the way the card does
        classic_turn_screen(t, a, b);
        int wrong = 0;
        for (int y = 0; y < PALM_H; y++)
            for (int x = 0; x < PALM_W; x++) {
                struct classic_rect r = { x, y, 1, 1 };
                classic_turn_rect(t, PALM_W, PALM_H, &r, &r);
                wrong += b[r.y * PALM_W + r.x] != a[y * PALM_W + x];
            }
        CHECK(wrong == 0);
    }
    // a card's bottom is at the picture's right when that edge is held down
    struct classic_rect bottom = { 0, W - 1, H, 1 };
    classic_turn_rect(3, W, H, &bottom, &bottom);
    CHECK(bottom.x == W - 1 && bottom.w == 1 && bottom.h == H);

    // the sensor's 3 normal, 4 upside down, 5 left and 6 right side down, on
    // the two tablets; flat or unknown leaves the card as it is
    static const int want[2][7] = { { -1, -1, -1, 1, 3, 2, 0 }, { -1, -1, -1, 0, 2, 1, 3 } };
    const int topaz = classic_normal_turn("Nova-HP-Topaz"), opal = classic_normal_turn("Nova-HP-Opal");
    for (int o = 0; o < 7; o++) {
        CHECK(classic_turn_for(o, topaz) == want[0][o]);
        CHECK(classic_turn_for(o, opal) == want[1][o]);
    }
}

int main(void)
{
    // Palm OS's own, for 2026-12-26 18:30:05 UTC
    if (classic_alarm("{\"wakeup\" : true, \"key\" : \"x.alm.1\", \"at\" : \"12/26/2026 18:30:05\"}") != 1798309805 ||
        classic_alarm("{\"key\" : \"x\"}") != 0) {
        puts("classic_alarm");
        return 1;
    }
    layout(1024, 768, 768);
    layout(768, 1024, 768);
    on_side();
    turning();
    puts(failed ? "FAIL" : "ok");
    return failed;
}
