// Offers a newer Classic when there is one, as RadSurf and vitayt do: once
// for each start it asks GitHub for the releases, and when one is newer and
// has an .ipk it shows what is new. "Update" gives the .ipk's address to
// Preware, which downloads and installs it.
//
// - /usr/bin/curl does the asking: webOS CE's is new enough to talk to
//   GitHub, webOS 3.0.5's own libraries are not. Without it, offline, or with
//   no such releases, there is no offer this time and nothing else happens.
// - per_page=10 and not /latest, which leaves pre-releases out.
// - The text is SDL_ttf's, in webOS's font. It is loaded when it is needed.

#define _GNU_SOURCE
#include "update.h"
#include "classic_util.h"
#include "release.h"

#include <PDL.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define RELEASES "https://api.github.com/repos/alan-morford/classicrevamped/releases?per_page=10"
#define DELAY_S  15             // let Palm OS finish starting
#define MOST     (4u << 20)     // bytes of a reply

static char data_dir[PATH_MAX], local[32];
static struct release offer;    // the thread's until `found` is set
static atomic_int found;

// ---------------------------------------------------------------- asking

static char *read_all(int fd)
{
    size_t used = 0, cap = 32768;
    char *b = malloc(cap);
    while (b) {
        const ssize_t n = read(fd, b + used, cap - used - 1);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        used += (size_t)n;
        if (cap - used < 2) {
            char *more = cap < MOST ? realloc(b, cap * 2) : NULL;
            if (!more) {
                free(b);
                return NULL;
            }
            b = more;
            cap *= 2;
        }
    }
    if (b)
        b[used] = '\0';
    return b;
}

