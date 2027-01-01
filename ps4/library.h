// PS5-style library: sections on the left, a grid of titles, a sort button
#pragma once
#include <map>
#include <set>
#include <algorithm>
#include "details.h"
#include "library_icon.h"
#define LIB_ID "L:" // the last tile of the home row
#define LIB_SORT "/user/data/ifps5_library.txt"

struct Library {
    int section = 0, zone = 1, cell = 0, top = 0, row = 0; // zone: 0 menu, 1 grid, 2 sort button, 3 sort list, 4 launch question
    std::string ask, askName;                              // the title the question is about
    int sort[3] = {0, 0, 0};                               // per section: recent, A-Z, Z-A, size
    std::map<std::string, uint64_t> sizes;
    std::vector<const ui::Game *> list; // what items() built last
    int listed = -1;                    // section * 4 + sort of "list"; -1: build again
    void changed() { listed = -1; }     // the installed titles moved or changed

    static const char *sortName(int i) {
        return i == 0 ? tr("Recent", "Недавние") : i == 1 ? tr("Name A-Z", "Название А-Я")
             : i == 2 ? tr("Name Z-A", "Название Я-А") : tr("Size", "Размер");
    }
    static std::string key(const std::string &s) { // ignores case, both Latin and Cyrillic
        std::string out;
        for (size_t p = 0; p < s.size();) {
            unsigned c = rtl::utf8(s, p);
            if (c >= 'A' && c <= 'Z') c += 32;
            else if (c >= 0x410 && c <= 0x42f) c += 32;
            else if (c == 0x401 || c == 0x451) c = 0x435;
            out += (char)(c >> 8), out += (char)c;
        }
        return out;
    }
    void open(int tab) {
        FILE *f = fopen(LIB_SORT, "r");
        if (f) {
            if (fscanf(f, "%d %d %d", &sort[0], &sort[1], &sort[2]) != 3) sort[0] = sort[1] = sort[2] = 0;
            fclose(f);
        }
        for (int &s : sort) s = s < 0 || s > 3 ? 0 : s;
        section = tab ? 2 : 1, zone = 1, cell = top = 0, sizes.clear(), changed();
    }
    const std::vector<const ui::Game *> &items(const std::vector<ui::Game> &all, const std::set<std::string> &apps) {
        const int how = sort[section];
        if (listed == section * 4 + how) return list;
        listed = section * 4 + how;
        list.clear(); // "all" is already newest first
        for (auto &g : all)
            if (section == 0 || (apps.count(g.id) != 0) == (section == 2)) list.push_back(&g);
        if (!how) return list;
        // every key is made once, not once per comparison
        std::vector<std::pair<std::string, const ui::Game *>> named;
        std::vector<std::pair<uint64_t, const ui::Game *>> sized;
        for (auto *g : list) {
            if (how != 3) { named.push_back({key(g->name), g}); continue; }
            if (!sizes.count(g->id)) {
                std::string root = g->meta.find("external") != std::string::npos ? "/mnt/ext0/user/" : "/user/";
                sizes[g->id] = fileSize(root + "app/" + g->id + "/app.pkg") + fileSize(root + "patch/" + g->id + "/patch.pkg");
            }
            sized.push_back({sizes[g->id], g});
        }
        std::stable_sort(named.begin(), named.end(), [how](const std::pair<std::string, const ui::Game *> &a,
                                                           const std::pair<std::string, const ui::Game *> &b) {
            return how == 1 ? a.first < b.first : b.first < a.first;
        });
        std::stable_sort(sized.begin(), sized.end(), [](const std::pair<uint64_t, const ui::Game *> &a,
                                                        const std::pair<uint64_t, const ui::Game *> &b) { return a.first > b.first; });
        for (size_t i = 0; i < named.size(); i++) list[i] = named[i].second;
        for (size_t i = 0; i < sized.size(); i++) list[i] = sized[i].second;
        return list;
    }
    // the title under the frame in the grid, or NULL
    const ui::Game *selected(const std::vector<ui::Game> &all, const std::set<std::string> &apps) {
        if (zone != 1) return 0;
        const auto &l = items(all, apps);
        return cell < (int)l.size() ? l[cell] : 0;
    }
    // handles the pad; returns the title to start, or ""; "close" is set on leaving
    std::string input(unsigned down, const std::vector<ui::Game> &all, const std::set<std::string> &apps, bool &close) {
        const bool up = down & ORBIS_PAD_BUTTON_UP, dn = down & ORBIS_PAD_BUTTON_DOWN;
        const bool left = down & ORBIS_PAD_BUTTON_LEFT, right = down & ORBIS_PAD_BUTTON_RIGHT;
        const bool ok = down & ORBIS_PAD_BUTTON_CROSS, back = down & ORBIS_PAD_BUTTON_CIRCLE;
        if (zone == 3) { // sort list
            if (up && row > 0) row--;
            if (dn && row < 3) row++;
            if (ok) {
                sort[section] = row, cell = top = 0, zone = 1;
                FILE *f = fopen(LIB_SORT, "w");
                if (f) fprintf(f, "%d %d %d\n", sort[0], sort[1], sort[2]), fclose(f);
            }
            if (back) zone = 2;
            return "";
        }
        if (zone == 4) { // row: 0 start, 1 cancel
            if (left) row = 0;
            if (right) row = 1;
            if (!ok && !back) return "";
            zone = 1;
            return ok && row == 0 ? ask : "";
        }
        if (back) return close = true, "";
        if (down & ORBIS_PAD_BUTTON_SQUARE) return zone = 3, row = sort[section], "";
        const auto &list = items(all, apps);
        const int n = list.size();
        if (cell >= n) cell = n ? n - 1 : 0;
        if (zone == 0) {
            if (up && section > 0) section--, cell = top = 0;
            if (dn && section < 2) section++, cell = top = 0;
            if (right || ok) zone = 1;
        } else if (zone == 2) {
            if (dn) zone = 1;
            if (left) zone = 0;
            if (ok) zone = 3, row = sort[section];
        } else {
            if (left) cell % 6 ? cell-- : zone = 0;
            if (right && cell + 1 < n) cell++;
            if (up) cell >= 6 ? cell -= 6 : zone = 2;
            if (dn && n && cell / 6 < (n - 1) / 6) cell = cell + 6 < n ? cell + 6 : n - 1;
            if (ok && n) zone = 4, row = 0, ask = list[cell]->id, askName = list[cell]->name;
        }
        if (cell / 6 < top) top = cell / 6;
        if (cell / 6 > top + 2) top = cell / 6 - 2;
        return "";
    }
    void draw(uint32_t *fb, FT_Face f, const uint32_t *base, const std::vector<ui::Game> &all, const std::set<std::string> &apps,
              const std::set<std::string> &running, const std::string &status) {
        using namespace ui;
        memcpy(fb, base, W * H * 4);
        const auto &list = items(all, apps);
        if (cell >= (int)list.size()) cell = list.empty() ? 0 : list.size() - 1; // a title was deleted
        if (top > cell / 6) top = cell / 6;
        text(fb, f, 48, 96, 100, tr("Library", "Библиотека"), 0xffffff, 255);
        text(fb, f, 26, 98, 150, status, 0xffffff, 220);
        const char *names[3] = {tr("All", "Все"), tr("Games", "Игры"), tr("Apps", "Приложения")};
        for (int i = 0; i < 3; i++) {
            int y = 200 + i * 90;
            if (i == section) rrect(fb, 96, y, 370, 76, 20, 0xffffff, zone == 0 ? 90 : 40);
            text(fb, f, 34, 128, y + 50, names[i], 0xffffff, i == section ? 255 : 150);
        }
        std::string label = std::string(tr("Sort: ", "Сортировка: ")) + sortName(sort[section]);
        int w = width(f, 28, label) + 100, x = 1820 - w;
        rrect(fb, x, 80, w, 68, 34, 0xffffff, zone >= 2 ? 100 : 40);
        icon(fb, f, 3, x + 14, 92);
        text(fb, f, 28, x + 72, 124, label, 0xffffff, 255);
        if (list.empty()) text(fb, f, 34, 520, 260, tr("Nothing here", "Здесь пусто"), 0xffffff, 220);
        for (int i = top * 6; i < (int)list.size() && i < top * 6 + 18; i++) {
            const Game &g = *list[i];
            int cx = 520 + (i % 6) * 220, y = 200 + (i / 6 - top) * 260;
            if (i == cell && zone == 1) tileGlow(fb, cx - 6, y - 6, 212, 30, 255, iconStyle);
            tile(fb, cx, y, 200, 24, g.icon);
            webOn(fb, cx, y, 200);
            if (running.count(g.id)) rrect(fb, cx + 170, y + 4, 24, 24, 12, 0x2ecc71, 255);
            text(fb, f, 24, cx, y + 236, clip(g.name, 13), 0xffffff, i == cell && zone == 1 ? 255 : 170);
        }
        if (zone == 3) {
            std::vector<std::string> rows;
            for (int i = 0; i < 4; i++) rows.push_back(sortName(i));
            panel(fb, f, base, rows, row, 1300, 165);
        }
        if (zone == 4) {
            rrect(fb, 0, 0, W, H, 0, 0x000000, 150);
            menuCard(fb, base, 560, 370, 800, 320, 32);
            centered(fb, f, 40, 960, 450, running.count(ask) ? tr("Return to it?", "Вернуться?") : tr("Start?", "Запустить?"), 0xffffff, 255);
            centered(fb, f, 30, 960, 515, clip(askName, 40), 0xffffff, 190);
            for (int i = 0; i < 2; i++) {
                int x = 610 + i * 370;
                rrect(fb, x, 570, 330, 76, 38, 0xffffff, row == i ? 255 : 50);
                centered(fb, f, 32, x + 165, 620, i ? tr("Cancel", "Отмена") : tr("Yes", "Да"), row == i ? 0x10131c : 0xffffff, 255);
            }
        }
    }
};
// home tile
static uint32_t *libraryIcon() {
    static uint32_t p[220 * 220];
    static bool ready = false;
    if (ready) return p;
    ready = true;
    int w = 0, h = 0, c = 0;
    unsigned char *s = stbi_load_from_memory(LIBRARY_PNG, sizeof(LIBRARY_PNG), &w, &h, &c, 3);
    for (int i = 0; i < 220 * 220; i++)
        p[i] = s && w == 220 && h == 220 ? s[i * 3] << 16 | s[i * 3 + 1] << 8 | s[i * 3 + 2] : 0x1c2c55;
    stbi_image_free(s);
    return p;
}
