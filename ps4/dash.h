// Widgets under the home screen: trophies, controller, console storage
#pragma once
#include "details.h"

struct TrophySet { // one game in the trophy database
    int id = 0;
    std::string np, name, game, last; // game: id of the installed title, "" if it is not installed
    std::vector<Trophy> trophies;
    int got[5] = {0}, earned = 0;
};
struct Totals {
    int got[5] = {0};
    int earned = 0, all = 0;
    uint64_t disk = 0, free = 0;
    std::vector<TrophySet> sets; // last earned first
};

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
static void trophyTotals(Totals &t, int user, const std::vector<std::pair<std::string, std::string>> &installed) {
    pthread_mutex_lock(&trophyLock);
    sqlite3 *db = openTrophyDb(user);
    sqlite3_stmt *s = 0;
    std::map<int, TrophySet> sets;
    if (db && sqlite3_prepare_v2(db, "SELECT id, trophy_title_id, title FROM tbl_trophy_title WHERE status = 0", -1, &s, 0) == SQLITE_OK)
        while (sqlite3_step(s) == SQLITE_ROW) {
            TrophySet &set = sets[sqlite3_column_int(s, 0)];
            set.id = sqlite3_column_int(s, 0), set.np = column(s, 1).substr(0, 12), set.name = column(s, 2);
        }
    sqlite3_finalize(s);
    if (db)
        readTrophies(db, -1, [&](int id, const Trophy &tr_, const std::string &raw) {
            auto found = sets.find(id);
            if (found == sets.end()) return;
            TrophySet &set = found->second;
            set.trophies.push_back(tr_);
            t.all++;
            if (tr_.unlocked) set.earned++, set.got[tr_.grade]++, t.earned++, t.got[tr_.grade]++;
            if (raw > set.last) set.last = raw;
        });
    pthread_mutex_unlock(&trophyLock);
    for (auto &g : installed) { // to show the game's own icon
        std::string np = commId(g.first);
        for (auto &p : sets)
            if (p.second.game.empty() && (np.empty() ? !strcasecmp(p.second.name.c_str(), g.second.c_str()) : p.second.np == np))
                p.second.game = g.first;
    }
    for (auto &p : sets)
        if (!p.second.trophies.empty()) t.sets.push_back(p.second);
    std::stable_sort(t.sets.begin(), t.sets.end(), [](const TrophySet &a, const TrophySet &b) {
        return a.last != b.last ? a.last > b.last : a.name < b.name;
    });
}
struct TotalsLoader { // same idea as DetailsLoader: never stall the animation
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    int user = 0;
    std::vector<std::pair<std::string, std::string>> installed; // id, name
    Totals out;
    static void *work(void *arg) {
        TotalsLoader *l = (TotalsLoader *)arg;
        l->out = Totals();
        diskSpace(l->out);
        trophyTotals(l->out, l->user, l->installed);
        l->state = 2;
        return 0;
    }
    void request(int u, const std::vector<ui::Game> &all) {
        user = u, state = 1, installed.clear();
        for (auto &g : all) installed.push_back({g.id, g.name});
        pthread_t t;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1 << 20);
        if (pthread_create(&t, &attr, work, this)) state = 0;
        else pthread_detach(t);
        pthread_attr_destroy(&attr);
    }
};
// all games with trophies, 7 rows on screen
static void drawLibrary(uint32_t *fb, FT_Face f, const uint32_t *base, const Totals &d, const std::vector<ui::Game> &all, int row, int top) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    art::draw(fb, art::CUP, 90, 56, 80, 255);
    text(fb, f, 48, 190, 114, tr("Trophies", "Трофеи"), 0xffffff, 255);
    std::string sum = std::string(tr("Earned: ", "Получено: ")) + std::to_string(d.earned) + " / " + std::to_string(d.all);
    text(fb, f, 30, 1824 - width(f, 30, sum), 110, sum, 0xffffff, 180);
    rrect(fb, 96, 160, 1728, 810, 28, 0x000000, 130);
    if (d.sets.empty()) text(fb, f, 34, 140, 250, tr("No trophies yet", "Трофеев пока нет"), 0xffffff, 220);
    for (int i = top; i < (int)d.sets.size() && i < top + 7; i++) {
        const TrophySet &s = d.sets[i];
        int y = 176 + (i - top) * 112, total = s.trophies.size();
        if (i == row) rrect(fb, 112, y, 1696, 106, 20, 0xffffff, 50);
        const uint32_t *icon = 0;
        for (auto &g : all)
            if (g.id == s.game) icon = g.icon;
        if (icon) tile(fb, 132, y + 13, 80, 14, icon);
        else {
            rrect(fb, 132, y + 13, 80, 80, 14, 0x46557a, 255);
            art::draw(fb, art::CUP, 142, y + 23, 60, 255);
        }
        text(fb, f, 32, 236, y + 46, clip(s.name, 44), 0xffffff, 255);
        std::string count = std::to_string(s.earned) + " / " + std::to_string(total) + "   " + std::to_string(s.earned * 100 / total) + "%";
        text(fb, f, 24, 236, y + 84, count, 0xffffff, 160);
        rrect(fb, 500, y + 72, 420, 8, 4, 0xffffff, 50);
        if (s.earned) rrect(fb, 500, y + 72, s.earned * 420 / total < 8 ? 8 : s.earned * 420 / total, 8, 4, 0x2ecc71, 255);
        for (int k = 1; k < 5; k++) {
            int x = 1140 + (k - 1) * 165;
            art::draw(fb, k, x, y + 21, 64, 255);
            text(fb, f, 32, x + 74, y + 65, std::to_string(s.got[k]), 0xffffff, 255);
        }
    }
    int x = icon(fb, f, 2, 96, 996);
    x = text(fb, f, 28, x, 1028, tr("Open", "Открыть"), 0xffffff, 220) + 48;
    x = icon(fb, f, 6, x, 996);
    text(fb, f, 28, x, 1028, tr("Back", "Назад"), 0xffffff, 220);
}
// icons drawn from shapes, (x, y) is the centre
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
static void drawDash(uint32_t *fb, FT_Face f, const Totals &d, bool ready, int pads, float t) {
    using namespace ui;
    float e = t * t * (3 - 2 * t);
    int y = 560 + (int)((1 - e) * (H - 560)), a = (int)(255 * e);
    for (int i = 0; i < 3; i++) rrect(fb, 96 + i * 584, y, 560, 340, 28, 0x000000, a * 130 / 255);
    // trophies: the card that can be opened, so it carries the selection
    rrect(fb, 92, y - 4, 568, 348, 32, 0xffffff, a);
    rrect(fb, 96, y, 560, 340, 28, 0x000000, a * 130 / 255);
    art::draw(fb, art::CUP, 122, y + 30, 46, a);
    text(fb, f, 32, 184, y + 63, tr("Trophies", "Трофеи"), 0xffffff, a);
    if (!ready) text(fb, f, 26, 128, y + 140, tr("Loading...", "Загрузка..."), 0xffffff, a * 2 / 3);
    else {
        std::string total = std::string(tr("Total: ", "Всего: ")) + std::to_string(d.earned);
        text(fb, f, 32, 624 - width(f, 32, total), y + 63, total, 0xffffff, a);
        std::string of = std::string(tr("earned out of ", "получено из ")) + std::to_string(d.all);
        text(fb, f, 24, 128, y + 120, of, 0xffffff, a * 2 / 3);
        rrect(fb, 128, y + 140, 496, 8, 4, 0xffffff, a / 5);
        if (d.earned) rrect(fb, 128, y + 140, d.earned * 496 / d.all < 8 ? 8 : d.earned * 496 / d.all, 8, 4, 0xffffff, a);
        const char *name[5] = {"", tr("Platinum", "Платина"), tr("Gold", "Золото"), tr("Silver", "Серебро"), tr("Bronze", "Бронза")};
        for (int i = 1; i < 5; i++) {
            int cx = 190 + (i - 1) * 124;
            art::draw(fb, i, cx - 36, y + 160, 72, a);
            centered(fb, f, 34, cx, y + 264, std::to_string(d.got[i]), 0xffffff, a);
            centered(fb, f, 22, cx, y + 304, name[i], 0xffffff, a * 2 / 3);
        }
    }
    // controllers, one line each
    padIcon(fb, 728, y + 52);
    text(fb, f, 32, 776, y + 63, "DualShock 4", 0xffffff, a);
    std::string number = std::to_string(pads) + " / 4";
    text(fb, f, 32, 1208 - width(f, 32, number), y + 63, number, 0xffffff, a);
    for (int i = 0; i < 4; i++) {
        const bool on = i < pads;
        const int line = y + 120 + i * 46;
        batt::icon(fb, line - 8, i < 2 ? i : -1, on, a);
        if (i < 2 && on) { // the first two show their charge
            batt::bar(fb, line - 8, i, a);
            continue;
        }
        const std::string state = std::string(tr("Controller ", "Геймпад ")) + std::to_string(i + 1) + " \xc2\xb7 " +
                                  (on ? tr("Connected", "Подключён") : tr("Not connected", "Не подключён"));
        text(fb, f, 22, 764, line, state, 0xffffff, on ? a : a / 2);
    }
    text(fb, f, 22, 712, y + 312, tr("Charge: hold the PS button.", "Заряд: удерживайте кнопку PS."), 0xffffff, a / 2);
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
// the strip under the three cards: time spent in the selected title
static void drawPlayTime(uint32_t *fb, FT_Face f, const std::string &name, long long seconds, bool counting, float t) {
    using namespace ui;
    float e = t * t * (3 - 2 * t);
    int y = 920 + (int)((1 - e) * (H - 560)), a = (int)(255 * e);
    rrect(fb, 96, y, 1728, 120, 28, 0x000000, a * 130 / 255);
    text(fb, f, 32, 128, y + 50, tr("Play time", "Игровое время"), 0xffffff, a);
    std::string line = name.empty() ? std::string(tr("Select a game", "Выберите игру")) : clip(name, 60);
    text(fb, f, 24, 128, y + 92, line, 0xffffff, a * 2 / 3);
    if (!name.empty()) {
        std::string value;
        if (!seconds) value = tr("no data yet", "пока нет данных");
        else if (seconds < 60) value = tr("less than a minute", "меньше минуты");
        else if (seconds < 3600) value = std::to_string(seconds / 60) + tr(" min", " мин");
        else value = std::to_string(seconds / 3600) + tr(" h ", " ч ") + std::to_string(seconds / 60 % 60) + tr(" min", " мин");
        text(fb, f, 40, 1792 - width(f, 40, value), y + 62, value, 0xffffff, a);
    }
    if (!counting) {
        std::string off = tr("Not counted: Pin main menu is off", "Не считается: фиксация главного меню выключена");
        text(fb, f, 22, 1792 - width(f, 22, off), y + 100, off, 0xffffff, a / 2);
    }
}
