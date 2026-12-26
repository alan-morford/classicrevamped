// Runs MotionApps' Palm OS engine, unmodified, where webOS is not.
//
// Classic for webOS was Palm OS 5 for ARM running natively on a Linux layer,
// libMA_PalmosLinuxDal.so. Its PalmClassic was a Luna service that forked and
// called PartsMain() there; MAPartsAdapter.so, a WebKit plugin, showed the
// result. This file is the fork, host.c the plugin, and nothing is left of
// the service.
//
// What the engine expects of webOS is answered here, by functions of the
// executable's own that come before the C library's for every library it
// loads. They are inert until classic_engine_run() (the host's side of the
// fork goes straight through):
//
// - paths below /var/lib/palmos, /usr/lib/palmos and /tmp go to the folders
//   in struct classic_dirs. webOS had a script bind-mount them, as root;
// - the frame buffer, a System V segment, is the host's shared mapping. Most
//   phone kernels have no System V shared memory;
// - the console ioctls succeed and do nothing. The engine puts /dev/tty0 into
//   graphics mode and turns its blanking off;
// - serial ports do not exist: /dev/ttyS0 can be the phone's own console;
// - no system() and no unmounting. It formats and unmounts cards so. popen()
//   is left alone: it asks date for the time zone with it;
// - alarms and the alarm sound go out through luna-send, other Luna calls
//   are dropped (classic_luna()).

#define _GNU_SOURCE
#include "engine.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <ucontext.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/vfs.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utime.h>

#define EXPORT __attribute__((visibility("default")))

#define PATH_CAP 1024
#define FB_ID    0x50616c6d     // what our shmget() calls the frame buffer

static struct {
    int active;
    struct classic_dirs dirs;
    struct classic_shared *shared;
    const char *app_id;
} eng;

