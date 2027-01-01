// Recent order, PS4 settings, power, background wallpaper loading
#pragma once
#include <pthread.h>
#include <errno.h>
#include <signal.h>
#include <atomic>
#include <map>
#include "games.h"
#define RECENT "/user/data/ifps5_recent.txt"

static void sortRecent(std::vector<ui::Game> &games) { // last launched first
    std::map<std::string, int> rank;
    char line[64];
    int n = 0;
    FILE *f = fopen(RECENT, "r");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0]) rank[line] = ++n;
    }
    if (f) fclose(f);
    if (n > (int)rank.size() + 32) { // drop the older repeats, or the file grows for ever
        std::map<int, std::string> order;
        for (auto &r : rank) order[r.second] = r.first;
        FILE *out = fopen(RECENT ".tmp", "w");
        if (out) {
            bool ok = true;
            for (auto &o : order) ok = fprintf(out, "%s\n", o.second.c_str()) > 0 && ok;
            if (fclose(out) == 0 && ok) rename(RECENT ".tmp", RECENT);
        }
    }
    std::stable_sort(games.begin(), games.end(), [&](const ui::Game &a, const ui::Game &b) { return rank[a.id] > rank[b.id]; });
}
static void remember(const std::string &id) {
    FILE *f = fopen(RECENT, "a");
    if (f) fprintf(f, "%s\n", id.c_str()), fclose(f);
}
// the id started last, or ""
static std::string lastRecent() {
    std::string last;
    char line[64];
    FILE *f = fopen(RECENT, "r");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0]) last = line;
    }
    if (f) fclose(f);
    return last;
}
static void openSettings(int user, const char *uri = "pssettings:play?mode=settings") {
    const char *lib = "/system/common/lib/libSceShellUIUtil.sprx";
    int (*init)() = (int (*)())sym(lib, "sceShellUIUtilInitialize");
    int (*run)(const char *, void *) = (int (*)(const char *, void *))sym(lib, "sceShellUIUtilLaunchByUri");
    struct { uint32_t size, user; } p = {sizeof(p), (uint32_t)user};
    if (!init || !run) return notify(tr("Settings are not available", "Настройки недоступны"));
    init();
    int r = run(uri, &p);
    if (r < 0) notify(tr("Settings error", "Ошибка настроек"), r);
}
// Power actions, all need the jailbreak. The two libraries are inside libSceSystemService, like LncUtil.
extern "C" int sceShellCoreUtilRequestShutdown(int mode); // 2: rest mode
extern "C" int sceSystemStateMgrEnterStandby(int);
extern "C" int sceSystemStateMgrTurnOff(void);
extern "C" int sceSystemStateMgrReboot(void);
static long syscall3(long number, long a, long b, long c) { // -1 on error
    unsigned char failed;
    register long rdx asm("rdx") = c;
    asm volatile("syscall; setc %1" : "+a"(number), "=q"(failed), "+r"(rdx) : "D"(a), "S"(b)
                 : "rcx", "r8", "r9", "r10", "r11", "memory");
    return failed ? -1 : number;
}
// SysCore (pid 1) reads how to go down from the event flag SceSysCoreReboot (FreeBSD reboot flags:
// 0 restart, 0x4000 power off), then SIGUSR1 starts it. A signal alone is not enough.
static bool coreShutdown(long how) {
    long flag = syscall3(540, (long)"SceSysCoreReboot", 0, 0); // evf_open
    if (flag < 0) return false;
    bool set = syscall3(546, flag, how, 0) >= 0; // evf_cancel: replaces the pattern
    syscall3(541, flag, 0, 0);                   // evf_close
    return set && !kill(1, 30);
}
enum { POWER_REST, POWER_RESTART, POWER_OFF };
static void power(int what) {
    int r = 0;
    if (what == POWER_REST) {
        r = sceShellCoreUtilRequestShutdown(2);
        if (r < 0) r = sceSystemStateMgrEnterStandby(0);
    } else {
        sync();
        if (what == POWER_OFF) {
            if (!coreShutdown(0x4000)) r = sceSystemStateMgrTurnOff();
        } else {
            r = sceSystemStateMgrReboot();
            if (r < 0 && coreShutdown(0)) r = 0;
        }
    }
    if (r < 0) notify(tr("Power error", "Ошибка питания"), r);
}
extern "C" int sceLncUtilGetAppId(const char *id);
extern "C" int sceLncUtilKillApp(int app);
extern "C" int sceLncUtilGetAppTitleId(int app, char *title);
// title ids of the game (big app) and media app (mini app) the system has open
static std::map<std::string, int> systemApps() {
    std::map<std::string, int> out;
    for (int app : {sceSystemServiceGetAppIdOfBigApp(), sceSystemServiceGetAppIdOfMiniApp()}) {
        char title[32] = {0};
        if (app > 0 && sceLncUtilGetAppTitleId(app, title) == 0 && strcmp(title, APP_ID)) out[title] = app;
    }
    return out;
}
static std::set<std::string> findRunning(const std::vector<ui::Game> &a, const std::vector<ui::Game> &b) {
    std::set<std::string> out;
    for (auto &s : systemApps()) out.insert(s.first);
    for (auto *list : {&a, &b})
        for (auto &g : *list)
            if (sceLncUtilGetAppId(g.id.c_str()) > 0) out.insert(g.id);
    return out;
}
static void closeApp(const std::string &id) {
    int app = sceLncUtilGetAppId(id.c_str());
    std::map<std::string, int> open = systemApps();
    if (open.count(id)) app = open[id];
    if (app <= 0) return notify(tr("Close: this app is not running", "Приложение не запущено"), app);
    int r = sceSystemServiceKillApp(app, -1, 0, 0); // same call as the original Itemzflow
    if (r != 0) r = sceLncUtilKillApp(app);
    notify(r < 0 ? tr("Close error", "Ошибка закрытия") : tr("App closed", "Приложение закрыто"), r < 0 ? r : 0);
}
struct Wallpaper { // decodes in a thread so scrolling never stalls; the last few are kept
    static const int KEEP = 3;
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    std::string id, meta;
    uint32_t out[ui::W * ui::H];
    struct Kept { std::string id; uint32_t *pixels = 0; uint64_t used = 0; } kept[KEEP];
    uint64_t uses = 0;
    static void *work(void *arg) {
        Wallpaper *w = (Wallpaper *)arg;
        uint32_t *img = image(w->meta + "/pic1.png", ui::W, ui::H);
        if (!img) img = image(w->meta + "/pic0.png", ui::W, ui::H);
        ui::compose(w->out, img);
        free(img);
        w->state = 2;
        return 0;
    }
    void request(const ui::Game &g) {
        id = g.id, meta = g.meta, state = 1;
        if (!spawn(work, this)) state = 0;
    }
    const uint32_t *find(const std::string &wanted) {
        for (auto &k : kept)
            if (k.pixels && k.id == wanted) return k.used = ++uses, k.pixels;
        return 0;
    }
    void store() { // the picture in "out", over the one unused longest
        Kept *slot = &kept[0];
        for (auto &k : kept) {
            if (k.id == id) { slot = &k; break; }
            if (k.used < slot->used) slot = &k;
        }
        if (!slot->pixels) slot->pixels = (uint32_t *)malloc(sizeof(out));
        if (!slot->pixels) return; // short of memory: simply not kept
        memcpy(slot->pixels, out, sizeof(out));
        slot->id = id, slot->used = ++uses;
    }
    void forget() { // the theme changed
        for (auto &k : kept) free(k.pixels), k = Kept();
    }
};
