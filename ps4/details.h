// PS5-style page for one app: information and trophies (read-only)
#pragma once
#include <fcntl.h>
#include <strings.h>
#include <atomic>
#include <sqlite3.h>
#include <pthread.h>
#include "art.h"
#include "clock.h"

struct Trophy { std::string name, text; int grade; bool unlocked; std::string when; };
struct Details {
    std::vector<std::pair<std::string, std::string>> info;
    std::vector<Trophy> trophies;
    int last = -1;       // index of the trophy earned last
    std::string lastRaw; // its UTC time
};
static uint64_t fileSize(const std::string &path) { // lseek: the SDK's struct stat does not match the PS4 kernel
    int f = open(path.c_str(), O_RDONLY);
    if (f < 0) return 0;
    off_t n = lseek(f, 0, SEEK_END);
    close(f);
    return n > 0 ? n : 0;
}
static std::string commId(const std::string &id) { // trophy set id from npbind.dat
    for (const char *dir : {"/system_data/priv/appmeta/", "/user/appmeta/"}) {
        FILE *f = fopen((dir + id + "/npbind.dat").c_str(), "rb");
        if (!f) continue;
        char b[4096];
        size_t n = fread(b, 1, sizeof(b), f);
        fclose(f);
        for (size_t i = 0; i + 12 <= n; i++)
            if (!memcmp(b + i, "NPWR", 4)) return std::string(b + i, 12);
    }
    return "";
}
static std::string column(sqlite3_stmt *s, int i) {
    const unsigned char *t = sqlite3_column_text(s, i);
    return t ? (const char *)t : "";
}
static pthread_mutex_t trophyLock = PTHREAD_MUTEX_INITIALIZER; // SQLite is built single-threaded
static std::atomic<int> trophyGen{1}; // raised when the trophies may have changed
// in-memory copy of the trophy database, never writes to the file
static sqlite3 *readTrophyDb(int user) {
    char path[128];
    snprintf(path, sizeof(path), "/user/home/%08x/trophy/db/trophy_local.db", user);
    uint64_t size = fileSize(path);
    unsigned char *data = size > 20 ? (unsigned char *)sqlite3_malloc64(size) : 0;
    FILE *f = data ? fopen(path, "rb") : 0;
    bool ok = f && fread(data, 1, size, f) == size;
    if (f) fclose(f);
    if (!ok) return sqlite3_free(data), nullptr;
    data[18] = data[19] = 1;
    sqlite3 *db = 0;
    sqlite3_open(":memory:", &db);
    if (sqlite3_deserialize(db, "main", data, size, size, SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) != SQLITE_OK)
        return sqlite3_close(db), nullptr;
    return db;
}
// kept until the trophies may have changed; the caller holds trophyLock and does not close it
static sqlite3 *openTrophyDb(int user) {
    static sqlite3 *db = 0;
    static int gen = 0, owner = 0;
    const int now = trophyGen;
    if (db && gen == now && owner == user) return db;
    sqlite3_close(db);
    db = readTrophyDb(user), gen = now, owner = user;
    return db;
}
// same tables and columns as Apollo Save Tool reads; the callback gets every trophy of one set (or of all, set < 0)
template <class F> static void readTrophies(sqlite3 *db, int set, F add) {
    sqlite3_stmt *s = 0;
    char q[224];
    bool dated = false;
    for (const char *column : {"time_unlocked", "''"}) { // an older table without the date still lists
        snprintf(q, sizeof(q), "SELECT title_id, title, description, grade, unlocked, %s FROM tbl_trophy_flag "
                               "WHERE grade BETWEEN 1 AND 4 AND (%d < 0 OR title_id = %d)", column, set, set);
        if ((dated = sqlite3_prepare_v2(db, q, -1, &s, 0) == SQLITE_OK)) break;
    }
    while (dated && sqlite3_step(s) == SQLITE_ROW) {
        bool unlocked = sqlite3_column_int(s, 4) != 0;
        std::string raw = unlocked ? column(s, 5) : "";
        add(sqlite3_column_int(s, 0), Trophy{column(s, 1), column(s, 2), sqlite3_column_int(s, 3), unlocked, localStamp(raw)}, raw);
    }
    sqlite3_finalize(s);
}
static void loadTrophies(Details &d, const ui::Game &g, int user) {
    sqlite3 *db = openTrophyDb(user);
    sqlite3_stmt *s = 0;
    if (db) {
        std::string np = commId(g.id);
        int set = -1;
        if (sqlite3_prepare_v2(db, "SELECT id, trophy_title_id, title FROM tbl_trophy_title WHERE status = 0", -1, &s, 0) == SQLITE_OK)
            while (sqlite3_step(s) == SQLITE_ROW)
                if (np.empty() ? !strcasecmp(column(s, 2).c_str(), g.name.c_str()) : !column(s, 1).compare(0, 12, np))
                    set = sqlite3_column_int(s, 0);
        sqlite3_finalize(s);
        if (set >= 0) readTrophies(db, set, [&](int, const Trophy &t, const std::string &raw) {
            if (t.unlocked && (d.last < 0 || raw > d.lastRaw)) d.last = d.trophies.size(), d.lastRaw = raw;
            d.trophies.push_back(t);
        });
    }
}
static Details loadDetails(const ui::Game &g, int user) {
    Details d;
    bool ext = g.meta.find("external") != std::string::npos;
    std::string root = ext ? "/mnt/ext0/user/" : "/user/", sfo = g.meta + "/param.sfo";
    uint64_t bytes = fileSize(root + "app/" + g.id + "/app.pkg") + fileSize(root + "patch/" + g.id + "/patch.pkg");
    char size[32];
    snprintf(size, sizeof(size), bytes >> 30 ? tr("%.1f GB", "%.1f ГБ") : tr("%.0f MB", "%.0f МБ"), bytes >> 30 ? bytes / 1073741824.0 : bytes / 1048576.0);
    d.info = {{tr("Title ID", "ID игры"), g.id}, {tr("Version", "Версия"), sfoGet(sfo, "APP_VER")},
              {tr("Size", "Размер"), bytes >> 20 ? size : tr("unknown (disc?)", "неизвестно (диск?)")},
              {tr("Storage", "Хранилище"), ext ? tr("External", "Внешнее") : tr("Internal", "Внутреннее")},
              {tr("Category", "Категория"), sfoGet(sfo, "CATEGORY")}, {"Content ID", sfoGet(sfo, "CONTENT_ID")}};
    pthread_mutex_lock(&trophyLock);
    loadTrophies(d, g, user);
    pthread_mutex_unlock(&trophyLock);
    return d;
}
// mode 1: information only, mode 2: trophies only
static void drawDetails(uint32_t *fb, FT_Face f, const uint32_t *base, const ui::Game &g, const Details &d, int scroll, int mode,
                        bool loading = false) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    tile(fb, 96, 80, 220, 32, g.icon);
    webOn(fb, 96, 80, 220);
    text(fb, f, 60, 352, 180, clip(g.name, 48), 0xffffff, 255);
    text(fb, f, 28, 354, 232, g.id, 0xffffff, 160);
    rrect(fb, 96, 340, 1728, 660, 28, 0x000000, 130);
    if (loading) return (void)text(fb, f, 34, 140, 420, tr("Loading...", "Загрузка..."), 0xffffff, 220);
    if (mode == 1) {
        for (int i = 0; i < (int)d.info.size(); i++) { // two columns
            int x = 144 + i / 3 * 800, y = 420 + i % 3 * 190;
            text(fb, f, 26, x, y, d.info[i].first, 0xffffff, 140);
            text(fb, f, i == 5 ? 28 : 40, x, y + 54, d.info[i].second, 0xffffff, 255);
        }
        return;
    }
    int total = d.trophies.size(), done = 0, got[5] = {0};
    for (auto &t : d.trophies)
        if (t.unlocked) done++, got[t.grade > 0 && t.grade < 5 ? t.grade : 0]++;
    if (!total) return (void)text(fb, f, 34, 140, 420, tr("No trophies found for this app", "Трофеи для этого приложения не найдены"), 0xffffff, 220);
    char head[96];
    snprintf(head, sizeof(head), "%s  %d / %d   %d%%", tr("Trophies", "Трофеи"), done, total, done * 100 / total);
    text(fb, f, 36, 140, 405, head, 0xffffff, 255);
    for (int i = 1; i < 5; i++) {
        art::draw(fb, i, 1394 + (i - 1) * 100, 368, 44, 255);
        text(fb, f, 28, 1440 + (i - 1) * 100, 402, std::to_string(got[i]), 0xffffff, 255);
    }
    rrect(fb, 140, 432, 1640, 8, 4, 0xffffff, 60);
    if (done) rrect(fb, 140, 432, 1640 * done / total < 8 ? 8 : 1640 * done / total, 8, 4, 0xffffff, 255);
    for (int i = 0; i < 6 && scroll + i < total; i++) {
        const Trophy &t = d.trophies[scroll + i];
        int y = 462 + i * 86, a = t.unlocked ? 255 : 120;
        art::draw(fb, t.grade, 136, y + 6, 68, t.unlocked ? 255 : 80);
        text(fb, f, 30, 224, y + 34, clip(t.name, 80), 0xffffff, a);
        text(fb, f, 22, 224, y + 66, clip(t.text, 100), 0xffffff, a * 3 / 4);
        if (!t.unlocked) continue;
        std::string got = tr("Earned", "Получен"), when = t.when.empty() ? tr("date unknown", "дата неизвестна") : t.when;
        text(fb, f, 24, 1780 - width(f, 24, got), y + 34, got, 0x2ecc71, 255);
        text(fb, f, 22, 1780 - width(f, 22, when), y + 66, when, 0xffffff, 180);
    }
}
static void cardText(const Details &d, std::string &info, std::string &trophies, int &percent) {
    info = tr("Version ", "Версия ") + d.info[1].second + "   " + d.info[2].second;
    int total = d.trophies.size(), done = 0;
    ui::TrophyCard &card = ui::trophyCard;
    card = ui::TrophyCard();
    card.cup = art::draw;
    for (auto &t : d.trophies)
        if (t.unlocked) done++, card.got[t.grade > 0 && t.grade < 5 ? t.grade : 0]++;
    if (d.last >= 0) {
        const Trophy &t = d.trophies[d.last];
        card.name = t.name, card.grade = t.grade;
        card.when = t.when.empty() ? tr("date unknown", "дата неизвестна") : std::string(tr("Earned ", "Получен ")) + t.when;
    }
    percent = total ? done * 100 / total : -1;
    trophies = total ? std::to_string(done) + " / " + std::to_string(total) + tr(" earned", " получено") : tr("No trophies", "Нет трофеев");
}
struct DetailsLoader { // reads details in a thread so the home screen never stalls
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    ui::Game game;
    int user = 0;
    Details out;
    static void *work(void *arg) {
        DetailsLoader *l = (DetailsLoader *)arg;
        l->out = loadDetails(l->game, l->user);
        l->state = 2;
        return 0;
    }
    int gen = 0; // trophyGen at the time of the request
    void request(const ui::Game &g, int u) {
        game = g, game.icon = 0, user = u, gen = trophyGen, state = 1;
        if (!spawn(work, this)) state = 0;
    }
};
