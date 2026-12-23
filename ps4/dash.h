// The screen below the home row: DualShock battery, console storage and all trophies.
#pragma once
#include <errno.h>
#include <sys/ioctl.h>
#include <orbis/Pad.h>
#include "details.h"

extern "C" int _fstatfs(int fd, void *buffer);

struct Battery { bool known = false; int level = 0, state = 0, error = 0; }; // state: 0 on battery, 1 charging, 2 full

// No public function returns the level, so the pad driver is asked directly (read only).
// Request layout as in ps5-hid-service by BlackBearReloaded (PS5); untested by us on PS4.
static Battery readBattery(int pad) {
    static int hid = -1;
    Battery b;
    int32_t id = -1;
    int r = ((int (*)(int, int32_t *))scePadGetDeviceId)(pad, &id); // the SDK declares it without parameters
    if (r < 0 || id == -1) return b.error = r ? r : -1, b;
    if (hid < 0) hid = open("/dev/hid", O_RDWR);
    if (hid < 0) return b.error = errno ? errno : -1, b;
    uint8_t reply[256] = {0};
    struct { uint8_t command, zero[3]; uint32_t device; uint64_t zero2; void *out; } ask = {0, {0}, (uint32_t)id, 0, reply};
    r = ioctl(hid, 0xC0184853ul, &ask);
    if (r) return b.error = r == -1 ? errno : r, b;
    uint32_t state;
    memcpy(&state, reply, 4);
    if (state > 2 || reply[4] > 100) return b.error = -2, b;
    b.known = true, b.state = state, b.level = reply[4];
    return b;
}

struct DashData {
    Battery pad;
    bool ready = false;        // storage and trophies were read
    uint64_t total = 0, free = 0;
    int earned[5] = {0}, all = 0; // by grade: 1 platinum, 2 gold, 3 silver, 4 bronze
};

static void readStorage(DashData &d) {
    int f = open("/user", O_RDONLY);
    if (f < 0) return;
    uint64_t s[128] = {0}; // FreeBSD 9 struct statfs: the SDK's one is Linux's
    if (_fstatfs(f, s) == 0) d.total = s[4] * s[2], d.free = (int64_t)s[6] > 0 ? s[6] * s[2] : 0;
    close(f);
}
static void readAllTrophies(DashData &d, int user) {
    pthread_mutex_lock(&trophyLock);
    sqlite3 *db = openTrophyDb(user);
    sqlite3_stmt *s = 0;
    const char *q = "SELECT f.grade, f.unlocked, COUNT(*) FROM tbl_trophy_flag f JOIN tbl_trophy_title t ON f.title_id = t.id "
                    "WHERE t.status = 0 GROUP BY f.grade, f.unlocked";
    if (db && sqlite3_prepare_v2(db, q, -1, &s, 0) == SQLITE_OK)
        while (sqlite3_step(s) == SQLITE_ROW) {
            int grade = sqlite3_column_int(s, 0), n = sqlite3_column_int(s, 2);
            if (grade < 1 || grade > 4) continue;
            d.all += n;
            if (sqlite3_column_int(s, 1)) d.earned[grade] += n;
        }
    sqlite3_finalize(s);
    sqlite3_close(db);
    pthread_mutex_unlock(&trophyLock);
}
struct DashLoader { // in a thread: the trophy database can be large
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    int user = 0;
    DashData out;
    static void *work(void *arg) {
        DashLoader *l = (DashLoader *)arg;
        l->out = DashData();
        readStorage(l->out);
        readAllTrophies(l->out, l->user);
        l->out.ready = true;
        l->state = 2;
        return 0;
    }
    void request(int u) {
        user = u, state = 1;
        pthread_t t;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1 << 20);
        if (pthread_create(&t, &attr, work, this)) state = 0;
        else pthread_detach(t);
        pthread_attr_destroy(&attr);
    }
};

