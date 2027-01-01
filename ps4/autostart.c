// Started by the HEN's AutoRun (GoldHEN PayLoader or nexHEN) after every boot.
// Opens Orbita, or only the PS-button daemon when "open after boot" is switched off.
// No system libraries are linked: everything goes through system calls and symbol look-up.
#include <stddef.h>
#include <stdint.h>

#define APP "IFPS00001"
#define DAEMON "IFPS00002"
#define OFF "/user/data/ifps5_autostart_off" // the user switched "open after boot" off
#define PIN "/user/data/ifps5_redirect"      // the main menu is pinned
#define LOG "/user/data/orbita/autostart.log"
#define LNC "/user/data/ifps5_lnc.txt" // written by the app: where LncUtil is on this firmware

long sys(long n, long a, long b, long c, long d); // FreeBSD system call, negative errno on failure
#ifndef HOST_TEST
__asm__(".text\n"
        ".global _start\n"
        "_start:\n"
        "  andq $-16, %rsp\n"
        "  call run\n" // does not return
        "1: jmp 1b\n"
        ".global sys\n"
        "sys:\n"
        "  movq %rdi, %rax\n"
        "  movq %rsi, %rdi\n"
        "  movq %rdx, %rsi\n"
        "  movq %rcx, %rdx\n"
        "  movq %r8, %r10\n"
        "  syscall\n"
        "  jnc 2f\n"
        "  negq %rax\n"
        "2: ret\n");
#endif

void *memset(void *p, int v, size_t n) {
    volatile unsigned char *b = p;
    while (n--) *b++ = (unsigned char)v;
    return p;
}
static size_t length(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}
static int exists(const char *path) { return sys(33, (long)path, 0, 0, 0) == 0; } // access
static void nap(long seconds) {
    long t[2] = {seconds, 0};
    sys(240, (long)t, 0, 0, 0); // nanosleep
}
// Deleting the app leaves this payload behind, and launching a missing app makes the PS4
// show errors. False only when the list of apps can be read and Orbita is not in it.
static int installed(void) {
    return exists("/user/app/" APP "/app.pkg") || exists("/mnt/ext0/user/app/" APP "/app.pkg") || !exists("/user/app");
}
// "what 0x8094000c" in the log, for FTP
static void note(const char *what, uint32_t code) {
    char line[96];
    size_t n = 0;
    while (what[n] && n < 80) line[n] = what[n], n++;
    line[n++] = ' ', line[n++] = '0', line[n++] = 'x';
    for (int i = 28; i >= 0; i -= 4) line[n++] = "0123456789abcdef"[code >> i & 15];
    line[n++] = '\n';
    sys(136, (long)"/user/data/orbita", 0777, 0, 0); // mkdir
    long f = sys(5, (long)LOG, 0x1 | 0x8 | 0x200, 0777, 0); // write, append, create
    if (f < 0) return;
    sys(4, f, (long)line, n, 0); // write
    sys(95, f, 0, 0, 0);         // fsync: keep the line if the console goes down
    sys(6, f, 0, 0, 0);          // close
}
// a function of a module that is already loaded
static void *find(const char *name) {
    int list[256];
    size_t count = 0; // the kernel writes all 8 bytes
    if (sys(592, (long)list, 256, (long)&count, 0) != 0) return 0; // sys_dynlib_get_list
    for (int i = 0; i < (int)count && i < 256; i++) {
        void *f = 0;
        if (sys(591, list[i], (long)name, (long)&f, 0) == 0 && f) return f; // sys_dynlib_dlsym
    }
    return 0;
}
static void *load(const char *module, const char *name) {
    void *f = find(name);
    if (f) return f; // never map a second copy
    int h = 0;
    sys(594, (long)module, 0, (long)&h, 0); // sys_dynlib_load_prx
    if (h > 0 && sys(591, h, (long)name, (long)&f, 0) == 0) return f;
    return 0;
}
struct module { // what sys_dynlib_get_info fills in
    uint64_t size;
    char name[256];
    struct { char *address; uint32_t size; int32_t prot; } segment[4];
    uint32_t segments;
    uint8_t fingerprint[20];
};
static struct module info;
static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}
static int describe(int handle) {
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    return sys(593, handle, (long)&info, 0, 0) == 0;
}
// fills "info" for the named module, loading it if this process does not have it
static int module(const char *name) {
    int list[256];
    size_t count = 0;
    if (sys(592, (long)list, 256, (long)&count, 0) != 0) return 0;
    for (int i = 0; i < (int)count && i < 256; i++)
        if (describe(list[i]) && same(info.name, name)) return 1;
    const char *dirs[2] = {"/system/common/lib/", "/system/priv/lib/"};
    for (int d = 0; d < 2; d++) {
        char path[320];
        size_t n = 0;
        for (const char *c = dirs[d]; *c; c++) path[n++] = *c;
        for (const char *c = name; *c && n < sizeof(path) - 1; c++) path[n++] = *c;
        path[n] = 0;
        int h = 0;
        sys(594, (long)path, 0, (long)&h, 0);
        if (h > 0 && describe(h)) return 1;
    }
    return 0;
}
// the line the app saved: module name, then the two places inside it
static int place(char *name, size_t room, long *init, long *start) {
    char text[320];
    long f = sys(5, (long)LNC, 0, 0, 0);
    if (f < 0) return 0;
    long n = sys(3, f, (long)text, sizeof(text), 0), at = 0; // read
    sys(6, f, 0, 0, 0);
    size_t length = 0;
    while (at < n && text[at] > ' ' && length < room - 1) name[length++] = text[at++];
    name[length] = 0;
    long *out[2] = {init, start};
    for (int k = 0; k < 2; k++) {
        long v = 0, digits = 0;
        while (at < n && text[at] == ' ') at++;
        while (at < n && text[at] >= '0' && text[at] <= '9' && digits < 9) v = v * 10 + text[at++] - '0', digits++;
        if (!digits) return 0;
        *out[k] = v;
    }
    return length > 0;
}
static struct {
    int32_t head[11];
    char useIcon;
    char message[1024], icon[1024], rest[1024];
} popup;
static void say(const char *text) {
    int (*send)(int, void *, size_t, int) = find("sceKernelSendNotificationRequest");
    if (!send) return;
    memset(&popup, 0, sizeof(popup));
    popup.head[4] = -1; // targetId
    for (size_t i = 0; i < length(text) && i < 1023; i++) popup.message[i] = text[i];
    send(0, &popup, sizeof(popup), 0);
}

