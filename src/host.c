// Classic for the HP TouchPad: the card Palm OS runs in, a webOS 3.x PDK app.
//
// Ported from pdk-luneos's src/classic/host.c (SDL2 on a Wayland card) to the
// TouchPad's own SDL 1.2 and PDL. The engine is a child process (engine.c), so
// that its signal handlers and its crashes are its own. Between the two:
//
//   frame buffer   320x320 RGB565, shared memory made before the fork
//   mafb           the engine writes a byte for each change to the screen
//   macert         names of the applications it launches; read and dropped
//   mactrl         four 16-bit numbers: pen down, move and up, or a character
//   makbd          Linux input events, for keys that are held down
//
// The pipes keep the names they had on webOS 1.x/2.x, in the folder that is
// the engine's /tmp.

#define _GNU_SOURCE
#include "classic_util.h"
#include "engine.h"

#include <SDL.h>
#include <PDL.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define DEFAULT_APP_ID "org.webosports.app.classicrevamped"

enum { PIPE_SCREEN, PIPE_CERT, PIPE_CTRL, PIPE_KEYS, PIPE_COUNT };
static const char *const pipe_name[PIPE_COUNT] = { "mafb", "macert", "mactrl", "makbd" };

// what mactrl's first number means
enum { CTRL_CHR = 1, CTRL_PEN_DOWN = 2, CTRL_PEN_UP = 3, CTRL_PEN_MOVE = 4 };
#define CMD_KEY 8               // commandKeyMask: the character is a command

#define FRAME_MS  16            // at most one frame in this time
#define SETTLE_MS 40            // and one this long after the last change
#define REPEAT_MS 100           // a button held down

// SDL_USEREVENT codes
enum { EV_FRAME = 1, EV_REPEAT = 2 };

static int quit_pipe[2] = { -1, -1 };   // SIGTERM, to the watcher thread

static struct {
    char engine[PATH_MAX], data[PATH_MAX], card[PATH_MAX], run[PATH_MAX];
    struct classic_dirs dirs;
    int pipe[PIPE_COUNT];
    uint16_t *fb;
    pid_t child;
    atomic_int frame_pending;
    atomic_int stop;
    SDL_Surface *surface;
    int swap_rb;                // the surface is ABGR, not ARGB
    struct classic_layout layout;
    int touched;                // Palm OS had input since save()
    int pen_down;
    int keyboard;               // the on-screen keyboard is up
    int full;                   // the next frame draws the whole card
    enum classic_button pressed;
    SDL_TimerID repeat;
} host;

// ---------------------------------------------------------------- folders

static int make_dirs(const char *path)
{
    char p[PATH_MAX];
    if (snprintf(p, sizeof(p), "%s", path) >= (int)sizeof(p))
        return -1;
    for (char *s = p + 1;; s++) {
        if (*s && *s != '/')
            continue;
        const char was = *s;
        *s = '\0';
        if (mkdir(p, 0755) != 0 && errno != EEXIST) {
            fprintf(stderr, "classic: %s: %s\n", p, strerror(errno));
            return -1;
        }
        if (!was)
            return 0;
        *s = was;
    }
}

static int sub_dir(const char *dir, const char *name)
{
    char p[PATH_MAX];
    if (snprintf(p, sizeof(p), "%s/%s", dir, name) >= (int)sizeof(p))
        return -1;
    return make_dirs(p);
}

static int set_dir(char *out, const char *env, const char *fallback)
{
    const char *v = env ? getenv(env) : NULL;
    return snprintf(out, PATH_MAX, "%s", v && *v ? v : fallback) < PATH_MAX ? 0 : -1;
}

// The app's own folder, which holds engine/: the executable's.
static int app_dir(char *out)
{
    const ssize_t n = readlink("/proc/self/exe", out, PATH_MAX - 1);
    if (n <= 0)
        return -1;
    out[n] = '\0';
    char *slash = strrchr(out, '/');
    if (!slash)
        return -1;
    *slash = '\0';
    return 0;
}

