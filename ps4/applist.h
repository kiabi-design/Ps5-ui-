// The PS4 menu's own list of titles (app.db), so that games on the external drive and from discs
// are shown too. Read from a copy in memory; the database is never written.
#pragma once
#include <strings.h>
#include <string>
#include <vector>

#define APP_DB "/system_data/priv/mms/app.db"

namespace applist {
static const char *database = APP_DB;
static std::string problem; // why the last read failed, "" when it did not

static bool userTitle(const std::string &id, const std::string &meta) {
    // system applications live elsewhere (/system_ex, /system/vsh) and are called NPXS
    return id.size() == 9 && id != APP_ID && id != DAEMON_ID && id.compare(0, 4, "NPXS") && !meta.compare(0, 14, "/user/appmeta/");
}
// (title id, folder with its param.sfo and icon) of every visible user title; the caller holds the SQLite lock
static void read(std::vector<std::pair<std::string, std::string>> &out) {
    const uint64_t size = fileSize(database);
    unsigned char *data = size > 100 && size <= 64 * 1024 * 1024 ? (unsigned char *)sqlite3_malloc64(size) : 0;
    FILE *f = data ? fopen(database, "rb") : 0;
    const bool ok = f && fread(data, 1, size, f) == size;
    if (f) fclose(f);
    if (!ok) { problem = "app.db " + std::to_string(size); return sqlite3_free(data); }
    data[18] = data[19] = 1;
    sqlite3 *db = 0;
    sqlite3_open(":memory:", &db);
    if (sqlite3_deserialize(db, "main", data, size, size, SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) != SQLITE_OK) {
        problem = "app.db is not a database";
        sqlite3_close(db);
        return;
    }
    std::vector<std::string> tables; // one per user: tbl_appbrowse_<number>
    sqlite3_stmt *q = 0;
    if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type = 'table' AND name LIKE 'tbl_appbrowse_%'", -1, &q, 0) == SQLITE_OK)
        while (sqlite3_step(q) == SQLITE_ROW) tables.push_back((const char *)sqlite3_column_text(q, 0));
    sqlite3_finalize(q);
    problem = tables.empty() ? "app.db has no title list" : "";
    for (auto &table : tables) {
        q = 0;
        if (sqlite3_prepare_v2(db, ("SELECT * FROM \"" + table + "\"").c_str(), -1, &q, 0) != SQLITE_OK) continue;
        int id = 0, meta = 3, visible = -1; // by name; the usual places if the names differ
        for (int i = 0; i < sqlite3_column_count(q); i++) {
            const char *name = sqlite3_column_name(q, i);
            if (!strcasecmp(name, "titleId")) id = i;
            else if (!strcasecmp(name, "metaDataPath")) meta = i;
            else if (!strcasecmp(name, "visible")) visible = i;
        }
        while (sqlite3_step(q) == SQLITE_ROW) {
            auto col = [&](int i) { const unsigned char *t = i < sqlite3_column_count(q) ? sqlite3_column_text(q, i) : 0; return std::string(t ? (const char *)t : ""); };
            if (visible >= 0 && !sqlite3_column_int(q, visible)) continue;
            const std::string title = col(id), folder = col(meta);
            if (userTitle(title, folder)) out.push_back({title, folder});
        }
        sqlite3_finalize(q);
    }
    sqlite3_close(db);
}
}