// The C library's function of the same name, looked up once. Threads may
// race to do it and store the same pointer.
#define REAL(name)                                                             \
    static __typeof__(&name) real_##name;                                      \
    if (!real_##name)                                                          \
        real_##name = (__typeof__(&name))dlsym(RTLD_NEXT, #name)

// The C library's headers say these arguments are never NULL, and a compiler
// that believes them drops the test. The engine is not held to that.
static int given(const void *p)
{
    const void *volatile v = p;
    return v != NULL;
}

// path, or where it is on the TouchPad; sets errno and gives fail when too long
#define MAPPED(var, path, fail)                                                \
    char var##_buf[PATH_CAP];                                                  \
    const char *var = path;                                                    \
    if (eng.active && given(path)) {                                           \
        var = classic_path(&eng.dirs, path, var##_buf, sizeof(var##_buf));     \
        if (!var) {                                                            \
            errno = ENAMETOOLONG;                                              \
            return fail;                                                       \
        }                                                                      \
    }

// ---------------------------------------------------------------- files

EXPORT int open(const char *path, int flags, ...)
{
    REAL(open);
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    MAPPED(p, path, -1);
    if (eng.active && strcmp(p, "/dev/tty0") == 0) {
        // only its console ioctls are made on it, and they are answered
        // below. A PDK app's jail has no /dev/null: a file of our own then.
        const int fd = real_open("/dev/null", flags);
        if (fd >= 0 || errno != ENOENT)
            return fd;
        snprintf(p_buf, sizeof(p_buf), "%s/tty0", eng.dirs.run);
        return real_open(p_buf, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    }
    if (eng.active && strncmp(p, "/dev/ttyS", 9) == 0) {
        errno = ENOENT;
        return -1;
    }
    return real_open(p, flags, mode);
}

EXPORT FILE *fopen(const char *path, const char *mode)
{
    REAL(fopen);
    MAPPED(p, path, NULL);
    return real_fopen(p, mode);
}

EXPORT DIR *opendir(const char *path)
{
    REAL(opendir);
    MAPPED(p, path, NULL);
    return real_opendir(p);
}

EXPORT int mkdir(const char *path, mode_t mode)
{
    REAL(mkdir);
    MAPPED(p, path, -1);
    return real_mkdir(p, mode);
}

EXPORT int rmdir(const char *path)
{
    REAL(rmdir);
    MAPPED(p, path, -1);
    return real_rmdir(p);
}

EXPORT int mkfifo(const char *path, mode_t mode)
{
    REAL(mkfifo);
    MAPPED(p, path, -1);
    return real_mkfifo(p, mode);
}

EXPORT int unlink(const char *path)
{
    REAL(unlink);
    MAPPED(p, path, -1);
    return real_unlink(p);
}

EXPORT int remove(const char *path)
{
    REAL(remove);
    MAPPED(p, path, -1);
    return real_remove(p);
}

EXPORT int rename(const char *from, const char *to)
{
    REAL(rename);
    MAPPED(f, from, -1);
    MAPPED(t, to, -1);
    return real_rename(f, t);
}

EXPORT int utime(const char *path, const struct utimbuf *times)
{
    REAL(utime);
    MAPPED(p, path, -1);
    return real_utime(p, times);
}

EXPORT key_t ftok(const char *path, int id)
{
    REAL(ftok);
    MAPPED(p, path, -1);
    return real_ftok(p, id);
}

// stat() in binaries of the engine's age, and in ours: glibc before 2.33
// (the TouchPad's is 2.8) has stat() call this.
typedef int (*xstat_fn)(int, const char *, struct stat *);
EXPORT int __xstat(int version, const char *path, struct stat *st)
{
    static xstat_fn real;
    if (!real)
        real = (xstat_fn)dlsym(RTLD_NEXT, "__xstat");
    if (!real)
        real = (xstat_fn)dlvsym(RTLD_NEXT, "__xstat", "GLIBC_2.4");
    MAPPED(p, path, -1);
    if (!real) {
        errno = ENOSYS;
        return -1;
    }
    return real(version, p, st);
}

// Palm OS counts a card's bytes in 32 bits; a phone's storage overflows them.
// Show at most 1 GB, and no more free than that.
EXPORT int statfs(const char *path, struct statfs *st)
{
    REAL(statfs);
    MAPPED(p, path, -1);
    const int r = real_statfs(p, st);
    if (r == 0 && eng.active && st->f_bsize > 0) {
        const unsigned long long most = (1ull << 30) / (unsigned long long)st->f_bsize;
        if (st->f_blocks > most)
            st->f_blocks = (__typeof__(st->f_blocks))most;
        if (st->f_bfree > most)
            st->f_bfree = (__typeof__(st->f_bfree))most;
        if (st->f_bavail > most)
            st->f_bavail = (__typeof__(st->f_bavail))most;
    }
    return r;
}

// The caller gets its own template back, with the letters that were chosen.
EXPORT int mkstemp(char *template)
{
    REAL(mkstemp);
    MAPPED(p, template, -1);
    if (p == template)
        return real_mkstemp(template);
    const int fd = real_mkstemp(p_buf);
    const size_t n = strlen(template), m = strlen(p_buf);
    if (fd >= 0 && n >= 6 && m >= 6)
        memcpy(template + n - 6, p_buf + m - 6, 6);
    return fd;
}

// ---------------------------------------------------------------- shared objects

// The engine's named semaphore and shared memory (/dev/shm) outlive it. Each
// app's jail runs as a user of its own, and a reinstall can bring a new one:
// what a former user left can then not be opened, and Palm OS crashed on
// it. /dev/shm is not sticky, so the leftover can go and be made anew.
EXPORT sem_t *sem_open(const char *name, int flags, ...)
{
    typedef sem_t *(*fn)(const char *, int, ...);
    static fn real;
    if (!real)
        real = (fn)dlsym(RTLD_NEXT, "sem_open");
    mode_t mode = 0;
    unsigned value = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        value = va_arg(ap, unsigned);
        va_end(ap);
    }
    sem_t *s = real(name, flags, mode, value);
    if (s == SEM_FAILED && errno == EACCES && (flags & O_CREAT) && eng.active) {
        fprintf(stderr, "classic: semaphore %s was another user's: made anew\n", name);
        sem_unlink(name);
        s = real(name, flags, mode, value);
    }
    return s;
}

EXPORT int shm_open(const char *name, int flags, mode_t mode)
{
    typedef int (*fn)(const char *, int, mode_t);
    static fn real;
    if (!real)
        real = (fn)dlsym(RTLD_NEXT, "shm_open");
    int fd = real(name, flags, mode);
    if (fd < 0 && errno == EACCES && (flags & O_CREAT) && eng.active) {
        fprintf(stderr, "classic: shared memory %s was another user's: made anew\n", name);
        int (*unlink_shm)(const char *) = (int (*)(const char *))dlsym(RTLD_DEFAULT, "shm_unlink");
        if (unlink_shm)
            unlink_shm(name);
        fd = real(name, flags, mode);
    }
    return fd;
}

// ---------------------------------------------------------------- the machine

EXPORT int ioctl(int fd, unsigned long request, ...)
{
    REAL(ioctl);
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (eng.active && (request == 0x541c /* TIOCLINUX */ || request == 0x4b3a /* KDSETMODE */))
        return 0;
    return real_ioctl(fd, request, arg);
}

EXPORT int system(const char *command)
{
    REAL(system);
    if (!eng.active)
        return real_system(command);
    fprintf(stderr, "classic: not running \"%s\"\n", command ? command : "");
    return command ? -1 : 0;
}

// The engine writes small pieces of ARM code, for calls between Palm OS and
// the libraries, and runs them without telling the CPU: its own
// HALInvalidateICache() is empty. What the instruction cache held of those
// pages before is run instead, now and then. It makes each executable when it
// is written, with this.
EXPORT int mprotect(void *addr, size_t len, int prot)
{
    REAL(mprotect);
    const int r = real_mprotect(addr, len, prot);
    if (r == 0 && eng.active && (prot & PROT_EXEC) && (prot & PROT_READ))
        __builtin___clear_cache((char *)addr, (char *)addr + len);
    return r;
}

// Palm OS's modules are shared libraries here. It unloads the ones it could not
// load as well, and dlclose(NULL) is a crash.
EXPORT void *dlopen(const char *file, int mode)
{
    REAL(dlopen);
    void *h = real_dlopen(file, mode);
    if (!h && eng.active)
        fprintf(stderr, "classic: module %s did not load\n", file ? file : "(null)");
    return h;
}

EXPORT int dlclose(void *handle)
{
    REAL(dlclose);
    return given(handle) || !eng.active ? real_dlclose(handle) : 0;
}

EXPORT int umount(const char *target);
EXPORT int umount(const char *target)
{
    REAL(umount);
    if (!eng.active)
        return real_umount(target);
    errno = EPERM;
    return -1;
}

EXPORT int shmget(key_t key, size_t size, int flags)
{
    REAL(shmget);
    if (eng.active && size == PALM_FB_BYTES)
        return FB_ID;
    return real_shmget(key, size, flags);
}

EXPORT void *shmat(int id, const void *addr, int flags)
{
    REAL(shmat);
    if (eng.active && id == FB_ID)
        return eng.shared->fb;
    return real_shmat(id, addr, flags);
}

// ---------------------------------------------------------------- sound

// The engine's mixer thread mixes Palm OS's sound one 4096-byte block at a
// time, then sets a flag; its PulseAudio write callback sends that block and
// clears the flag. Asked for more than 4096 bytes, the callback sends
// silence instead. The phones' PulseAudio asked for less, but the TouchPad's
// always asks for 4800 or more, so Palm OS was never heard. Here the
// callback is given each request a block at a time, each block once the
// mixer has finished it; what is left of a request comes with the next one.
#define DAL_BLOCK     4096
#define DAL_MIX_READY 0x3b7bc   // the flag's offset in libMA_PalmosLinuxDal.so

typedef void (*pa_write_cb)(void *s, size_t n, void *userdata);
static pa_write_cb dal_write;
static volatile uint8_t *dal_ready;

static void write_in_blocks(void *s, size_t n, void *userdata)
{
    while (n >= DAL_BLOCK) {
        // Mixing a block takes well under a millisecond; the mixer stops
        // when the stream is corked, so do not wait for it for long.
        int waited = 0;
        while (!*dal_ready && waited < 40) {
            usleep(250);
            waited++;
        }
        if (!*dal_ready)
            return;
        dal_write(s, DAL_BLOCK, userdata);
        n -= DAL_BLOCK;
    }
}

EXPORT void pa_stream_set_write_callback(void *s, pa_write_cb cb, void *userdata);
EXPORT void pa_stream_set_write_callback(void *s, pa_write_cb cb, void *userdata)
{
    typedef void (*fn)(void *, pa_write_cb, void *);
    static fn real;
    if (!real)
        real = (fn)dlsym(RTLD_NEXT, "pa_stream_set_write_callback");
    if (!real)
        return;
    Dl_info in;
    if (eng.active && cb && dladdr((void *)cb, &in) && in.dli_fname &&
        strstr(in.dli_fname, "libMA_PalmosLinuxDal")) {
        dal_write = cb;
        dal_ready = (volatile uint8_t *)in.dli_fbase + DAL_MIX_READY;
        cb = write_in_blocks;
    }
    real(s, cb, userdata);
}

// ---------------------------------------------------------------- keys

// The engine reports the 5-way's left, right and centre in bits of the
// phones' own; games that poll KeyCurrentState() for the Palm OS 5
// navigator's bits (SEGA's, among others) never saw them pressed. Report
// both.
#define KEY_PHONE_LEFT   0x00040000u
#define KEY_PHONE_RIGHT  0x00080000u
#define KEY_PHONE_CENTRE 0x00100000u
#define KEY_NAV_LEFT     0x01000000u
#define KEY_NAV_RIGHT    0x02000000u
#define KEY_NAV_SELECT   0x04000000u

EXPORT uint32_t HALKeyGetState(void);
EXPORT uint32_t HALKeyGetState(void)
{
    typedef uint32_t (*fn)(void);
    static fn real;
    if (!real)
        real = (fn)dlsym(RTLD_NEXT, "HALKeyGetState");
    uint32_t k = real ? real() : 0;
    if (k & KEY_PHONE_LEFT)
        k |= KEY_NAV_LEFT;
    if (k & KEY_PHONE_RIGHT)
        k |= KEY_NAV_RIGHT;
    if (k & KEY_PHONE_CENTRE)
        k |= KEY_NAV_SELECT;
    return k;
}

// Whether Palm OS's launcher is the application in front. Only Palm OS's own
// UI thread may ask for that (it ends the process if another one does), so it
// is noted each time that thread comes here to wait for an event.
static void note_front(void)
{
    typedef int (*cur_fn)(uint32_t *id);
    typedef int (*info_fn)(uint32_t id, char *name, uint16_t *attributes, uint16_t *version,
                           uint32_t *created, uint32_t *modified, uint32_t *backed_up,
                           uint32_t *changes, uint32_t *app_info, uint32_t *sort_info,
                           uint32_t *type, uint32_t *creator);
    static cur_fn cur;
    static info_fn info;
    static uint32_t last;
    if (!cur || !info) {
        cur = (cur_fn)dlsym(RTLD_DEFAULT, "SysCurAppDatabase");
        info = (info_fn)dlsym(RTLD_DEFAULT, "DmDatabaseInfo");
        if (!cur || !info)
            return;
    }
    uint32_t id = 0, creator = 0;
    if (cur(&id) != 0 || id == last)
        return;
    last = id;
    eng.shared->in_launcher =
        info(id, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &creator) == 0 &&
        creator == 0x6c6e6368;          // 'lnch'
}

EXPORT int KALEventGroupWait(void *group, int a, int b, int c, int d, int e);
EXPORT int KALEventGroupWait(void *group, int a, int b, int c, int d, int e)
{
    typedef int (*fn)(void *, int, int, int, int, int);
    static fn real;
    static pthread_t ui;                // the first to wait is the UI's
    static int asking;
    if (!real) {
        real = (fn)dlsym(RTLD_NEXT, "KALEventGroupWait");
        ui = pthread_self();
    }
    if (pthread_equal(ui, pthread_self()) && !asking) {
        asking = 1;
        note_front();
        asking = 0;
    }
    return real(group, a, b, c, d, e);
}

// What the host sends through mactrl arrives here. For a character (1), the
// event is its code, key code and modifiers.
EXPORT int HALEventPost(int what, uint16_t *event);
EXPORT int HALEventPost(int what, uint16_t *event)
{
    typedef int (*fn)(int, uint16_t *);
    static fn real;
    if (!real)
        real = (fn)dlsym(RTLD_NEXT, "HALEventPost");
    if (what == 1 && event && event[1] == CLASSIC_LEAVE) {
        if (eng.shared->in_launcher)
            return 0;
        event[1] = 0;
    }
    return real ? real(what, event) : 0;
}

// ---------------------------------------------------------------- Luna

// LSError as webOS's luna-service2 laid it out; only ever handed back here.
struct ls_error { int word[7]; };

// The host's own calls, PDL's among them, go to the real library.
#define REAL_LS(name, ...)                                                     \
    if (!eng.active) {                                                         \
        static __typeof__(&name) real;                                         \
        if (!real)                                                             \
            real = (__typeof__(&name))dlsym(RTLD_NEXT, #name);                 \
        if (real)                                                              \
            return real(__VA_ARGS__);                                          \
    }

EXPORT int LSErrorInit(struct ls_error *e);
EXPORT void LSErrorFree(struct ls_error *e);
EXPORT int LSRegister(const char *name, void **handle, struct ls_error *e);
EXPORT int LSCall(void *handle, const char *uri, const char *payload, void *callback,
                  void *context, void *token, struct ls_error *e);

EXPORT int LSErrorInit(struct ls_error *e)
{
    REAL_LS(LSErrorInit, e);
    memset(e, 0, sizeof(*e));
    return 1;
}

EXPORT void LSErrorFree(struct ls_error *e)
{
    REAL_LS(LSErrorFree, e);
}

EXPORT int LSRegister(const char *name, void **handle, struct ls_error *e)
{
    REAL_LS(LSRegister, name, handle, e);
    if (handle)
        *handle = &eng;         // only ever compared with NULL and passed back
    return 1;
}

struct luna_call {
    const char *uri;
    char payload[1024];
};

// luna-send is the system's own, so it gets none of the LD_ settings
// this process may have.
static void *send_call(void *arg)
{
    struct luna_call *c = arg;
    extern char **environ;
    size_t n = 0, kept = 0;
    while (environ[n])
        n++;
    char **env = calloc(n + 1, sizeof(*env));
    if (env) {
        for (size_t i = 0; i < n; i++)
            if (strncmp(environ[i], "LD_", 3) != 0)
                env[kept++] = environ[i];
        char prog[] = CLASSIC_LUNA_SEND, opt[] = "-n", one[] = "1", uri[128];
        snprintf(uri, sizeof(uri), "%s", c->uri);
        char *argv[] = { prog, opt, one, uri, c->payload, NULL };
        pid_t pid;
        const int err = posix_spawn(&pid, prog, NULL, NULL, argv, env);
        if (err)
            fprintf(stderr, "classic: %s: %s\n", prog, strerror(err));
        else
            while (waitpid(pid, NULL, 0) < 0 && errno == EINTR)
                ;
        free(env);
    }
    free(c);
    return NULL;
}

EXPORT int LSCall(void *handle, const char *uri, const char *payload, void *callback,
                  void *context, void *token, struct ls_error *e)
{
    REAL_LS(LSCall, handle, uri, payload, callback, context, token, e);
    struct luna_call *c = malloc(sizeof(*c));
    if (!c)
        return 0;
    c->uri = uri ? classic_luna(uri, payload, eng.app_id, c->payload, sizeof(c->payload)) : NULL;
    if (c->uri && strstr(c->uri, "timeout/set")) {
        // the soonest: the host lets Palm OS run then
        const time_t due = classic_alarm(c->payload), next = eng.shared->alarm;
        if (due && (next < time(NULL) || due < next))
            eng.shared->alarm = due;
    }
    if (!c->uri) {
        free(c);
        return 1;
    }
    pthread_t t;
    if (pthread_create(&t, NULL, send_call, c) != 0) {
        free(c);
        return 0;
    }
    pthread_detach(t);
    return 1;
}

// ---------------------------------------------------------------- start

// When Palm OS crashes, where: the log gets the faulting address, and the
// code that was running and its caller, each in its library.
static void say_where(const char *what, uintptr_t a)
{
    Dl_info in;
    if (dladdr((void *)a, &in) && in.dli_fname)
        fprintf(stderr, "classic:   %s %#lx: %s+%#lx (%s)\n", what, (unsigned long)a, in.dli_fname,
                (unsigned long)(a - (uintptr_t)in.dli_fbase), in.dli_sname ? in.dli_sname : "?");
    else
        fprintf(stderr, "classic:   %s %#lx\n", what, (unsigned long)a);
}

static void crashed(int sig, siginfo_t *si, void *context)
{
    const ucontext_t *uc = context;
    fprintf(stderr, "classic: Palm OS crashed: signal %d at address %p\n", sig, si->si_addr);
    say_where("pc", uc->uc_mcontext.arm_pc);
    say_where("lr", uc->uc_mcontext.arm_lr);
    fflush(stderr);
    signal(sig, SIG_DFL);
    raise(sig);
}

// Should the host be killed, SIGUSR1 has Palm OS end by itself. While it is
// stopped it would never see that one, and stay for good.
static void pausing(int sig)
{
    (void)sig;
    const int saved = errno;
    prctl(PR_SET_PDEATHSIG, eng.shared->paused ? SIGKILL : SIGUSR1);
    errno = saved;
}

int classic_engine_run(const struct classic_dirs *dirs, struct classic_shared *shared, const char *app_id)
{
    // what PalmClassic was linked against, in an order in which each finds
    // the data of those it uses. The rest Palm OS loads itself.
    static const char *const libs[] = {
        "libMA_PartsLib.so", "libMA_PmRomTokenLib.so", "libMA_System.so",
        "libMA_Emul68kStub.so", "libMA_PalmosLinuxDal.so", "libMA_Ui.so", "libMA_PmSystem.so",
    };
    eng.dirs = *dirs;
    eng.shared = shared;
    eng.app_id = app_id;
    eng.active = 1;
    struct sigaction sa = { 0 };
    sa.sa_sigaction = crashed;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    struct sigaction ps = { 0 };
    ps.sa_handler = pausing;
    ps.sa_flags = SA_RESTART;
    sigaction(CLASSIC_PAUSE_SIGNAL, &ps, NULL);
    int (*parts_main)(int, void *) = NULL;
    for (size_t i = 0; i < sizeof(libs) / sizeof(libs[0]); i++) {
        void *h = dlopen(libs[i], RTLD_LAZY | RTLD_GLOBAL);
        if (!h) {
            fprintf(stderr, "classic: %s\n", dlerror());
            return -1;
        }
        if (!parts_main)
            parts_main = (int (*)(int, void *))dlsym(h, "PartsMain");
    }
    if (!parts_main) {
        fprintf(stderr, "classic: the engine has no PartsMain\n");
        return -1;
    }
    parts_main(0, NULL);
    fprintf(stderr, "classic: Palm OS returned\n");
    return -1;
}