static int set_up_folders(void)
{
    char app[PATH_MAX];
    if (app_dir(app) != 0 ||
        snprintf(host.engine, PATH_MAX, "%s/engine/palmos", app) >= PATH_MAX ||
        set_dir(host.run, "PALM_CLASSIC_RUN", "/tmp/palmclassic") != 0 ||
        set_dir(host.data, "PALM_CLASSIC_DATA", "/media/internal/palmos") != 0 ||
        set_dir(host.card, "PALM_CLASSIC_CARD", "/media/internal/ClassicApps") != 0)
        return -1;
    host.dirs = (struct classic_dirs){ host.engine, host.data, host.card, host.run };
    // Palm OS keeps its storage in datamgr. Install is where the owner puts
    // .prc and .pdb files: it imports and removes them when it starts.
    if (make_dirs(host.run) != 0)
        return -1;
    // Each app's jail runs as a user of its own, and a reinstall can bring a
    // new one; a run folder a former user left behind in /tmp (sticky) can
    // be neither written nor removed. Then this user takes one of its own.
    if (access(host.run, W_OK) != 0) {
        char own[PATH_MAX];
        if (snprintf(own, sizeof(own), "%s-%u", host.run, (unsigned)getuid()) >= (int)sizeof(own) ||
            make_dirs(own) != 0 || access(own, W_OK) != 0) {
            fprintf(stderr, "classic: %s is not ours to write\n", host.run);
            return -1;
        }
        snprintf(host.run, PATH_MAX, "%s", own);
    }
    // The jail sets HOME to the app's folder, which is root's: libpulse then
    // says "Home directory ... not ours." and Palm OS has no sound. Give it
    // a home of its own, and the server the jail mounts.
    setenv("HOME", host.run, 1);
    if (!getenv("PULSE_SERVER"))
        setenv("PULSE_SERVER", "unix:/var/run/pulse/native", 1);

    // a PDK app's stderr goes nowhere: keep it, and the engine's, beside the pipes
    char log[PATH_MAX + 16];
    snprintf(log, sizeof(log), "%s/classic.log", host.run);
    if (freopen(log, "w", stderr))
        setvbuf(stderr, NULL, _IOLBF, 0);
    if (sub_dir(host.data, "datamgr") != 0 ||
        sub_dir(host.data, "litemgr") != 0 || sub_dir(host.card, "Install") != 0)
        return -1;

    // two engines on one storage would ruin it. The lock goes with the
    // process, and is the host's alone.
    char p[PATH_MAX + 64];
    snprintf(p, sizeof(p), "%s/lock", host.data);
    const int lock = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) {
        fprintf(stderr, "classic: %s: %s\n", p,
                errno == EWOULDBLOCK ? "Palm OS is already running" : strerror(errno));
        return -1;
    }
    snprintf(p, sizeof(p), "%s/.preferences", host.data);
    const int prefs = open(p, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (prefs >= 0) {
        // MotionApps' defaults, less the reports to its server
        static const char text[] = "appTrack=0\ncrashReports=0\nalarm=1\nsound=1\nturbo=0\n";
        if (write(prefs, text, sizeof(text) - 1) != (ssize_t)sizeof(text) - 1)
            fprintf(stderr, "classic: %s: %s\n", p, strerror(errno));
        close(prefs);
    }
    for (int i = 0; i < PIPE_COUNT; i++) {
        snprintf(p, sizeof(p), "%s/%s", host.run, pipe_name[i]);
        unlink(p);
        // read and write, so neither side waits for, or loses, the other
        if (mkfifo(p, 0600) != 0 ||
            (host.pipe[i] = open(p, O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0) {
            fprintf(stderr, "classic: %s: %s\n", p, strerror(errno));
            return -1;
        }
    }
    snprintf(p, sizeof(p), "%s/taskkalfifo", host.run);
    unlink(p);
    return 0;
}

// ---------------------------------------------------------------- engine

static int start_engine(void)
{
    host.fb = mmap(NULL, PALM_FB_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (host.fb == MAP_FAILED) {
        perror("classic: frame buffer");
        return -1;
    }
    const char *id = getenv("APP_ID");
    const pid_t parent = getpid();
    fflush(NULL);
    host.child = fork();
    if (host.child < 0) {
        perror("classic: fork");
        return -1;
    }
    if (host.child == 0) {
        // when the host dies, the signal that ends Palm OS
        prctl(PR_SET_PDEATHSIG, SIGUSR1);
        // webOS closes an app by signalling its processes; the engine has to
        // outlive that until the host has had it save
        signal(SIGTERM, SIG_IGN);
        signal(SIGINT, SIG_IGN);
        signal(SIGHUP, SIG_IGN);
        if (getppid() != parent)
            _exit(1);
        classic_engine_run(&host.dirs, host.fb, id && *id ? id : DEFAULT_APP_ID);
        _exit(1);
    }
    return 0;
}

static void send_chr(int chr);
static void redraw_all(void);

static int engine_gone(int options)
{
    if (host.child <= 0)
        return 1;
    int status = 0;
    const pid_t r = waitpid(host.child, &status, options);
    if (r == 0 || (r < 0 && errno == EINTR))
        return 0;
    if (r > 0 && WIFSIGNALED(status))
        fprintf(stderr, "classic: Palm OS stopped on signal %d\n", WTERMSIG(status));
    else if (r > 0 && !atomic_load(&host.stop))
        fprintf(stderr, "classic: Palm OS ended by itself, status %d\n", WEXITSTATUS(status));
    host.child = -1;
    return 1;
}

// When the newest of Palm OS's databases was written.
static int64_t last_write(void)
{
    char dir[PATH_MAX + 32];
    int64_t newest = 0;
    snprintf(dir, sizeof(dir), "%s/datamgr/PALM_DM", host.data);
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    const int fd = dirfd(d);
    const struct dirent *e;
    while (fd >= 0 && (e = readdir(d))) {
        struct stat st;
        if (fstatat(fd, e->d_name, &st, 0) == 0) {
            const int64_t t = (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec;
            if (t > newest)
                newest = t;
        }
    }
    closedir(d);
    return newest;
}

// Palm OS writes what an application changed when one leaves it, not before:
// a memo just typed is only in its memory. So leave it, for the launcher, as
// the front end on webOS 1.x/2.x did. In the launcher the same key goes on to
// the next category, so it is sent only after input.
static void save(void)
{
    if (!host.touched)
        return;
    send_chr(classic_button_chr(BTN_HOME));
    host.touched = 0;
}

static void stop_engine(void)
{
    if (engine_gone(WNOHANG))
        return;
    save();
    int64_t seen = last_write();
    for (int still = 0, waited = 0; still < 500 && waited < 2500; still += 50, waited += 50) {
        SDL_Delay(50);
        const int64_t now = last_write();
        if (now != seen)
            still = 0;
        seen = now;
    }
    if (engine_gone(WNOHANG))
        return;
    kill(host.child, SIGUSR1);
    for (int i = 0; i < 100; i++) {
        if (engine_gone(WNOHANG))
            return;
        SDL_Delay(20);
    }
    kill(host.child, SIGKILL);
    while (!engine_gone(0))
        ;
}

static void push_user(int code)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    e.user.code = code;
    SDL_PushEvent(&e);
}

static void ask_for_frame(void)
{
    if (atomic_exchange(&host.frame_pending, 1))
        return;
    push_user(EV_FRAME);
}

// Reads what the engine writes, so that it never waits, and turns it into
// frames: one at once, at most one each FRAME_MS, and a last one when the
// screen has been still for SETTLE_MS.
static int watch_engine(void *unused)
{
    (void)unused;
    char buf[4096];
    int changed = 0;
    while (!atomic_load(&host.stop)) {
        struct pollfd p[3] = {
            { .fd = host.pipe[PIPE_SCREEN], .events = POLLIN },
            { .fd = host.pipe[PIPE_CERT], .events = POLLIN },
            { .fd = quit_pipe[0], .events = POLLIN },
        };
        const int n = poll(p, 3, changed ? SETTLE_MS : 500);
        if (n > 0 && p[2].revents) {
            // closed from outside: the main loop saves and stops Palm OS
            SDL_Event e;
            memset(&e, 0, sizeof(e));
            e.type = SDL_QUIT;
            SDL_PushEvent(&e);
            return 0;
        }
        if (n > 0 && p[1].revents)
            while (read(p[1].fd, buf, sizeof(buf)) > 0)
                ;
        if (n > 0 && p[0].revents) {
            while (read(p[0].fd, buf, sizeof(buf)) > 0)
                ;
            changed = 1;
            ask_for_frame();
            SDL_Delay(FRAME_MS);
        } else if (n == 0 && changed) {
            changed = 0;
            ask_for_frame();
        } else if (n == 0 && engine_gone(WNOHANG)) {
            SDL_Event e;
            memset(&e, 0, sizeof(e));
            e.type = SDL_QUIT;
            SDL_PushEvent(&e);
            return 0;
        }
    }
    return 0;
}

// ---------------------------------------------------------------- input

static void send_ctrl(int what, int a, int b, int c)
{
    const int16_t m[4] = { (int16_t)what, (int16_t)a, (int16_t)b, (int16_t)c };
    host.touched = 1;
    if (write(host.pipe[PIPE_CTRL], m, sizeof(m)) != (ssize_t)sizeof(m))
        fprintf(stderr, "classic: Palm OS is not reading its input\n");
}

static void send_chr(int chr)
{
    send_ctrl(CTRL_CHR, chr, 0, chr > 0xff ? CMD_KEY : 0);
}

// state: 1 pressed, 2 still held, 0 released
static void send_key(int code, int state)
{
    // struct input_event of a 32-bit kernel interface
    struct { uint32_t sec, usec; uint16_t type, code; int32_t value; } ev = {
        0, 0, 1 /* EV_KEY */, (uint16_t)code, state,
    };
    host.touched = 1;
    if (write(host.pipe[PIPE_KEYS], &ev, sizeof(ev)) != (ssize_t)sizeof(ev))
        fprintf(stderr, "classic: Palm OS is not reading its keys\n");
}

static Uint32 repeat_tick(Uint32 interval, void *unused)
{
    (void)unused;
    push_user(EV_REPEAT);
    return interval;
}

static void set_keyboard(int up)
{
    host.keyboard = up;
    PDL_SetKeyboardState(up ? PDL_TRUE : PDL_FALSE);
}

static void press(enum classic_button b)
{
    host.pressed = b;
    if (classic_button_key(b)) {
        send_key(classic_button_key(b), 1);
        if (!host.repeat)
            host.repeat = SDL_AddTimer(REPEAT_MS, repeat_tick, NULL);
    } else if (classic_button_chr(b)) {
        send_chr(classic_button_chr(b));
    } else if (b == BTN_KEYBOARD) {
        set_keyboard(!host.keyboard);
    }
    redraw_all();
}

static void release(void)
{
    if (host.repeat) {
        SDL_RemoveTimer(host.repeat);
        host.repeat = NULL;
    }
    if (classic_button_key(host.pressed))
        send_key(classic_button_key(host.pressed), 0);
    host.pressed = BTN_NONE;
    redraw_all();
}

// Touches come as mouse events; `which` is the finger. Only the first finger
// is Palm OS's pen.
static void pointer(Uint8 type, int x, int y)
{
    int px, py;
    const int on_screen = classic_pen(&host.layout, x, y, &px, &py);
    if (type == SDL_MOUSEBUTTONDOWN) {
        const enum classic_button b = classic_button_at(&host.layout, x, y);
        if (on_screen) {
            host.pen_down = 1;
            send_ctrl(CTRL_PEN_DOWN, 0, px, py);
        } else if (b != BTN_NONE) {
            press(b);
        }
    } else if (type == SDL_MOUSEMOTION) {
        if (host.pen_down)
            send_ctrl(CTRL_PEN_MOVE, 0, px, py);
    } else {
        if (host.pen_down)
            send_ctrl(CTRL_PEN_UP, 0, px, py);
        host.pen_down = 0;
        if (host.pressed != BTN_NONE)
            release();
    }
}

static int key_button(SDLKey k)
{
    switch (k) {
    case SDLK_UP:       return BTN_UP;
    case SDLK_DOWN:     return BTN_DOWN;
    case SDLK_LEFT:     return BTN_LEFT;
    case SDLK_RIGHT:    return BTN_RIGHT;
    case SDLK_F1:       return BTN_HARD1;
    case SDLK_F2:       return BTN_HARD2;
    case SDLK_F3:       return BTN_HARD3;
    case SDLK_F4:       return BTN_HARD4;
    case SDLK_MENU:     return BTN_MENU;
    case SDLK_HOME:     return BTN_HOME;
    default:            return BTN_NONE;
    }
}

// A Unicode character as Palm OS's Windows-1252, or -1.
static int palm_chr(Uint16 u)
{
    char utf8[4];
    if (u < 0x80) {
        utf8[0] = (char)u;
        utf8[1] = 0;
    } else if (u < 0x800) {
        utf8[0] = (char)(0xc0 | (u >> 6));
        utf8[1] = (char)(0x80 | (u & 0x3f));
        utf8[2] = 0;
    } else {
        utf8[0] = (char)(0xe0 | (u >> 12));
        utf8[1] = (char)(0x80 | ((u >> 6) & 0x3f));
        utf8[2] = (char)(0x80 | (u & 0x3f));
        utf8[3] = 0;
    }
    const char *s = utf8;
    return classic_next_chr(&s);
}

static void key(const SDL_KeyboardEvent *e)
{
    const int down = e->type == SDL_KEYDOWN;
    const SDLKey sym = e->keysym.sym;
    if (down && (int)sym == PDLK_GESTURE_DISMISS_KEYBOARD) {
        host.keyboard = 0;
        redraw_all();
        return;
    }
    const int b = key_button(sym);
    if (classic_button_key((enum classic_button)b)) {
        send_key(classic_button_key((enum classic_button)b), down);
        return;
    }
    if (!down)
        return;
    if (b != BTN_NONE) {
        send_chr(classic_button_chr((enum classic_button)b));
        return;
    }
    switch (sym) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:  send_chr('\n'); return;
    case SDLK_BACKSPACE: send_chr('\b'); return;
    case SDLK_TAB:       send_chr('\t'); return;
    default:             break;
    }
    const Uint16 u = e->keysym.unicode;
    if (u >= ' ') {
        const int chr = palm_chr(u);
        if (chr > 0)
            send_chr(chr);
    }
}

// ---------------------------------------------------------------- drawing

static Uint32 colour(int r, int g, int b)
{
    return SDL_MapRGB(host.surface->format, (Uint8)r, (Uint8)g, (Uint8)b);
}

static void fill(int x, int y, int w, int h, Uint32 c)
{
    SDL_Rect r = { (Sint16)x, (Sint16)y, (Uint16)w, (Uint16)h };
    SDL_FillRect(host.surface, &r, c);
}

static void draw_button(enum classic_button b)
{
    const struct classic_rect *r = &host.layout.button[b];
    const uint16_t *icon = classic_icon(b);
    if (r->w <= 0 || !icon)
        return;
    if (b == host.pressed || (b == BTN_KEYBOARD && host.keyboard))
        fill(r->x + 2, r->y + 2, r->w - 4, r->h - 4, colour(70, 70, 80));
    const Uint32 ink = colour(200, 200, 210);
    int dot = (r->w < r->h ? r->w : r->h) / 2 / 16;
    if (dot < 1)
        dot = 1;
    const int x0 = r->x + (r->w - 16 * dot) / 2, y0 = r->y + (r->h - 16 * dot) / 2;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            int n = 0;          // a run of dots as one rectangle
            while (x + n < 16 && (icon[y] & (0x8000u >> (x + n))))
                n++;
            if (n) {
                fill(x0 + x * dot, y0 + y * dot, n * dot, dot, ink);
                x += n;
            }
        }
}

// What was last drawn of Palm OS's screen, to find what changed.
static uint16_t drawn[PALM_W * PALM_H];

// Draw what changed of Palm OS's screen; everything when host.full is set
// (the start, a button lit or let go, the card brought back).
static void draw(void)
{
    atomic_store(&host.frame_pending, 0);   // before reading the screen
    SDL_Surface *s = host.surface;
    if (classic_layout(s->w, s->h, &host.layout) != 0)
        return;
    const struct classic_rect *pr = &host.layout.screen;
    const int full = host.full;
    host.full = 0;
    // the Palm rows that differ from what is on the card
    int r0 = 0, r1 = PALM_H;
    if (!full) {
        while (r0 < PALM_H && memcmp(drawn + r0 * PALM_W, host.fb + r0 * PALM_W, PALM_W * 2) == 0)
            r0++;
        if (r0 == PALM_H)
            return;
        while (r1 > r0 && memcmp(drawn + (r1 - 1) * PALM_W, host.fb + (r1 - 1) * PALM_W, PALM_W * 2) == 0)
            r1--;
    }
    // the engine may be drawing as we copy: what we missed is in its next
    // frame, which it tells us of
    memcpy(drawn + r0 * PALM_W, host.fb + r0 * PALM_W, (size_t)(r1 - r0) * PALM_W * 2);
    int y0 = 0, y1 = pr->h;
    if (!full)
        classic_rows_out(pr->h, r0, r1, &y0, &y1);

    const Uint32 t0 = SDL_GetTicks();
    if (full)
        fill(0, 0, s->w, s->h, colour(24, 24, 28));
    if (SDL_MUSTLOCK(s) && SDL_LockSurface(s) != 0)
        return;
    const int pitch = s->pitch / 4;
    uint32_t *at = (uint32_t *)s->pixels + (size_t)pr->y * pitch + pr->x;
    classic_scale_rows(drawn, at, pr->w, pitch, y0, y1);
    if (host.swap_rb)
        for (int y = y0; y < y1; y++) {
            uint32_t *row = at + (size_t)y * pitch;
            for (int x = 0; x < pr->w; x++) {
                const uint32_t p = row[x];
                row[x] = (p & 0xff00ff00u) | ((p >> 16) & 0xffu) | ((p & 0xffu) << 16);
            }
        }
    if (SDL_MUSTLOCK(s))
        SDL_UnlockSurface(s);
    const Uint32 t1 = SDL_GetTicks();
    if (full) {
        for (int b = 0; b < BTN_COUNT; b++)
            draw_button((enum classic_button)b);
        SDL_Flip(s);
    } else {
        SDL_UpdateRect(s, pr->x, pr->y + y0, (Uint32)pr->w, (Uint32)(y1 - y0));
    }
    if (getenv("CLASSIC_TIMING"))
        fprintf(stderr, "classic: rows %d-%d: scale %u ms, show %u ms%s\n", r0, r1, t1 - t0,
                SDL_GetTicks() - t1, full ? " (all)" : "");
}

/* redraw everything at the next frame */
static void redraw_all(void)
{
    host.full = 1;
    ask_for_frame();
}

static int open_window(void)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
        return -1;
    PDL_Init(0);
    // the TouchPad's native, landscape screen: 1024x768
    host.surface = SDL_SetVideoMode(0, 0, 32, SDL_SWSURFACE);
    if (!host.surface)
        return -1;
    const SDL_PixelFormat *f = host.surface->format;
    fprintf(stderr, "classic: screen %dx%d, %d bpp, R %08x G %08x B %08x\n", host.surface->w,
            host.surface->h, f->BitsPerPixel, f->Rmask, f->Gmask, f->Bmask);
    if (f->BitsPerPixel != 32) {
        SDL_SetError("the screen is %d bits a pixel, not 32", f->BitsPerPixel);
        return -1;
    }
    host.swap_rb = f->Rmask == 0x000000ff;
    SDL_EnableUNICODE(1);
    SDL_EnableKeyRepeat(SDL_DEFAULT_REPEAT_DELAY, SDL_DEFAULT_REPEAT_INTERVAL);
    PDL_ScreenTimeoutEnable(PDL_TRUE);
    return 0;
}

