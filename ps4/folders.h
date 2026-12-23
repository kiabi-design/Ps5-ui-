// User folders: a named set of games and apps. An item sits in at most one folder.
#pragma once
#include <set>
#include "games.h"
#define FOLDERS "/user/data/ifps5_folders.txt" // one folder per line: name<TAB>id,id,id

struct Folder { std::string name; std::set<std::string> ids; };

static std::vector<Folder> loadFolders() {
    std::vector<Folder> out;
    FILE *f = fopen(FOLDERS, "r");
    std::string line;
    for (int c = 0; f && c != EOF;) {
        c = fgetc(f);
        if (c != '\n' && c != EOF) { line += (char)c; continue; }
        size_t tab = line.find('\t');
        if (tab != std::string::npos && tab > 0) {
            Folder d{line.substr(0, tab), {}};
            for (size_t p = tab + 1; p < line.size();) {
                size_t q = line.find(',', p);
                if (q == std::string::npos) q = line.size();
                if (q > p) d.ids.insert(line.substr(p, q - p));
                p = q + 1;
            }
            out.push_back(d);
        }
        line.clear();
    }
    if (f) fclose(f);
    return out;
}
static bool saveFolders(const std::vector<Folder> &folders) { // write aside, then replace
    FILE *f = fopen(FOLDERS ".tmp", "w");
    if (!f) return false;
    bool ok = true;
    for (auto &d : folders) {
        std::string line = d.name + "\t";
        for (auto &id : d.ids) line += id + ",";
        ok = fprintf(f, "%s\n", line.c_str()) > 0 && ok;
    }
    ok = fclose(f) == 0 && ok;
    return ok && rename(FOLDERS ".tmp", FOLDERS) == 0;
}
static int folderOf(const std::vector<Folder> &folders, const std::string &id) {
    for (int i = 0; i < (int)folders.size(); i++)
        if (folders[i].ids.count(id)) return i;
    return -1;
}
// 220x220 tile: a folder shape, or the first four icons inside it
static uint32_t *folderIcon(const Folder &d, const std::vector<ui::Game> &all) {
    uint32_t *out = (uint32_t *)malloc(220 * 220 * 4);
    if (!out) return 0;
    for (int i = 0; i < 220 * 220; i++) out[i] = 0x1c2c55;
    int n = 0;
    for (auto &g : all) {
        if (n == 4 || !d.ids.count(g.id)) continue;
        int x0 = 18 + (n % 2) * 96, y0 = 18 + (n / 2) * 96;
        for (int y = 0; y < 88; y++)
            for (int x = 0; x < 88; x++)
                out[(y0 + y) * 220 + x0 + x] = g.icon ? g.icon[(y * 220 / 88) * 220 + x * 220 / 88] : 0x46557a;
        n++;
    }
    if (!n)
        for (int y = 55; y < 170; y++)
            for (int x = 38; x < 182; x++)
                if (y >= 75 || x < 100) out[y * 220 + x] = y < 88 ? 0x8fb4ff : 0xd5e3ff;
    return out;
}
// full-screen list with check boxes
static void drawPicker(uint32_t *fb, FT_Face f, const uint32_t *base, const std::string &title, const std::vector<ui::Game> &all,
                       const std::set<std::string> &apps, const std::vector<Folder> &folders, int current,
                       const std::set<std::string> &chosen, int row, int top) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    text(fb, f, 48, 96, 100, clip(title, 40), 0xffffff, 255);
    text(fb, f, 28, 98, 150, std::string(tr("Choose games and apps. Selected: ", "Выберите игры и приложения. Выбрано: ")) + std::to_string(chosen.size()), 0xffffff, 170);
    rrect(fb, 96, 180, 1728, 790, 28, 0x000000, 130);
    if (all.empty()) text(fb, f, 34, 140, 260, tr("Nothing installed", "Нет установленных игр и приложений"), 0xffffff, 220);
    for (int i = top; i < (int)all.size() && i < top + 8; i++) {
        const Game &g = all[i];
        int y = 196 + (i - top) * 95;
        if (i == row) rrect(fb, 112, y, 1696, 89, 20, 0xffffff, 60);
        bool on = chosen.count(g.id);
        rrect(fb, 140, y + 24, 40, 40, 10, 0xffffff, on ? 255 : 70);
        if (on)
            for (int k = 0; k < 24; k++) // check mark
                rrect(fb, 148 + k, y + 24 + (k < 8 ? 18 + k : 26 - (k - 8)), 5, 5, 2, 0x10131c, 255);
        rrect(fb, 210, y + 8, 72, 72, 14, 0x46557a, 255, g.icon);
        text(fb, f, 32, 310, y + 55, clip(g.name, 48), 0xffffff, 255);
        text(fb, f, 24, 1280, y + 54, apps.count(g.id) ? tr("App", "Приложение") : tr("Game", "Игра"), 0xffffff, 150);
        int other = folderOf(folders, g.id);
        if (other >= 0 && other != current) text(fb, f, 24, 1480, y + 54, clip(folders[other].name, 20), 0x8fb4ff, 220);
    }
    int x = icon(fb, f, 2, 96, 996);
    x = text(fb, f, 28, x, 1028, tr("Select", "Отметить"), 0xffffff, 220) + 48;
    x = icon(fb, f, 5, x, 996);
    x = text(fb, f, 28, x, 1028, tr("Done", "Готово"), 0xffffff, 220) + 48;
    x = icon(fb, f, 6, x, 996);
    text(fb, f, 28, x, 1028, tr("Cancel", "Отмена"), 0xffffff, 220);
}
