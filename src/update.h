// The offer of a newer Classic: see update.c.
#ifndef CLASSIC_UPDATE_H
#define CLASSIC_UPDATE_H

#include <SDL.h>

// Look for a newer release, once, a little after the start. data is Palm OS's
// storage folder, as the owner sees it over USB: a file no-update-check there
// turns this off, and update-test.json there stands in for GitHub's reply.
void update_start(const char *data);

// All the rest is for the main thread.
int update_waiting(void);       // there is an offer that was not shown yet
void update_show(void);
int update_visible(void);
void update_hide(void);

// Draw the offer over the finished card, turned as the card is; or, unless
// `all`, only the notes, after they were scrolled. dirty: what was drawn.
void update_draw(SDL_Surface *s, int turn, int swap_rb, int all, SDL_Rect *dirty);

// A finger, on the card as it is held. The buttons work as it lifts, and a
// drag scrolls the notes.
enum update_result { UPDATE_NOTHING, UPDATE_SCROLLED, UPDATE_LATER, UPDATE_INSTALL };
enum update_result update_touch(Uint8 type, int which, int x, int y);

// Have Preware install it. started() is called, from any thread, once Preware
// was opened; never when it could not be.
void update_install(void (*started)(void));

#endif
