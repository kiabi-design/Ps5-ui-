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
        rank[line] = ++n;
    }
    if (f) fclose(f);
    std::stable_sort(games.begin(), games.end(), [&](const ui::Game &a, const ui::Game &b) { return rank[a.id] > rank[b.id]; });
}
static void remember(const std::string &id) {
    FILE *f = fopen(RECENT, "a");
    if (f) fprintf(f, "%s\n", id.c_str()), fclose(f);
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
// signals to SceSysCore (pid 1), the way Itemzflow does it: needs the jailbreak
enum { POWER_REST = 1, POWER_RESTART = 30, POWER_OFF = 31 };
static void power(int signal) {
    if (kill(1, signal)) notify(tr("Power error", "Ошибка питания"), errno);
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
struct Wallpaper { // decodes in a thread so scrolling never stalls
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    std::string id, meta;
    uint32_t out[ui::W * ui::H];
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
        pthread_t t;
        if (pthread_create(&t, 0, work, this)) state = 0;
        else pthread_detach(t);
    }
};