void start(void) {
    const char *id = !exists(OFF) ? APP : exists(PIN) ? DAEMON : 0;
    note("autostart", id != 0);
    if (!id) return;
    nap(5); // the HEN must be completely loaded before anything is opened
    if (!installed()) { // after the nap: external storage is mounted by now
        note("app is deleted, nothing to open", 0);
        return;
    }
    int (*init)(void *) = load("/system/common/lib/libSceUserService.sprx", "sceUserServiceInitialize");
    int (*foreground)(int *) = load("/system/common/lib/libSceUserService.sprx", "sceUserServiceGetForegroundUser");
    // Not sceSystemServiceLaunchApp: from this process it starts the app with no user (-1),
    // and the PS4 menu crashes on such an app. The app and the daemon use LncUtil with a user.
    // Its functions are not found by name; the app saved where they are (see LNC).
    char name[256];
    long toInit = 0, toLaunch = 0;
    if (!place(name, sizeof(name), &toInit, &toLaunch)) {
        note("no place file", 0);
        say("Orbita: open Orbita once, then autostart will work");
        return;
    }
    note(name, 1);
    char *base = 0;
    if (module(name) && toInit < info.segment[0].size && toLaunch < info.segment[0].size) base = info.segment[0].address;
    if (!foreground || !base) {
        note("functions not found", 0);
        say("Orbita: autostart failed (no system functions)");
        return;
    }
    int (*ready)(void) = (void *)(base + toInit);
    int (*launch)(const char *, const char **, void *) = (void *)(base + toLaunch);
    note("functions ready", 1);
    if (init) init(0); // fails harmlessly when the host process has done it
    note("LncUtil initialize", ready());
    int r = -1;
    for (int attempt = 0; attempt < 15; attempt++) {
        struct { uint32_t size; int32_t user, opt; uint64_t crash; int32_t flag; } p;
        memset(&p, 0, sizeof(p));
        p.size = sizeof(p), p.flag = 2;
        const char *argv[1] = {0};
        if (foreground(&p.user) == 0 && p.user != -1) { // user ids can have the top bit set
            note("user", p.user);
            r = launch(id, argv, &p);
            note(id, r);
            if (r >= 0 || (uint32_t)r == 0x8094000c) return; // started or already running
        }
        nap(2);
    }
    say("Orbita: autostart failed, see /data/orbita/autostart.log");
}

// Stays asleep for good: ending inside the host process is a risk, and sleeping costs nothing.
// The "alive" lines show how long the console stayed up after the launch.
void run(void) {
    start();
    nap(2), note("alive, seconds", 2);
    nap(8), note("alive, seconds", 10);
    nap(20), note("alive, seconds", 30);
    for (;;) nap(3600);
}