static void on_term(int sig)
{
    (void)sig;
    const int saved = errno;
    if (write(quit_pipe[1], "q", 1) < 0) {
        // nothing more to do in a signal handler
    }
    errno = saved;
}

int main(int argc, char **argv)
{
    (void)argc;         // an alarm starts us with launch parameters; Palm OS
    (void)argv;         // finds the alarm due by itself
    host.pressed = BTN_NONE;
    signal(SIGPIPE, SIG_IGN);
    // both before SDL, so the children have none of SDL's threads or files
    if (set_up_folders() != 0 || start_engine() != 0)
        return 1;
    if (pipe(quit_pipe) == 0) {
        fcntl(quit_pipe[0], F_SETFD, FD_CLOEXEC);
        fcntl(quit_pipe[1], F_SETFD, FD_CLOEXEC);
        fcntl(quit_pipe[1], F_SETFL, O_NONBLOCK);
        signal(SIGTERM, on_term);
        signal(SIGINT, on_term);
    }
    int result = 0;
    SDL_Thread *watcher = NULL;
    if (open_window() != 0 || !(watcher = SDL_CreateThread(watch_engine, NULL))) {
        fprintf(stderr, "classic: %s\n", SDL_GetError());
        result = 1;
    }
    redraw_all();
    for (int running = result == 0; running;) {
        SDL_Event e;
        if (!SDL_WaitEvent(&e))
            break;
        switch (e.type) {
        case SDL_USEREVENT:
            if (e.user.code == EV_FRAME)
                draw();
            else if (e.user.code == EV_REPEAT && classic_button_key(host.pressed))
                send_key(classic_button_key(host.pressed), 2);
            break;
        case SDL_QUIT:
            running = 0;
            break;
        case SDL_ACTIVEEVENT:
            if (!e.active.gain) {
                if (host.pressed != BTN_NONE)
                    release();
                save();         // the card may be thrown away next
            }
            redraw_all();
            break;
        case SDL_VIDEORESIZE:
            redraw_all();
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (e.button.which == 0)
                pointer(e.type, e.button.x, e.button.y);
            break;
        case SDL_MOUSEMOTION:
            if (e.motion.which == 0)
                pointer(e.type, e.motion.x, e.motion.y);
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            key(&e.key);
            break;
        default:
            break;
        }
    }
    atomic_store(&host.stop, 1);
    if (watcher)
        SDL_WaitThread(watcher, NULL);
    stop_engine();
    PDL_Quit();
    SDL_Quit();
    return result;
}