namespace ui {
// flat icons in a -1..1 square: 0 controller, 1 drive, 2 trophy cup, 3 lightning
static bool glyphShape(int kind, float x, float y) {
    if (kind == 0) {
        bool body = box(x, y + 0.12f, 0.72f, 0.36f, 0.3f) < 0 || hypotf(fabsf(x) - 0.62f, y - 0.2f) < 0.36f;
        bool cross = box(x + 0.48f, y + 0.12f, 0.19f, 0.06f, 0.02f) < 0 || box(x + 0.48f, y + 0.12f, 0.06f, 0.19f, 0.02f) < 0;
        bool keys = hypotf(x - 0.36f, y + 0.12f) < 0.07f || hypotf(x - 0.6f, y + 0.12f) < 0.07f ||
                    hypotf(x - 0.48f, y + 0.25f) < 0.07f || hypotf(x - 0.48f, y - 0.01f) < 0.07f;
        return body && !cross && !keys && box(x, y + 0.3f, 0.22f, 0.11f, 0.04f) > 0;
    }
    if (kind == 1) return box(x, y, 0.92f, 0.64f, 0.18f) < 0 && !(fabsf(y - 0.12f) < 0.06f) && hypotf(x - 0.55f, y - 0.39f) > 0.11f;
    if (kind == 2) {
        bool bowl = fabsf(x) < 0.5f && y > -0.85f && (y < -0.3f || x * x / 0.25f + (y + 0.3f) * (y + 0.3f) / 0.33f < 1);
        float ear = hypotf(fabsf(x) - 0.52f, y + 0.46f);
        bool ears = fabsf(x) >= 0.45f && ear > 0.19f && ear < 0.33f;
        return bowl || ears || box(x, y - 0.45f, 0.09f, 0.22f, 0.02f) < 0 || box(x, y - 0.73f, 0.4f, 0.13f, 0.06f) < 0;
    }
    // lightning: two slanted triangles
    bool top = y >= -1 && y <= 0.12f && x <= 0.35f - (y + 1) * 0.35f && x >= 0.15f - (y + 1) * 0.55f;
    bool low = y >= -0.12f && y <= 1 && x >= -0.35f + (1 - y) * 0.35f && x <= -0.15f + (1 - y) * 0.55f;
    return top || low;
}
static void symbol(uint32_t *fb, int kind, int x, int y, int size, uint32_t c, int a) {
    static std::map<int, std::vector<uint8_t>> cache;
    std::vector<uint8_t> &m = cache[kind * 1000 + size];
    if (m.empty()) {
        m.resize(size * size);
        for (int j = 0; j < size; j++)
            for (int i = 0; i < size; i++) {
                int hits = 0;
                for (int s = 0; s < 16; s++)
                    hits += glyphShape(kind, (i + (s % 4) / 4.f + 0.125f) * 2 / size - 1, (j + (s / 4) / 4.f + 0.125f) * 2 / size - 1);
                m[j * size + i] = hits * 255 / 16;
            }
    }
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++)
            if (m[j * size + i]) put(fb, x + i, y + j, c, m[j * size + i] * a / 255);
}
// a circle that fills clockwise from the top
static void ring(uint32_t *fb, int cx, int cy, int r, int thick, int percent, uint32_t c, int a) {
    for (int j = -r - 1; j <= r + 1; j++)
        for (int i = -r - 1; i <= r + 1; i++) {
            float d = hypotf(i, j);
            int cov = cover(fabsf(d - (r - thick / 2.f)) - thick / 2.f);
            if (!cov) continue;
            float turn = atan2f(i, -j) / 6.2831853f;
            if (turn < 0) turn += 1;
            bool on = turn * 100 < percent;
            put(fb, cx + i, cy + j, on ? c : 0xffffff, cov * (on ? a : a / 7) / 255);
        }
}
static std::string gigabytes(uint64_t bytes) {
    char s[32];
    snprintf(s, sizeof(s), tr("%.1f GB", "%.1f ГБ"), bytes / 1073741824.0);
    return s;
}
static void textRight(uint32_t *fb, FT_Face f, int size, int right, int y, const std::string &s, uint32_t c, int a) {
    text(fb, f, size, right - width(f, size, s), y, s, c, a);
}
// e: 0 hidden below the screen, 1 in place
static void drawDash(uint32_t *fb, FT_Face f, const DashData &d, float e) {
    int a = (int)(255 * e), y = 500 + (int)((1 - e) * 600);
    const int w = 560, h = 500;
    auto card = [&](int i, int icon, const char *title) {
        int x = 96 + i * (w + 24);
        rrect(fb, x, y, w, h, 28, 0x0b0f1c, a * 215 / 255);
        symbol(fb, icon, x + 32, y + 28, 40, 0xffffff, a);
        text(fb, f, 30, x + 88, y + 60, title, 0xffffff, a);
        return x;
    };
    // DualShock
    int x = card(0, 0, "DUALSHOCK 4");
    const Battery &b = d.pad;
    int cx = x + w / 2, cy = y + 230;
    uint32_t color = !b.known ? 0x808898 : b.level <= 20 && b.state == 0 ? 0xe74c3c : 0x2ecc71;
    ring(fb, cx, cy, 130, 14, b.known ? b.level : 0, color, a);
    symbol(fb, 0, cx - 60, cy - 80, 120, 0xffffff, a);
    centered(fb, f, 48, cx, cy + 82, b.known ? std::to_string(b.level) + "%" : "—", 0xffffff, a);
    const char *state = !b.known ? tr("Charge is unknown", "Заряд не определён")
                        : b.state == 1 ? tr("Charging", "Заряжается")
                        : b.state == 2 ? tr("Fully charged", "Полностью заряжен") : tr("Not charging", "Не заряжается");
    int sw = width(f, 30, state) + (b.known && b.state == 1 ? 42 : 0), sx = cx - sw / 2;
    if (b.known && b.state == 1) symbol(fb, 3, sx, y + 392, 34, 0xf2c14e, a), sx += 42;
    text(fb, f, 30, sx, y + 420, state, 0xffffff, a);
    if (!b.known && b.error) {
        char code[32];
        snprintf(code, sizeof(code), tr("code 0x%X", "код 0x%X"), (unsigned)b.error);
        centered(fb, f, 24, cx, y + 460, code, 0xffffff, a * 120 / 255);
    }
    // storage
    x = card(1, 1, tr("PS4 storage", "Память PS4"));
    if (!d.ready) centered(fb, f, 30, x + w / 2, y + 260, "...", 0xffffff, a);
    else if (!d.total) centered(fb, f, 28, x + w / 2, y + 260, tr("Not available", "Нет данных"), 0xffffff, a * 170 / 255);
    else {
        uint64_t used = d.total - d.free;
        text(fb, f, 72, x + 32, y + 170, gigabytes(d.free), 0xffffff, a);
        text(fb, f, 26, x + 34, y + 212, tr("free", "свободно"), 0xffffff, a * 150 / 255);
        int bar = (int)((w - 64) * (double)used / d.total);
        rrect(fb, x + 32, y + 250, w - 64, 18, 9, 0x5a6275, a);
        rrect(fb, x + 32, y + 250, bar < 18 ? 18 : bar, 18, 9, 0x4a9bf0, a);
        const char *label[3] = {tr("Total", "Всего"), tr("Used", "Занято"), tr("Free", "Свободно")};
        const uint64_t value[3] = {d.total, used, d.free};
        const uint32_t dot[3] = {0xffffff, 0x4a9bf0, 0x5a6275};
        for (int i = 0; i < 3; i++) {
            int ry = y + 330 + i * 60;
            rrect(fb, x + 34, ry - 18, 16, 16, 8, dot[i], a);
            text(fb, f, 30, x + 68, ry, label[i], 0xffffff, a * 190 / 255);
            textRight(fb, f, 30, x + w - 32, ry, gigabytes(value[i]), 0xffffff, a);
        }
    }
    // trophies
    x = card(2, 2, tr("Trophies", "Трофеи"));
    if (!d.ready) return (void)centered(fb, f, 30, x + w / 2, y + 260, "...", 0xffffff, a);
    int done = d.earned[1] + d.earned[2] + d.earned[3] + d.earned[4];
    textRight(fb, f, 30, x + w - 32, y + 60, std::string(tr("Total: ", "Всего: ")) + std::to_string(done), 0xffffff, a);
    text(fb, f, 72, x + 32, y + 170, std::to_string(done), 0xffffff, a);
    text(fb, f, 26, x + 34, y + 212, std::string(tr("earned out of ", "получено из ")) + std::to_string(d.all), 0xffffff, a * 150 / 255);
    int bar = d.all ? (w - 64) * done / d.all : 0;
    rrect(fb, x + 32, y + 250, w - 64, 18, 9, 0x5a6275, a);
    if (done) rrect(fb, x + 32, y + 250, bar < 18 ? 18 : bar, 18, 9, 0x2ecc71, a);
    const char *grade[4] = {tr("Platinum", "Платина"), tr("Gold", "Золото"), tr("Silver", "Серебро"), tr("Bronze", "Бронза")};
    const uint32_t tint[4] = {0xaecbfa, 0xf2c14e, 0xd4d8e0, 0xd08a54};
    for (int i = 0; i < 4; i++) {
        int mid = x + 32 + (w - 64) * (2 * i + 1) / 8;
        symbol(fb, 2, mid - 36, y + 296, 72, tint[i], a);
        centered(fb, f, 40, mid, y + 420, std::to_string(d.earned[i + 1]), 0xffffff, a);
        centered(fb, f, 24, mid, y + 460, grade[i], 0xffffff, a * 150 / 255);
    }
}
}
