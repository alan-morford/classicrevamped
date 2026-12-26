// Palm OS itself, in a process of its own: see engine.c.
#ifndef CLASSIC_ENGINE_H
#define CLASSIC_ENGINE_H

#include "classic_util.h"

// The phone's program for a call on the Luna bus (the tests put a stand-in).
#ifndef CLASSIC_LUNA_SEND
#define CLASSIC_LUNA_SEND "/usr/bin/luna-send"
#endif

// The launcher's key with this for its key code means: leave the application,
// so that it saves. In the launcher, where the key would go on to the next
// category, it does nothing.
#define CLASSIC_LEAVE 0x4c56

// What the two processes share: the screen, and a word from the engine.
struct classic_shared {
    uint16_t fb[PALM_W * PALM_H];
    volatile int in_launcher;   // the launcher is the application in front
    volatile time_t alarm;      // when Palm OS's next alarm is due, or 0
    volatile int paused;        // the host is about to stop the engine
};

// To the engine's main thread, after a change of `paused`. Harmless when it is
// not handled yet.
#define CLASSIC_PAUSE_SIGNAL SIGURG

// Run Palm OS in the calling process, with its screen in `shared`. Returns only when it could not be started.
int classic_engine_run(const struct classic_dirs *dirs, struct classic_shared *shared, const char *app_id);

#endif