static char *ask(void)
{
    static const char *const argv[] = {
        "/usr/bin/curl", "-s", "-f", "-L", "-m", "25", "-H", "Accept: application/vnd.github+json",
        "-A", "classic-revamped-updater", RELEASES, NULL,
    };
    int p[2];
    if (access(argv[0], X_OK) != 0 || pipe(p) != 0) {
        fprintf(stderr, "classic: update: no curl to ask with\n");
        return NULL;
    }
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    fcntl(p[1], F_SETFD, FD_CLOEXEC);
    const pid_t pid = vfork();
    if (pid == 0) {
        dup2(p[1], 1);
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(p[1]);
    char *b = pid > 0 ? read_all(p[0]) : NULL;
    close(p[0]);
    int status = -1;
    while (pid > 0 && waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
    if (status == 0)
        return b;
    fprintf(stderr, "classic: update: no answer (curl %d)\n",
            WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    free(b);
    return NULL;
}

static void *check(void *unused)
{
    (void)unused;
    char path[PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/no-update-check", data_dir);
    if (access(path, F_OK) == 0)
        return NULL;
    sleep(DELAY_S);
    snprintf(path, sizeof(path), "%s/update-test.json", data_dir);
    FILE *f = fopen(path, "re");
    char *reply = f ? read_all(fileno(f)) : ask();
    if (f)
        fclose(f);
    if (!reply)
        return NULL;
    const int newer = release_pick(reply, local, &offer);
    free(reply);
    fprintf(stderr, "classic: update: this is %s, %s%s\n", local, newer ? "there is " : "nothing newer",
            newer ? offer.version : "");
    if (newer)
        atomic_store(&found, 1);
    return NULL;
}

void update_start(const char *data)
{
    snprintf(data_dir, sizeof(data_dir), "%s", data);
    if (PDL_GetAppinfoValue("version", local, sizeof(local)) != PDL_NOERROR || !local[0])
        return;
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&a, 256 * 1024);
    if (pthread_create(&t, &a, check, NULL) != 0)
        fprintf(stderr, "classic: update: no thread to look with\n");
    pthread_attr_destroy(&a);
}

// ---------------------------------------------------------------- pictures

struct picture {
    int w, h;
    uint32_t *px;               // ARGB; alpha is how much of it covers
};

static int picture_new(struct picture *p, int w, int h)
{
    p->w = w;
    p->h = h;
    p->px = calloc((size_t)w * h, sizeof(*p->px));
    return p->px ? 0 : -1;
}

static uint32_t mix(uint32_t under, uint32_t over, unsigned a)      // a: 0 to 255
{
    a += a >> 7;
    const uint32_t rb = ((under & 0xff00ff) * (256 - a) + (over & 0xff00ff) * a) >> 8;
    const uint32_t g = ((under & 0x00ff00) * (256 - a) + (over & 0x00ff00) * a) >> 8;
    return (rb & 0xff00ff) | (g & 0x00ff00);
}

// A box with round corners. On an empty picture its edge stays see-through.
static void box(struct picture *p, const struct classic_rect *r, float round, uint32_t colour)
{
    const float cx = r->x + r->w / 2.f, cy = r->y + r->h / 2.f;
    for (int y = r->y; y < r->y + r->h; y++)
        for (int x = r->x; x < r->x + r->w; x++) {
            const float qx = fabsf(x + .5f - cx) - r->w / 2.f + round;
            const float qy = fabsf(y + .5f - cy) - r->h / 2.f + round;
            float in = 1;
            if (qx > 0 && qy > 0)
                in = round + .5f - sqrtf(qx * qx + qy * qy);
            if (in <= 0)
                continue;
            const unsigned a = in >= 1 ? 255 : (unsigned)(in * 255);
            uint32_t *d = &p->px[y * p->w + x];
            *d = *d >> 24 ? 0xff000000u | mix(*d, colour, a) : a << 24 | colour;
        }
}

static struct {
    int state;                  // 0 not tried, 1 ready, -1 not to be had
    int (*init)(void);
    void *(*open)(const char *, int);
    int (*size)(void *, const char *, int *, int *);
    int (*height)(const void *);
    SDL_Surface *(*render)(void *, const char *, SDL_Color);
    void *title, *body, *button;
} ttf;

static int fonts(void)
{
    if (ttf.state)
        return ttf.state;
    ttf.state = -1;
    void *lib = dlopen("libSDL_ttf-2.0.so.0", RTLD_NOW | RTLD_LOCAL);
    if (lib) {
        ttf.init = (int (*)(void))dlsym(lib, "TTF_Init");
        ttf.open = (void *(*)(const char *, int))dlsym(lib, "TTF_OpenFont");
        ttf.size = (int (*)(void *, const char *, int *, int *))dlsym(lib, "TTF_SizeUTF8");
        ttf.height = (int (*)(const void *))dlsym(lib, "TTF_FontHeight");
        ttf.render = (SDL_Surface *(*)(void *, const char *, SDL_Color))dlsym(lib, "TTF_RenderUTF8_Blended");
    }
    if (lib && ttf.init && ttf.open && ttf.size && ttf.height && ttf.render && ttf.init() == 0) {
        ttf.title = ttf.open("/usr/share/fonts/Prelude-Bold.ttf", 30);
        ttf.body = ttf.open("/usr/share/fonts/Prelude-Medium.ttf", 19);
        ttf.button = ttf.open("/usr/share/fonts/Prelude-Bold.ttf", 21);
        if (ttf.title && ttf.body && ttf.button)
            ttf.state = 1;
    }
    if (ttf.state < 0)
        fprintf(stderr, "classic: update: no fonts to show it with\n");
    return ttf.state;
}

static int width(void *font, const char *s)
{
    int w = 0, h = 0;
    return *s && ttf.size(font, s, &w, &h) == 0 ? w : 0;
}

static void write_text(struct picture *p, void *font, const char *s, int x, int y, uint32_t colour)
{
    const SDL_Color c = { (Uint8)(colour >> 16), (Uint8)(colour >> 8), (Uint8)colour, 0 };
    SDL_Surface *t = *s ? ttf.render(font, s, c) : NULL;
    if (!t)
        return;
    for (int j = 0; j < t->h && y + j < p->h; j++) {
        const uint32_t *in = (const uint32_t *)((const char *)t->pixels + j * t->pitch);
        for (int i = 0; i < t->w && x + i < p->w; i++) {
            uint32_t *d = &p->px[(y + j) * p->w + x + i];
            const unsigned a = (in[i] & t->format->Amask) >> t->format->Ashift;
            *d = (*d & 0xff000000u) | mix(*d, colour, a);
        }
    }
    SDL_FreeSurface(t);
}

// ---------------------------------------------------------------- the offer

#define PANEL  0x212121u
#define INK    0xf1f1f1u
#define FAINT  0xaaaaaau
#define GREY   0x3f3f3fu
#define BLUE   0x31009cu        // the launcher's, around the clock
#define PAD    34
#define BUTTON 54
#define LINES  400

static struct {
    int visible;
    int card_w, card_h;             // what it was made for
    struct picture panel, notes;
    struct classic_rect at;         // the panel, on the card
    struct classic_rect view;       // and on the panel: the notes,
    struct classic_rect later, install;
    int scroll, scroll_most;
    int finger;                     // the one that is down, or -1
    int from_y, from_scroll, dragged;
    const struct classic_rect *pressed;
} box_;

int update_waiting(void)
{
    return atomic_load(&found) && !box_.visible;
}

int update_visible(void)
{
    return box_.visible;
}

void update_show(void)
{
    atomic_store(&found, 0);
    if (fonts() < 0)
        return;
    box_.visible = 1;
    box_.finger = -1;
    box_.scroll = 0;
    fprintf(stderr, "classic: update: %s offered\n", offer.version);
}

void update_hide(void)
{
    free(box_.panel.px);
    free(box_.notes.px);
    memset(&box_, 0, sizeof(box_));
}

// Break text into lines no wider than w. The lines point into `text`, which
// is cut up; `hang` says which go on from a list item.
static int wrap(char *text, int w, char *line[LINES], char hang[LINES])
{
    int n = 0;
    for (char *para = text; para && n < LINES;) {
        char *next = strchr(para, '\n');
        if (next)
            *next++ = '\0';
        const int item = strncmp(para, "\xe2\x80\xa2 ", 4) == 0;
        const int inset = item ? width(ttf.body, "\xe2\x80\xa2 ") : 0;
        line[n] = para;
        hang[n] = 0;
        for (char *fits = NULL, *p = para; n < LINES;) {
            char *gap = strchr(p, ' ');
            if (gap)
                *gap = '\0';
            const int over = width(ttf.body, line[n]) + (hang[n] ? inset : 0) > w;
            if (gap)
                *gap = ' ';
            if (over && fits) {
                *fits = '\0';
                if (++n == LINES)
                    break;
                line[n] = p = fits + 1;
                hang[n] = (char)item;
                fits = NULL;
                continue;
            }
            if (!gap) {
                n++;
                break;
            }
            fits = gap;
            p = gap + 1;
        }
        para = next;
    }
    return n;
}

static int button_of(struct classic_rect *r, int right, int y, const char *s)
{
    const int w = width(ttf.button, s) + 60;
    *r = (struct classic_rect){ right - w, y, w, BUTTON };
    return right - w - 16;
}

static void draw_button(const struct classic_rect *r, const char *s, uint32_t colour)
{
    box(&box_.panel, r, BUTTON / 2.f, colour);
    write_text(&box_.panel, ttf.button, s, r->x + (r->w - width(ttf.button, s)) / 2,
               r->y + (BUTTON - ttf.height(ttf.button)) / 2, 0xffffff);
}

static int compose(int card_w, int card_h)
{
    static char text[sizeof(offer.notes)];
    static char *line[LINES];
    static char hang[LINES];
    free(box_.panel.px);
    free(box_.notes.px);
    box_.panel.px = box_.notes.px = NULL;
    box_.card_w = card_w;
    box_.card_h = card_h;
    const int w = card_w - 60 < 700 ? card_w - 60 : 700, inner = w - 2 * PAD;
    const int title = ttf.height(ttf.title), body = ttf.height(ttf.body), step = body + 4;
    release_text(offer.notes, text, sizeof(text));
    const int n = text[0] ? wrap(text, inner, line, hang) : 0;

    // as tall as the notes need, and as the card has room for
    const int y_sub = PAD + title + 6, y_new = y_sub + body + 20;
    const int y_view = n ? y_new + ttf.height(ttf.button) + 8 : y_new;
    const int rest = y_view + 20 + BUTTON + PAD, room = card_h - 40 - rest;
    const int need = n * step, view = need < room ? need : room;
    const int h = rest + view;
    if (picture_new(&box_.panel, w, h) != 0 || picture_new(&box_.notes, inner, need ? need : 1) != 0)
        return -1;
    box_.at = (struct classic_rect){ (card_w - w) / 2, (card_h - h) / 2, w, h };
    box_.view = (struct classic_rect){ PAD, y_view, inner, view };
    box_.scroll_most = need - view;
    if (box_.scroll > box_.scroll_most)
        box_.scroll = box_.scroll_most;

    const struct classic_rect whole = { 0, 0, w, h };
    char sub[128];
    snprintf(sub, sizeof(sub), "Classic Revamped %s is ready to install. You have %s.", offer.version, local);
    box(&box_.panel, &whole, 24, PANEL);
    write_text(&box_.panel, ttf.title, "Update available", PAD, PAD, INK);
    write_text(&box_.panel, ttf.body, sub, PAD, y_sub, FAINT);
    if (n)
        write_text(&box_.panel, ttf.button, "What's new", PAD, y_new, INK);
    const int y = h - PAD - BUTTON;
    button_of(&box_.later, button_of(&box_.install, w - PAD, y, "Update"), y, "Not now");
    draw_button(&box_.later, "Not now", GREY);
    draw_button(&box_.install, "Update", BLUE);
    const int inset = width(ttf.body, "\xe2\x80\xa2 ");
    for (size_t i = 0; i < (size_t)box_.notes.w * box_.notes.h; i++)
        box_.notes.px[i] = 0xff000000u | PANEL;
    for (int i = 0; i < n; i++)
        write_text(&box_.notes, ttf.body, line[i], hang[i] ? inset : 0, i * step, INK);
    return 0;
}

// Put rows of a picture on the card at `to`, whichever way it is turned.
static void put(SDL_Surface *s, int turn, int swap_rb, const struct picture *p, int from_y,
                const struct classic_rect *to)
{
    // where its first pixel goes, and the steps to the next one and next row
    struct classic_rect o = { to->x, to->y, 1, 1 }, r = { to->x + 1, to->y, 1, 1 },
                        d = { to->x, to->y + 1, 1, 1 };
    classic_turn_rect(turn, s->w, s->h, &o, &o);
    classic_turn_rect(turn, s->w, s->h, &r, &r);
    classic_turn_rect(turn, s->w, s->h, &d, &d);
    const ptrdiff_t pitch = s->pitch / 4;
    const ptrdiff_t right = (r.x - o.x) + (r.y - o.y) * pitch, down = (d.x - o.x) + (d.y - o.y) * pitch;
    uint32_t *row = (uint32_t *)s->pixels + o.y * pitch + o.x;
    for (int y = 0; y < to->h; y++, row += down) {
        const uint32_t *in = p->px + (size_t)(from_y + y) * p->w;
        uint32_t *at = row;
        for (int x = 0; x < to->w; x++, at += right) {
            uint32_t c = in[x];
            const unsigned a = c >> 24;
            if (!a)
                continue;
            if (swap_rb)
                c = (c & 0xff00) | ((c >> 16) & 0xff) | ((c & 0xff) << 16);
            *at = 0xff000000u | (a == 255 ? c & 0xffffff : mix(*at, c, a));
        }
    }
}

void update_draw(SDL_Surface *s, int turn, int swap_rb, int all, SDL_Rect *dirty)
{
    const int w = turn & 1 ? s->h : s->w, h = turn & 1 ? s->w : s->h;
    if ((box_.card_w != w || box_.card_h != h) && compose(w, h) != 0) {
        update_hide();
        return;
    }
    if (SDL_MUSTLOCK(s) && SDL_LockSurface(s) != 0)
        return;
    struct classic_rect view = box_.view, part = box_.at;
    view.x += box_.at.x;
    view.y += box_.at.y;
    if (all) {
        // the card steps back
        for (int y = 0; y < s->h; y++) {
            uint32_t *row = (uint32_t *)((char *)s->pixels + y * s->pitch);
            for (int x = 0; x < s->w; x++)
                row[x] = 0xff000000u | ((row[x] >> 1) & 0x7f7f7f);
        }
        put(s, turn, swap_rb, &box_.panel, 0, &box_.at);
    } else {
        part = view;
    }
    put(s, turn, swap_rb, &box_.notes, box_.scroll, &view);
    if (SDL_MUSTLOCK(s))
        SDL_UnlockSurface(s);
    classic_turn_rect(turn, s->w, s->h, &part, &part);
    *dirty = (SDL_Rect){ (Sint16)part.x, (Sint16)part.y, (Uint16)part.w, (Uint16)part.h };
}

static const struct classic_rect *button_at(int x, int y)
{
    const struct classic_rect *const b[] = { &box_.later, &box_.install };
    for (int i = 0; i < 2; i++)
        if (x >= b[i]->x - 6 && y >= b[i]->y - 6 && x < b[i]->x + b[i]->w + 6 &&
            y < b[i]->y + b[i]->h + 6)
            return b[i];
    return NULL;
}

enum update_result update_touch(Uint8 type, int which, int x, int y)
{
    x -= box_.at.x;
    y -= box_.at.y;
    if (type == SDL_MOUSEBUTTONDOWN) {
        if (box_.finger >= 0 && box_.finger != which)
            return UPDATE_NOTHING;
        box_.finger = which;
        box_.from_y = y;
        box_.from_scroll = box_.scroll;
        box_.dragged = 0;
        box_.pressed = button_at(x, y);
        return UPDATE_NOTHING;
    }
    if (which != box_.finger)
        return UPDATE_NOTHING;
    if (type == SDL_MOUSEMOTION) {
        if (!box_.dragged && abs(y - box_.from_y) < 12)
            return UPDATE_NOTHING;
        box_.dragged = 1;
        int to = box_.from_scroll - (y - box_.from_y);
        to = to < 0 ? 0 : to > box_.scroll_most ? box_.scroll_most : to;
        if (to == box_.scroll)
            return UPDATE_NOTHING;
        box_.scroll = to;
        return UPDATE_SCROLLED;
    }
    box_.finger = -1;
    const struct classic_rect *b = box_.dragged ? NULL : button_at(x, y);
    if (!b || b != box_.pressed)
        return UPDATE_NOTHING;
    return b == &box_.install ? UPDATE_INSTALL : UPDATE_LATER;
}

// ---------------------------------------------------------------- installing

static void (*on_started)(void);

static PDL_bool answered(PDL_ServiceParameters *p, void *unused)
{
    (void)unused;
    const int ok = PDL_GetParamBool(p, "returnValue") == PDL_TRUE;
    fprintf(stderr, "classic: update: Preware %s\n", ok ? "opened" : "could not be opened");
    if (ok)
        on_started();
    return PDL_TRUE;
}

void update_install(void (*started)(void))
{
    char payload[sizeof(offer.url) + 128];
    if (strpbrk(offer.url, "\"\\"))         // no address has these
        return;
    on_started = started;
    snprintf(payload, sizeof(payload),
             "{\"id\":\"org.webosinternals.preware\",\"params\":{\"type\":\"install\",\"file\":\"%s\"}}",
             offer.url);
    fprintf(stderr, "classic: update: asking Preware for %s\n", offer.url);
    PDL_ServiceCallWithCallback("palm://com.palm.applicationManager/open", payload, answered, NULL,
                                PDL_TRUE);
}
