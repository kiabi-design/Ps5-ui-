// Favourites: up to 7 games and apps on an arc under the home screen (Triangle)
#pragma once
#include <stdio.h>
#include <algorithm>
#include "ui.h"
#define FAVORITES "/user/data/ifps5_favorites.txt" // one title id per line, in the order they were added
const int FAV_MAX = 7;

typedef std::vector<std::string> Favorites;

static Favorites loadFavorites() {
    Favorites out;
    FILE *f = fopen(FAVORITES, "r");
    char line[64];
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] && std::find(out.begin(), out.end(), line) == out.end()) out.push_back(line);
    }
    if (f) fclose(f);
    return out;
}
static bool saveFavorites(const Favorites &ids) { // write aside, then replace
    FILE *f = fopen(FAVORITES ".tmp", "w");
    if (!f) return false;
    bool ok = true;
    for (auto &id : ids) ok = fprintf(f, "%s\n", id.c_str()) > 0 && ok;
    ok = fclose(f) == 0 && ok;
    return ok && rename(FAVORITES ".tmp", FAVORITES) == 0;
}
// Installed favourites from left to right: the first added is in the middle, the next goes
// to its right, the one after to its left, and so on. "middle" is the place of the first one.
static std::vector<const ui::Game *> favoriteRow(const Favorites &ids, const std::vector<ui::Game> &all, int &middle) {
    std::vector<const ui::Game *> added, row;
    for (auto &id : ids)
        for (auto &g : all)
            if (g.id == id && (int)added.size() < FAV_MAX) added.push_back(&g);
    int n = added.size();
    for (int i = (n - 1) / 2 * 2; i >= 2; i -= 2) row.push_back(added[i]); // left side, outermost first
    middle = row.size();
    if (n) row.push_back(added[0]);
    for (int i = 1; i < n; i += 2) row.push_back(added[i]); // right side
    return row;
}
static int favoriteAt(int pos, int n) { return n ? (pos % n + n) % n : 0; } // the row is a wheel
// height of the arc "d" places away from the middle
static float favoriteArc(float d) {
    const float y[5] = {820, 857, 895, 952, 1030};
    if (d >= 4) return y[4];
    int i = (int)d;
    return y[i] + (y[i + 1] - y[i]) * (d - i);
}
// t: 0 = hidden below the screen, 1 = in place; pos: which place of the row is in the middle
static void drawFavorites(uint32_t *fb, FT_Face f, const std::vector<const ui::Game *> &row, float pos,
                          const std::set<std::string> &running, float t) {
    using namespace ui;
    float e = t * t * (3 - 2 * t);
    int rise = (int)((1 - e) * (H - 740)), a = (int)(255 * e), n = row.size();
    if (!n) {
        centered(fb, f, 36, W / 2, 840 + rise, tr("No favourites yet", "В избранном пока пусто"), 0xffffff, a);
        centered(fb, f, 28, W / 2, 916 + rise, tr("OPTIONS on a game: Add to favourites", "OPTIONS на игре: Добавить в избранное"), 0xffffff, a * 2 / 3);
        return;
    }
    // places shown left and right of the middle; an item going round the wheel fades out and back in
    int left = (n - 1) / 2, right = n / 2;
    for (int i = 0; i < n; i++) {
        float rel = fmodf(i - pos + left + 0.5f, (float)n);
        if (rel < 0) rel += n;
        rel -= left + 0.5f;
        float over = rel > right ? rel - right : rel < -left ? -left - rel : 0;
        int alpha = (int)(a * (1 - over * 2));
        if (alpha <= 0) continue;
        float d = fabsf(rel), k = d < 1 ? 1 - d : 0;
        int s = 100 + (int)(12 * k), x = W / 2 + (int)(rel * 152) - s / 2, y = (int)favoriteArc(d) - s / 2 + rise;
        if (k > 0.5f) tileGlow(fb, x - 4, y - 4, s + 8, 26, (int)(alpha * k), iconStyle);
        tile(fb, x, y, s, 22, row[i]->icon, alpha);
            webOn(fb, x, y, s, alpha);
        if (running.count(row[i]->id)) { // green dot: this app is open
            rrect(fb, x + s - 22, y - 6, 28, 28, 14, 0xffffff, alpha);
            rrect(fb, x + s - 18, y - 2, 20, 20, 10, 0x2ecc71, alpha);
        }
    }
}
