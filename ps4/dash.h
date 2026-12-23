// Widgets under the home screen: trophies, controller, console storage
#pragma once
#include "details.h"

struct Totals { int got[5] = {0}; int earned = 0, all = 0; uint64_t disk = 0, free = 0; };

static void diskSpace(Totals &t) { // statfs (syscall 396, FreeBSD 9 layout): needs the jailbreak
    static uint64_t buf[512];
    long r;
    unsigned char failed;
    asm volatile("syscall; setc %1" : "=a"(r), "=q"(failed) : "a"(396L), "D"("/user"), "S"(buf)
                 : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory");
    if (failed || (uint32_t)buf[0] != 0x20030518) return; // unknown structure: show nothing
    uint64_t block = buf[2];
    t.disk = buf[4] * block;
    t.free = (int64_t)buf[6] > 0 ? buf[6] * block : 0;
}
static void trophyTotals(Totals &t, int user) { // every trophy set of this user
    pthread_mutex_lock(&trophyLock);
    sqlite3 *db = openTrophyDb(user);
    sqlite3_stmt *s = 0;
    if (db && sqlite3_prepare_v2(db, "SELECT grade, unlocked FROM tbl_trophy_flag WHERE title_id IN "
                                     "(SELECT id FROM tbl_trophy_title WHERE status = 0)", -1, &s, 0) == SQLITE_OK)
        while (sqlite3_step(s) == SQLITE_ROW) {
            int grade = sqlite3_column_int(s, 0);
            if (grade < 1 || grade > 4) continue;
            t.all++;
            if (sqlite3_column_int(s, 1)) t.earned++, t.got[grade]++;
        }
    sqlite3_finalize(s);
    sqlite3_close(db);
    pthread_mutex_unlock(&trophyLock);
}
struct TotalsLoader { // same idea as DetailsLoader: never stall the animation
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    int user = 0;
    Totals out;
    static void *work(void *arg) {
        TotalsLoader *l = (TotalsLoader *)arg;
        l->out = Totals();
        diskSpace(l->out);
        trophyTotals(l->out, l->user);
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
// icons drawn from shapes, (x, y) is the centre
static void cupIcon(uint32_t *fb, int x, int y, uint32_t c) {
    using namespace ui;
    for (int j = -20; j <= 20; j++)
        for (int i = -22; i <= 22; i++) {
            float px = i, py = j;
            float bowl = py < -2 ? box(px, py + 10, 12, 9, 1) : fmaxf(hypotf(px, py + 2) - 12, -py - 2);
            float ears = fmaxf(fabsf(hypotf(fabsf(px) - 12, py + 10) - 6) - 1.8f, 12 - fabsf(px));
            float d = fminf(fminf(bowl, ears), fminf(box(px, py - 13, 3, 5, 0), box(px, py - 18, 9, 2.5f, 1)));
            put(fb, x + i, y + j, c, cover(d));
        }
}
static void padIcon(uint32_t *fb, int x, int y) {
    using namespace ui;
    for (int j = -24; j <= 24; j++)
        for (int i = -34; i <= 34; i++) {
            float px = i, py = j;
            float d = fminf(box(px, py + 5, 27, 13, 11), hypotf(fabsf(px) - 19, py - 6) - 10.5f);
            float holes = fminf(fminf(box(px + 15, py + 5, 7, 2.2f, 1), box(px + 15, py + 5, 2.2f, 7, 1)),
                                fminf(hypotf(px - 10, py + 3) - 3, hypotf(px - 19, py + 8) - 3));
            put(fb, x + i, y + j, 0xffffff, cover(fmaxf(d, -holes)));
        }
}
static void diskIcon(uint32_t *fb, int x, int y) {
    using namespace ui;
    for (int j = -16; j <= 16; j++)
        for (int i = -16; i <= 16; i++) {
            int top = 0;
            for (int k = 0; k < 3; k++) { // three stacked discs
                float px = i / 13.f, py = (j + 9 - k * 9) / 4.5f;
                int a = cover((hypotf(px, py) - 1) * 4.5f);
                if (a > top) top = a;
            }
            put(fb, x + i, y + j, 0xffffff, top);
        }
}
static std::string gigabytes(uint64_t bytes) {
    char s[32];
    snprintf(s, sizeof(s), tr("%.1f GB", "%.1f ГБ"), bytes / 1073741824.0);
    return s;
}
// t: 0 = hidden below the screen, 1 = in place
static void drawDash(uint32_t *fb, FT_Face f, const Totals &d, bool ready, bool connected, float t) {
    using namespace ui;
    float e = t * t * (3 - 2 * t);
    int y = 560 + (int)((1 - e) * (H - 560)), a = (int)(255 * e);
    for (int i = 0; i < 3; i++) rrect(fb, 96 + i * 584, y, 560, 340, 28, 0x0d1220, a * 225 / 255);
    // trophies
    cupIcon(fb, 144, y + 52, 0xffffff);
    text(fb, f, 32, 184, y + 63, tr("Trophies", "Трофеи"), 0xffffff, a);
    if (!ready) text(fb, f, 26, 128, y + 140, tr("Loading...", "Загрузка..."), 0xffffff, a * 2 / 3);
    else {
        std::string total = std::string(tr("Total: ", "Всего: ")) + std::to_string(d.earned);
        text(fb, f, 32, 624 - width(f, 32, total), y + 63, total, 0xffffff, a);
        std::string of = std::string(tr("earned out of ", "получено из ")) + std::to_string(d.all);
        text(fb, f, 24, 128, y + 120, of, 0xffffff, a * 2 / 3);
        rrect(fb, 128, y + 140, 496, 8, 4, 0xffffff, a / 5);
        if (d.earned) rrect(fb, 128, y + 140, d.earned * 496 / d.all < 8 ? 8 : d.earned * 496 / d.all, 8, 4, 0xffffff, a);
        const uint32_t color[5] = {0, 0xaecbfa, 0xf2c14e, 0xc8ccd4, 0xc57b46};
        const char *name[5] = {"", tr("Platinum", "Платина"), tr("Gold", "Золото"), tr("Silver", "Серебро"), tr("Bronze", "Бронза")};
        for (int i = 1; i < 5; i++) {
            int cx = 190 + (i - 1) * 124;
            if (e > 0.99f) cupIcon(fb, cx, y + 196, color[i]);
            centered(fb, f, 34, cx, y + 264, std::to_string(d.got[i]), 0xffffff, a);
            centered(fb, f, 22, cx, y + 304, name[i], 0xffffff, a * 2 / 3);
        }
    }
    // controller
    padIcon(fb, 728, y + 52);
    text(fb, f, 32, 776, y + 63, "DualShock 4", 0xffffff, a);
    for (int j = -62; j <= 62; j++) // ring
        for (int i = -62; i <= 62; i++)
            put(fb, 784 + i, y + 180 + j, connected ? 0x2ecc71 : 0x808898, cover(fabsf(hypotf(i, j) - 56) - 4) * a / 255);
    if (e > 0.99f) padIcon(fb, 784, y + 182);
    text(fb, f, 30, 870, y + 160, connected ? tr("Connected", "Подключён") : tr("Disconnected", "Отключён"), 0xffffff, a);
    text(fb, f, 24, 870, y + 200, tr("Battery: no data", "Заряд: нет данных"), 0xffffff, a * 2 / 3);
    text(fb, f, 22, 712, y + 282, tr("The PS4 does not give apps the charge.", "PS4 не передаёт заряд приложениям."), 0xffffff, a / 2);
    text(fb, f, 22, 712, y + 312, tr("Hold the PS button to see it.", "Его видно, если удержать кнопку PS."), 0xffffff, a / 2);
    // storage
    diskIcon(fb, 1312, y + 52);
    text(fb, f, 32, 1344, y + 63, tr("Console storage", "Память консоли"), 0xffffff, a);
    if (!ready || !d.disk) {
        text(fb, f, 26, 1296, y + 140, ready ? tr("Not available", "Недоступно") : tr("Loading...", "Загрузка..."), 0xffffff, a * 2 / 3);
        return;
    }
    uint64_t used = d.disk > d.free ? d.disk - d.free : 0;
    const std::string label[3] = {tr("Total", "Всего"), tr("Used", "Занято"), tr("Free", "Свободно")};
    const uint64_t value[3] = {d.disk, used, d.free};
    for (int i = 0; i < 3; i++) {
        std::string v = gigabytes(value[i]);
        text(fb, f, 28, 1296, y + 130 + i * 56, label[i], 0xffffff, a * 2 / 3);
        text(fb, f, 30, 1792 - width(f, 30, v), y + 130 + i * 56, v, 0xffffff, a);
    }
    rrect(fb, 1296, y + 292, 496, 14, 7, 0xffffff, a / 5);
    int bar = (int)(496.0 * used / d.disk);
    rrect(fb, 1296, y + 292, bar < 14 ? 14 : bar, 14, 7, 0x4d8dff, a);
}
