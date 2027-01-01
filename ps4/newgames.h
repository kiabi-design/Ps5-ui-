// Newly installed games and apps go to the front of the home row
#pragma once
#include <set>
#include <map>
#include "extra.h"
#define KNOWN "/user/data/ifps5_known.txt" // one title per line: id, then i (internal) or e (external)

// remembers every title seen for the first time as if it had just been launched
static void noteNew(const std::vector<ui::Game> &all, bool externalPresent, std::vector<std::string> *fresh = 0) {
    std::map<std::string, char> old, now;
    FILE *f = fopen(KNOWN, "r");
    const bool first = !f; // nothing to compare with yet: keep the current order
    char id[16], where;
    while (f && fscanf(f, "%15s %c", id, &where) == 2) old[id] = where;
    if (f) fclose(f);
    for (auto &g : all) {
        if (!first && !old.count(g.id)) {
            if (!g.icon) continue; // still installing: take it next time
            remember(g.id);
            if (fresh) fresh->push_back(g.name);
        }
        now[g.id] = g.meta.find("external") != std::string::npos ? 'e' : 'i';
    }
    if (!externalPresent) // an unplugged drive does not make its games new again
        for (auto &k : old)
            if (k.second == 'e') now.insert(k);
    if (now == old) return;
    f = fopen(KNOWN ".tmp", "w");
    if (!f) return;
    for (auto &k : now) fprintf(f, "%s %c\n", k.first.c_str(), k.second);
    if (fclose(f) == 0) rename(KNOWN ".tmp", KNOWN);
}
static bool externalPresent() {
    DIR *d = opendir("/mnt/ext0/user/app");
    if (d) closedir(d);
    return d != 0;
}
// titles installed while Orbita is running; only new ones are loaded, in a thread of its own
struct InstallScan {
    std::atomic<int> state{0}; // 0 idle, 1 looking, 2 done
    std::set<std::string> have, apps;
    std::vector<ui::Game> out;
    static void *work(void *arg) {
        InstallScan *s = (InstallScan *)arg;
        const char *places[][2] = {{"/user/app", "/user/appmeta/"}, {"/mnt/ext0/user/app", "/user/appmeta/external/"}};
        std::vector<std::pair<std::string, std::string>> found; // id, folder with its data
        for (auto &place : places) {
            DIR *d = opendir(place[0]);
            if (!d) continue;
            while (dirent *e = readdir(d)) found.push_back({e->d_name, place[1] + std::string(e->d_name)});
            closedir(d);
        }
        static time_t listed = 0; // a disc put in meanwhile; the database is not copied every time
        if (moreTitles && time(0) - listed >= 30) listed = time(0), moreTitles(found);
        for (auto &title : found) {
            const std::string &id = title.first, &dir = title.second;
            if (id.size() != 9 || id == APP_ID || s->have.count(id)) continue;
            const std::vector<char> sfo = sfoRead(dir + "/param.sfo");
            std::string name = titleName(sfo);
            if (name.empty()) continue; // the system has not written its data yet
            uint32_t *icon = image(iconfiles::original(dir), 220, 220);
            if (!icon) continue;
            s->out.push_back({id, name, dir, icon});
            if (isApp(id, sfoValue(sfo, "CATEGORY"))) s->apps.insert(id);
            s->have.insert(id);
        }
        s->state = 2;
        return 0;
    }
    void start(const std::vector<ui::Game> &all) {
        have.clear(), apps.clear(), out.clear();
        for (auto &g : all) have.insert(g.id);
        state = 1;
        if (!spawn(work, this)) state = 0;
    }
};
