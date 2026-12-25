// Play time per title. The PS-button daemon counts it, the app shows it.
#pragma once
#include <time.h>
#include <string.h>
#include <sys/stat.h>
#include "system.h"

#define PLAY_FRONT "/user/data/orbita/front" // the app writes the time here while it is on screen

extern "C" int sceLncUtilGetAppTitleId(int app, char *title);

static std::string playPath(const std::string &id) { return "/user/data/orbita/time_" + id + ".txt"; }
static long long readNumber(const char *path) {
    long long n = 0;
    FILE *f = fopen(path, "r");
    if (f) {
        if (fscanf(f, "%lld", &n) != 1) n = 0;
        fclose(f);
    }
    return n;
}
static void writeNumber(const std::string &path, long long n) { // never leaves a half-written file
    std::string part = path + ".new";
    FILE *f = fopen(part.c_str(), "w");
    if (!f) return;
    bool ok = fprintf(f, "%lld\n", n) > 0;
    if (fclose(f) == 0 && ok) rename(part.c_str(), path.c_str());
}
static void playFront() { // app side, once a second
    static time_t last = 0;
    time_t now = time(0);
    if (now == last) return;
    last = now;
    mkdir("/user/data/orbita", 0777);
    writeNumber(PLAY_FRONT, now);
}
struct PlayClock { // daemon side
    std::string id;
    time_t last = 0;
    int pending = 0;
    void tick() {
        time_t now = time(0);
        long long gap = now - last;
        if (gap >= 0 && gap < 2) return;
        last = now;
        std::string current;
        if (now - readNumber(PLAY_FRONT) > 3) { // Orbita on screen: the game is not being played
            lncReady();
            char title[32] = {0};
            int app = sceSystemServiceGetAppIdOfBigApp();
            if (app > 0 && sceLncUtilGetAppTitleId(app, title) == 0 && strcmp(title, APP_ID)) current = title;
        }
        if (!current.empty() && current == id && gap > 0 && gap <= 5) pending += gap; // a long gap is rest mode
        if (!id.empty() && pending && (current != id || pending >= 10)) {
            mkdir("/user/data/orbita", 0777);
            writeNumber(playPath(id), readNumber(playPath(id).c_str()) + pending);
            pending = 0;
        }
        id = current;
    }
};
