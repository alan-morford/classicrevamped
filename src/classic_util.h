// The parts of the Palm OS host (host.c, engine.c) that need neither SDL nor
// the engine, so the host tests can run them: see classic_util.c.
#ifndef CLASSIC_UTIL_H
#define CLASSIC_UTIL_H

#include <time.h>
#include <stddef.h>
#include <stdint.h>

#define PALM_W 320
#define PALM_H 320
#define PALM_FB_BYTES (PALM_W * PALM_H * 2)

// Where the engine's fixed webOS paths are on the TouchPad.
struct classic_dirs {
    const char *engine;   // holds palmos/rom0/ROM.bin: /usr/lib/palmos
    const char *data;     // databases and preferences: /var/lib/palmos
    const char *card;     // the "VirtualCard" volume:  /var/lib/palmos/slot0
    const char *run;      // pipes and scratch files:   /tmp
};

// Rewrite path as the engine names it. Returns path itself when it is not one
// of the engine's, out when it was rewritten, NULL when it does not fit.
const char *classic_path(const struct classic_dirs *d, const char *path, char *out, size_t cap);

enum classic_button {
    BTN_NONE = -1,
    BTN_HOME, BTN_MENU, BTN_FIND, BTN_KEYBOARD,
    BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_SELECT,
    BTN_HARD1, BTN_HARD2, BTN_HARD3, BTN_HARD4,
    BTN_COUNT
};

// Buttons held down together, a bit each.
#define BTN_BIT(b) (1u << (b))

struct classic_rect { int x, y, w, h; };

struct classic_layout {
    struct classic_rect screen;              // the Palm screen, always square
    struct classic_rect button[BTN_COUNT];   // what is drawn
    // what a thumb may touch: larger than what is drawn there
    struct classic_rect pad, actions;
};

// Place the Palm screen and its controls on a card. Upright they are below the
// screen, for a thumb at each side: the five-way pad on the left, buttons 1 to
// 4 on the right, the others between. On its side they are a column to the
// right of a larger screen. Returns 0, or -1 for a card too small to use (the
// layout is then untouched).
int classic_layout(int card_w, int card_h, struct classic_layout *l);

// What a finger does is settled by where it lands, until it lifts.
enum classic_zone { ZONE_NONE, ZONE_PEN, ZONE_PAD, ZONE_ACTIONS, ZONE_BUTTON };
enum classic_zone classic_zone_at(const struct classic_layout *l, int x, int y);

// The buttons (BTN_BITs) a finger of that zone holds at a point of the card.
// `was` is what it held before, and `landed` is set when it has just come
// down. On the pad it can hold two directions, and slide from one to another;
// the centre counts only for a finger that landed there.
unsigned classic_held(const struct classic_layout *l, enum classic_zone zone, int x, int y,
                      unsigned was, int landed);

// The TouchPad's picture stays as it is however it is held, so the card is
// drawn turned: by `turn` quarters clockwise. w and h are the picture's own.
void classic_turn_rect(int turn, int w, int h, const struct classic_rect *in,
                       struct classic_rect *out);
void classic_unturn_point(int turn, int w, int h, int *x, int *y);
void classic_turn_screen(int turn, const uint16_t *src, uint16_t *dst);

// The turn that puts the card upright, or -1 to stay as it is. sensor is what
// PDL's orientation sensor says. Its "normal" is the device's natural way up,
// which is not the same for all: `normal` is the turn for it, from
// classic_normal_turn() and the BUILDNAME in /etc/palm-build-info.
int classic_turn_for(int sensor, int normal);
int classic_normal_turn(const char *build);

// Where a Luna call the engine makes goes on webOS 3.x, or NULL for one to drop
// (or whose payload does not fit). Its alarms name the app to wake,
// "com.motionapps.app.classic": out is the payload with app_id for that.
const char *classic_luna(const char *uri, const char *payload, const char *app_id,
                         char *out, size_t cap);

// When the alarm in a timeout/set payload is due ("at", in UTC); 0 if it has
// none.
time_t classic_alarm(const char *payload);

// A point of the card on the Palm screen, clamped to it. Returns 1 when the
// point is on the screen itself, 0 when it was clamped.
int classic_pen(const struct classic_layout *l, int x, int y, int *px, int *py);

// The Linux key code the engine's key manager knows a button by, or 0 for
// the ones sent as a character (see classic_button_chr) or not sent at all.
int classic_button_key(enum classic_button b);

// The virtual character of a button without a key, or 0.
int classic_button_chr(enum classic_button b);

// The next character of UTF-8 text as Palm OS's Latin encoding (Windows
// code page 1252). Advances *s. Returns 0 at the end and -1 for a character
// Palm OS has none for, or a bad sequence.
int classic_next_chr(const char **s);

// A 16x16 one-bit picture of a button, top row first, leftmost pixel in bit
// 15. NULL for BTN_NONE and anything out of range.
const uint16_t *classic_icon(enum classic_button b);

// Scale the 320x320 RGB565 screen to side x side XRGB8888 pixels. Each Palm
// pixel keeps its own colour, and only output pixels that straddle two are
// mixed, so text stays sharp at sizes that are no multiple of 320. pitch is
// in pixels. side is 1..CLASSIC_MAX_SIDE; anything else does nothing.
#define CLASSIC_MAX_SIDE 4096
void classic_scale(const uint16_t *src, uint32_t *dst, int side, int pitch);

// The same, for output rows y0 to y1 - 1 alone (dst is still row 0), with
// tables made once for each side: what a frame that changed only a few rows
// of Palm OS's screen redraws.
void classic_scale_rows(const uint16_t *src, uint32_t *dst, int side, int pitch, int y0, int y1);

// The output rows that Palm rows r0 to r1 - 1 show in, at side: *y0 to *y1 - 1.
void classic_rows_out(int side, int r0, int r1, int *y0, int *y1);

#endif
