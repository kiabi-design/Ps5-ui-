// The PS4's own notifications, read from a copy of its database in memory. The database is never
// written: what is deleted in Orbita is only hidden here, the PS4 menu keeps it.
#pragma once
#include "notes.h"

#define SYS_NOTES "/system_data/priv/mms/notification.db"

namespace sysnotes {
static std::string database = SYS_NOTES;
static bool works = false; // the last read succeeded

// every "subject":"..." of the stored message, without the console's own button pictures
static std::string words(const char *s) {
    std::string out;
    for (const char *p = s ? strstr(s, "\"subject\":\"") : 0; p; p = strstr(p, "\"subject\":\"")) {
        std::string part;
        for (p += 11; *p && *p != '"'; p++) {
            unsigned c = (unsigned char)*p;
            if (c == '\\' && p[1]) {
                c = (unsigned char)*++p;
                if (c == 'n' || c == 't' || c == 'r') c = ' ';
                else if (c == 'u' && strlen(p) >= 5) {
                    c = strtoul(std::string(p + 1, 4).c_str(), 0, 16), p += 4;
                    if (c >= 0xd800 && c <= 0xf8ff) continue; // pictures and halves of pairs
                    if (c >= 0x800) part += (char)(0xe0 | c >> 12), part += (char)(0x80 | (c >> 6 & 63)), c = 0x80 | (c & 63);
                    else if (c >= 0x80) part += (char)(0xc0 | c >> 6), c = 0x80 | (c & 63);
                }
            } else if ((c == 0xee || (c == 0xef && (unsigned char)p[1] >= 0x80 && (unsigned char)p[1] <= 0xa3)) && p[1] && p[2]) {
                p += 2; // the same pictures stored as they are
                continue;
            }
            part += (char)c;
        }
        const size_t a = part.find_first_not_of(' '), b = part.find_last_not_of(' ');
        if (a == std::string::npos) continue;
        out += (out.empty() ? "" : " - ") + part.substr(a, b - a + 1);
    }
    return out;
}
static sqlite3 *copy(std::string &why) {
    // fileSize, not stat(): the SDK's struct stat does not match the PS4 kernel
    const uint64_t size = fileSize(database);
    if (size < 100 || size > 64 * 1024 * 1024) return why = size ? "size " + std::to_string(size) : "the file does not open", nullptr;
    unsigned char *data = (unsigned char *)sqlite3_malloc64(size);
    FILE *f = data ? fopen(database.c_str(), "rb") : 0;
    const bool ok = f && fread(data, 1, size, f) == size;
    if (f) fclose(f);
    if (!ok) return why = "the file cannot be read", sqlite3_free(data), nullptr;
    data[18] = data[19] = 1;
    sqlite3 *db = 0;
    sqlite3_open(":memory:", &db);
    if (sqlite3_deserialize(db, "main", data, size, size, SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) != SQLITE_OK)
        return why = "not a database", sqlite3_close(db), nullptr;
    return db;
}
// the newest 30 for this user or for everyone; false when they cannot be read ("why" says so)
static bool read(int user, std::vector<notes::Note> &out, std::string &why) {
    sqlite3 *db = copy(why);
    if (!db) return false;
    sqlite3_stmt *q = 0;
    const bool ok = sqlite3_prepare_v2(db, "SELECT id, setting_target, subject, title_name, sent_date, title_id FROM notification "
                                           "WHERE delete_flag = 0 AND (user_id = -1 OR user_id = ?) ORDER BY id DESC LIMIT 30",
                                       -1, &q, 0) == SQLITE_OK;
    if (ok) {
        sqlite3_bind_int64(q, 1, (unsigned)user);
        while (sqlite3_step(q) == SQLITE_ROW) {
            auto col = [&](int i) { const unsigned char *t = sqlite3_column_text(q, i); return std::string(t ? (const char *)t : ""); };
            const std::string target = col(1), game = col(3);
            std::string said = words(col(2).c_str());
            if (said.empty()) said = game;
            if (said.empty()) continue;
            const bool trophy = target == "TROPHY", download = target == "DOWNLOAD";
            std::string under = trophy ? tr("Trophy", "Трофей") : download ? tr("Download", "Загрузка")
                              : target == "HINT" ? tr("Tip", "Совет") : target == "FRIEND" ? tr("Friend", "Друг") : tr("Notification", "Уведомление");
            if (!game.empty() && game != said) under += "  " + game;
            out.push_back({sqlite3_column_int64(q, 4), trophy ? notes::TROPHY : download ? notes::DOWNLOAD : target == "HINT" ? notes::TIP : target == "FRIEND" ? notes::FRIEND : notes::OTHER,
                           notes::flat(said), notes::flat(under), sqlite3_column_int64(q, 0), col(5)});
        }
    } else why = sqlite3_errmsg(db);
    sqlite3_finalize(q);
    sqlite3_close(db);
    return ok;
}
static std::string problem; // why the last read failed, shown in the panel
// the caller holds the SQLite lock
static void refresh(int user) {
    std::vector<notes::Note> from;
    std::string why;
    works = read(user, from, why);
    problem = works ? "" : std::string(tr("PS4 notifications cannot be read: ", "Уведомления PS4 не читаются: ")) + why;
    if (works) notes::setSystem(from);
}
}
