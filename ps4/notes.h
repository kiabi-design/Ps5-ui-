// Notifications: the PS4's own and Orbita's, in a panel in the middle of the screen (touch pad).
// Rows and buttons as in PS5Launcher's notices.h: check boxes, X select, square delete,
// triangle delete all, Options more, circle back; a count under the clock and a card for a new one.
#pragma once
#include <stdio.h>
#include <time.h>
#include <algorithm>
#include <set>
#include <string>
#include <vector>
#include "ui.h"
#include "downloads_parse.h"
#define NOTES_FILE "/user/data/ifps5_notes.txt" // Orbita's own, one per line: time, kind, text, small line (tabs)

namespace notes {
enum Kind { INSTALLED, TROPHY, BATTERY, UPDATE, OTHER, DOWNLOAD, TIP, FRIEND }; // saved by number: add at the end
static void (*cup)(uint32_t *fb, int grade, int x, int y, int size, int alpha) = 0; // the trophy picture
// title: the big line; text: the small blue line above it; sys: id of a PS4 notification, 0 for Orbita's
struct Note { long long when; int kind; std::string title, text; long long sys = 0; std::string titleId; long long key = 0; };
static std::vector<Note> list; // newest first
static std::set<long long> picked, hidden;
static bool open = false;
static std::set<long long> doomed; // not empty: "delete these?" is on the screen
static bool yes = false;          // its chosen line; Cancel comes first
static int row = 0, top = 0, menu = -1; // menu: the chosen line of the Options menu, -1: closed
static const int MOST = 30;
static const char *file = NOTES_FILE;
static const char *hiddenFile = "/user/data/ifps5_notes_hidden.txt"; // PS4 ids deleted here
static const char *seenFile = "/user/data/ifps5_notes_seen.txt";
static long long seenSys = 0, seenWhen = 0, dotSys = 0, dotWhen = 0, ownKey = 0, newestSys = -1;
static Note banner;
static time_t bannerUntil = 0;

static std::string flat(std::string s) {
    for (auto &c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}
static void save() {
    const std::string tmp = std::string(file) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "w");
    if (!f) return;
    for (auto &n : list)
        if (!n.sys) fprintf(f, "%lld\t%d\t%s\t%s\n", n.when, n.kind, n.title.c_str(), n.text.c_str());
    if (fclose(f) == 0) rename(tmp.c_str(), file);
}
static void saveHidden() {
    if (FILE *f = fopen(hiddenFile, "w")) {
        for (long long id : hidden) fprintf(f, "%lld\n", id);
        fclose(f);
    }
}
static void load() {
    list.clear(), hidden.clear(), picked.clear(), newestSys = -1;
    FILE *f = fopen(file, "r");
    char line[1024];
    while (f && (int)list.size() < MOST && fgets(line, sizeof(line), f)) {
        std::string s = line, part[3];
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        size_t at = 0;
        int k = 0;
        for (; k < 3; k++) {
            const size_t tab = s.find('\t', at);
            if (tab == std::string::npos) break;
            part[k] = s.substr(at, tab - at), at = tab + 1;
        }
        if (k < 3 || atoi(part[1].c_str()) == OTHER) continue; // OTHER: the test builds' "log written"
        list.push_back({atoll(part[0].c_str()), atoi(part[1].c_str()), part[2], s.substr(at), 0, "", --ownKey});
    }
    if (f) fclose(f);
    f = fopen(hiddenFile, "r");
    long long id;
    while (f && fscanf(f, "%lld", &id) == 1) hidden.insert(id);
    if (f) fclose(f);
    f = fopen(seenFile, "r");
    if (f && fscanf(f, "%lld %lld", &seenSys, &seenWhen) != 2) seenSys = seenWhen = 0;
    if (f) fclose(f);
}
static void markSeen() {
    for (auto &n : list)
        if (n.sys) seenSys = std::max(seenSys, n.sys);
        else seenWhen = std::max(seenWhen, n.when);
    if (FILE *f = fopen(seenFile, "w")) fprintf(f, "%lld %lld\n", seenSys, seenWhen), fclose(f);
}
static int unread() {
    int n = 0;
    for (auto &x : list) n += x.sys ? x.sys > seenSys : x.when > seenWhen;
    return n;
}
static void announce(const Note &n) { banner = n, bannerUntil = time(0) + 5; }
static bool bannerOn() { return !open && time(0) < bannerUntil; }
static void add(int kind, const std::string &title, const std::string &text) {
    list.insert(list.begin(), {(long long)time(0), kind, flat(title), flat(text), 0, "", --ownKey});
    announce(list[0]);
    for (int own = 0, i = 0; i < (int)list.size(); i++)
        if (!list[i].sys && ++own > MOST) list.erase(list.begin() + i--);
    if (open && list.size() > 1 && row) row++; // the selection stays on its line
    save();
}
static bool has(int kind, const std::string &text) {
    for (auto &n : list)
        if (n.kind == kind && n.text == text) return true;
    return false;
}
static int visible = 6; // rows that fit; fewer while downloads are shown
static void fit() {
    const int n = list.size();
    if (row >= n) row = n - 1;
    if (row < 0) row = 0;
    if (row < top) top = row;
    if (row >= top + visible) top = row - visible + 1;
    if (top > n - visible) top = n - visible;
    if (top < 0) top = 0;
}
static void show() { open = true, doomed.clear(), menu = -1, row = top = 0, picked.clear(), dotSys = seenSys, dotWhen = seenWhen, markSeen(); }
static void close() { open = false, doomed.clear(), menu = -1, picked.clear(), markSeen(); }
static void move(int by) { row += by, fit(); }
static void pick() {
    if (row >= (int)list.size()) return;
    const long long key = list[row].key;
    if (!picked.erase(key)) picked.insert(key);
}
static void remove(const std::set<long long> &keys) {
    for (size_t i = 0; i < list.size(); i++)
        if (keys.count(list[i].key)) {
            if (list[i].sys) hidden.insert(list[i].sys);
            list.erase(list.begin() + i--);
        }
    picked.clear(), fit(), saveHidden(), save();
}
static void removeChosen() { // the ticked ones, or the one under the cursor
    std::set<long long> keys = picked;
    if (keys.empty() && row < (int)list.size()) keys.insert(list[row].key);
    doomed = keys, yes = false;
}
static void removeAll() {
    std::set<long long> keys;
    for (auto &n : list) keys.insert(n.key);
    doomed = keys, yes = false;
}
static void answer(bool go) {
    const std::set<long long> keys = doomed;
    doomed.clear();
    if (go) remove(keys);
}
// the Options menu
enum { MENU_DELETE, MENU_PICK, MENU_ALL, MENU_DELETE_ALL, MENU_CANCEL, MENU_COUNT };
static bool allPicked() { return !list.empty() && picked.size() >= list.size(); }
static std::string menuLabel(int i) {
    switch (i) {
    case MENU_DELETE: return picked.empty() ? std::string(tr("Delete", "Удалить")) : tr("Delete", "Удалить") + std::string(" (") + std::to_string(picked.size()) + ")";
    case MENU_PICK: return row < (int)list.size() && picked.count(list[row].key) ? tr("Unselect", "Снять отметку") : tr("Select", "Отметить");
    case MENU_ALL: return allPicked() ? tr("Clear selection", "Снять все отметки") : tr("Select all", "Отметить все");
    case MENU_DELETE_ALL: return tr("Delete all", "Удалить все");
    default: return tr("Cancel", "Отмена");
    }
}
static void openMenu() { menu = list.empty() ? MENU_CANCEL : 0; }
static void moveMenu(int by) { menu = (menu + by + MENU_COUNT) % MENU_COUNT; }
static void choose() {
    const int what = menu;
    menu = -1;
    if (what == MENU_DELETE) removeChosen();
    else if (what == MENU_PICK) pick();
    else if (what == MENU_ALL) {
        if (allPicked()) picked.clear();
        else
            for (auto &n : list) picked.insert(n.key);
    } else if (what == MENU_DELETE_ALL) removeAll();
}
// the PS4's notifications take their places by time; the old copy of them is dropped
static void setSystem(const std::vector<Note> &from) {
    const long long before = row < (int)list.size() ? list[row].key : 0;
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].sys) list.erase(list.begin() + i--);
    long long newest = 0;
    const Note *fresh = 0;
    for (auto &n : from) {
        if (n.sys > newest) newest = n.sys, fresh = &n;
        if (hidden.count(n.sys)) continue;
        list.push_back(n), list.back().key = n.sys;
    }
    if (newestSys >= 0 && fresh && newest > newestSys && !hidden.count(newest)) announce(*fresh);
    newestSys = std::max(newestSys, newest);
    std::stable_sort(list.begin(), list.end(), [](const Note &a, const Note &b) { return a.when > b.when; });
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].key == before) row = i;
    fit();
}

static std::string ago(long long when) { // "5 min ago", "3 h ago", or the date
    const long long s = (long long)time(0) - when;
    if (when <= 0) return "";
    if (s < 60) return tr("now", "сейчас");
    if (s < 3600) return std::to_string(s / 60) + tr(" min ago", " мин назад");
    if (s < 86400) return std::to_string(s / 3600) + tr(" h ago", " ч назад");
    char b[32];
    const time_t t = when;
    strftime(b, sizeof(b), "%d.%m.%Y", localtime(&t));
    return b;
}
// shortens a line until it fits into "room" pixels
static std::string fitted(FT_Face f, int size, const std::string &s, int room) {
    if (ui::width(f, size, s) <= room) return s;
    for (int n = 70; n > 4; n -= 2) {
        const std::string t = ui::clip(s, n);
        if (ui::width(f, size, t) <= room) return t;
    }
    return ui::clip(s, 4);
}
static void tick(uint32_t *fb, int x, int y, uint32_t colour) { // check mark inside a 36 px box
    for (int k = 0; k < 22; k++) ui::rrect(fb, x + 6 + k, y + (k < 8 ? 15 + k : 22 - (k - 8)), 5, 5, 2, colour, 255);
}
// white signs drawn from distances, about 50 px across; (x, y) is the middle
template <class F> static void sign(uint32_t *fb, int x, int y, uint32_t colour, F d) {
    for (int j = -30; j <= 30; j++)
        for (int i = -30; i <= 30; i++) ui::put(fb, x + i, y + j, colour, ui::cover(d((float)i, (float)j)));
}
static float line(float x, float y, float ax, float ay, float bx, float by, float half) {
    const float dx = bx - ax, dy = by - ay, t = fmaxf(0, fminf(1, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)));
    return hypotf(x - ax - dx * t, y - ay - dy * t) - half;
}
// what the notification is about; for a new game its own picture with a green mark
static void picture(uint32_t *fb, FT_Face f, const Note &n, const std::vector<ui::Game> &all, int x, int y) {
    using namespace ui;
    const int cx = x + 40, cy = y + 40;
    const uint32_t back = n.kind == TROPHY ? 0x3a2f14 : n.kind == BATTERY ? 0x4a1c20 : n.kind == DOWNLOAD ? 0x1d4f9e
                        : n.kind == INSTALLED ? 0x1c5a3a : n.kind == UPDATE ? 0x4a2f8a : n.kind == TIP ? 0x6a5210
                        : n.kind == FRIEND ? 0x15606a : 0x3a4052;
    const uint32_t *game = 0;
    if (n.kind == INSTALLED)
        for (auto &g : all)
            if (g.icon && (n.titleId.empty() ? g.name == n.title : g.id == n.titleId)) game = g.icon;
    rrect(fb, x, y, 80, 80, 16, back, 255, game);
    if (game) {
        rrect(fb, x + 50, y + 50, 34, 34, 17, 0x1f9d55, 255);
        sign(fb, x + 67, y + 67, 0xffffff, [](float i, float j) { return fminf(line(i, j, -8, 0, -2, 6, 2.5f), line(i, j, -2, 6, 9, -6, 2.5f)); });
        return;
    }
    switch (n.kind) {
    case TROPHY:
        if (cup) cup(fb, 0, x + 10, y + 10, 60, 255);
        break;
    case DOWNLOAD: // an arrow into a tray
        sign(fb, cx, cy, 0xffffff, [](float i, float j) {
            const float arrow = fminf(line(i, j, 0, -22, 0, 6, 3.5f), fminf(line(i, j, -12, -5, 0, 7, 3.5f), line(i, j, 12, -5, 0, 7, 3.5f)));
            const float tray = fminf(line(i, j, -22, 20, 22, 20, 3.5f), fminf(line(i, j, -22, 10, -22, 20, 3.5f), line(i, j, 22, 10, 22, 20, 3.5f)));
            return fminf(arrow, tray);
        });
        break;
    case INSTALLED: // a ready box: a square with a check mark
        sign(fb, cx, cy, 0xffffff, [](float i, float j) {
            const float square = fabsf(box(i, j, 22, 22, 7)) - 3;
            return fminf(square, fminf(line(i, j, -11, 1, -3, 9, 3.5f), line(i, j, -3, 9, 12, -8, 3.5f)));
        });
        break;
    case BATTERY: // a controller and an almost empty battery
        sign(fb, cx, cy - 10, 0xffffff, [](float i, float j) {
            const float body = fminf(box(i, j + 5, 27, 13, 11), hypotf(fabsf(i) - 19, j - 6) - 10.5f);
            const float holes = fminf(fminf(box(i + 15, j + 5, 7, 2.2f, 1), box(i + 15, j + 5, 2.2f, 7, 1)),
                                      fminf(hypotf(i - 10, j + 3) - 3, hypotf(i - 19, j + 8) - 3));
            return fmaxf(body, -holes);
        });
        rrect(fb, cx - 20, cy + 14, 36, 18, 5, 0xffffff, 255);
        rrect(fb, cx - 17, cy + 17, 30, 12, 3, back, 255);
        rrect(fb, cx + 16, cy + 19, 4, 8, 1, 0xffffff, 255);
        rrect(fb, cx - 15, cy + 19, 8, 8, 2, 0xff5555, 255);
        break;
    case UPDATE: // two arrows round a circle
        sign(fb, cx, cy, 0xffffff, [](float i, float j) {
            float ring = fabsf(hypotf(i, j) - 19) - 3.5f;
            ring = fmaxf(ring, -fminf(box(i - 19, j + 7, 10, 7, 0), box(i + 19, j - 7, 10, 7, 0)));
            const float heads = fminf(fminf(line(i, j, 19, -1, 11, -8, 3), line(i, j, 19, -1, 25, -9, 3)),
                                      fminf(line(i, j, -19, 1, -11, 8, 3), line(i, j, -19, 1, -25, 9, 3)));
            return fminf(ring, heads);
        });
        break;
    case TIP: // a light bulb
        sign(fb, cx, cy, 0xffd95a, [](float i, float j) {
            const float bulb = fminf(hypotf(i, j + 7) - 16, box(i, j - 10, 8, 6, 2));
            return fminf(bulb, fminf(box(i, j - 20, 8, 2, 2), box(i, j - 26, 5, 2, 2)));
        });
        break;
    case FRIEND: // head and shoulders
        sign(fb, cx, cy, 0xffffff, [](float i, float j) {
            return fminf(hypotf(i, j + 11) - 11, fmaxf(hypotf(i, (j - 24) * 1.25f) - 22, j - 24));
        });
        break;
    default: // a bell
        sign(fb, cx, cy, 0xffffff, [](float i, float j) {
            const float dome = fmaxf(fminf(hypotf(i, j + 4) - 15, box(i, j - 5, 15, 9, 1)), j - 14);
            return fminf(fminf(dome, line(i, j, -20, 14, 20, 14, 3)), fminf(hypotf(i, j - 22) - 5, hypotf(i, j + 21) - 4));
        });
    }
    (void)f;
}
static std::string size1(uint64_t bytes) {
    char b[32];
    snprintf(b, sizeof(b), bytes >> 30 ? tr("%.1f GB", "%.1f ГБ") : tr("%.0f MB", "%.0f МБ"),
             bytes >> 30 ? bytes / 1073741824.0 : bytes / 1048576.0);
    return b;
}
// "problem" is shown when the PS4's notifications cannot be read
static void draw(uint32_t *fb, FT_Face f, const std::vector<Task> &tasks, const std::vector<ui::Game> &all, const std::string &problem) {
    using namespace ui;
    const int w = 920, h = 900, x = (W - w) / 2, y = (H - h) / 2;
    rrect(fb, 0, 0, W, H, 0, 0x000000, 150); // the screen behind, darker
    rrect(fb, x - 2, y - 2, w + 4, h + 4, 30, 0x2a2d35, 255);
    rrect(fb, x, y, w, h, 28, 0x0c0d11, 250);
    text(fb, f, 40, x + 36, y + 66, tr("Notifications", "Уведомления"), 0xffffff, 255);
    int at = y + 92;
    const int shown = tasks.size() < 2 ? tasks.size() : 2; // only while something is being installed
    for (int i = 0; i < shown; i++) {
        const Task &t = tasks[tasks.size() - 1 - i]; // the newest first
        const int percent = t.finished ? 100 : t.total ? (int)(t.done * 100 / t.total) : 0;
        Note row_;
        row_.kind = DOWNLOAD;
        picture(fb, f, row_, all, x + 88, at + 14);
        for (auto &g : all)
            if (g.icon && g.id == t.title) rrect(fb, x + 88, at + 14, 80, 80, 16, 0x2464c8, 255, g.icon);
        const std::string right = std::to_string(percent) + "%";
        const std::string name = !t.name.empty() ? t.name : !t.title.empty() ? t.title : tr("Installation", "Установка");
        text(fb, f, 28, x + 192, at + 36, fitted(f, 28, name, w - 232 - 90), 0xffffff, 255);
        text(fb, f, 24, x + w - 40 - width(f, 24, right), at + 36, right, 0xffffff, 200);
        rrect(fb, x + 192, at + 50, w - 232, 10, 5, 0xffffff, 50);
        if (percent) rrect(fb, x + 192, at + 50, std::max(10, (w - 232) * percent / 100), 10, 5, 0x50a0ff, 255);
        std::string under;
        if (t.failed) {
            char code[32];
            snprintf(code, sizeof(code), " 0x%08x", t.failed);
            under = std::string(tr("Installation failed, error", "Не установилось, ошибка")) + code;
        } else if (t.finished) under = tr("Done", "Готово");
        else if (t.total) {
            under = size1(t.done) + tr(" of ", " из ") + size1(t.total);
            if (t.paused) under += tr(" · paused", " · пауза");
            else if (t.rest) under += " · " + std::to_string((t.rest + 59) / 60) + tr(" min left", " мин осталось");
        } else under = tr("Preparing", "Подготовка");
        text(fb, f, 22, x + 192, at + 90, fitted(f, 22, under, w - 232), 0xffffff, 180);
        at += 108;
    }
    if (shown) rrect(fb, x + 36, at + 6, w - 72, 2, 0, 0xffffff, 40), at += 14;
    if (!problem.empty()) text(fb, f, 20, x + 36, at + 22, fitted(f, 20, problem, w - 72), 0xe8a050, 255), at += 34;
    const int first = at + 8, bottom = y + h - 96;
    visible = (bottom - first) / 112;
    fit();
    if (list.empty()) centered(fb, f, 28, x + w / 2, first + 130, tr("No notifications", "Уведомлений нет"), 0xffffff, 150);
    for (int i = top; i < (int)list.size() && i < top + visible; i++) {
        const Note &n = list[i];
        const int ry = first + (i - top) * 112;
        if (i == row) rrect(fb, x + 14, ry + 4, w - 28, 104, 20, 0xffffff, 60);
        const bool on = picked.count(n.key);
        rrect(fb, x + 32, ry + 38, 36, 36, 10, 0xffffff, on ? 255 : 70); // check box
        if (on) tick(fb, x + 32, ry + 38, 0x10131c);
        picture(fb, f, n, all, x + 88, ry + 16);
        if (n.sys ? n.sys > dotSys : n.when > dotWhen) rrect(fb, x + 180, ry + 30, 12, 12, 6, 0x8fb4ff, 255);
        const std::string when = ago(n.when);
        const int wide = width(f, 22, when);
        text(fb, f, 22, x + w - 36 - wide, ry + 44, when, 0xffffff, 150);
        text(fb, f, 22, x + 202, ry + 44, fitted(f, 22, n.text, w - 202 - 36 - wide - 20), 0x8fb4ff, 230);
        text(fb, f, 28, x + 192, ry + 84, fitted(f, 28, n.title, w - 192 - 36), 0xffffff, 255);
    }
    if ((int)list.size() > visible) // where we are in the list
        rrect(fb, x + w - 10, first + visible * 112 * top / (int)list.size(), 4, visible * 112 * visible / (int)list.size(), 2, 0xffffff, 120);
    rrect(fb, x + 36, y + h - 90, w - 72, 2, 0, 0xffffff, 40);
    const int hy = y + h - 68;
    const std::string labels[5] = {tr("Select", "Отметить"),
                                   picked.empty() ? std::string(tr("Delete", "Удалить")) : tr("Delete", "Удалить") + std::string(" (") + std::to_string(picked.size()) + ")",
                                   tr("Delete all", "Удалить все"), tr("More", "Ещё"), tr("Back", "Назад")};
    const int buttons[5] = {2, 3, 4, 5, 6};
    int size = 24, gap = 28, total = 0;
    for (;; size -= 2, gap -= 6) { // long languages get smaller letters
        total = 4 * gap;
        for (auto &s : labels) total += 56 + width(f, size, s);
        if (total <= w - 40 || size <= 18) break;
    }
    int hx = x + (w - total) / 2;
    for (int i = 0; i < 5; i++) {
        hx = icon(fb, f, buttons[i], hx, hy);
        hx = text(fb, f, size, hx, hy + 31, labels[i], 0xffffff, 220) + gap;
    }
    if (menu >= 0) {
        const int mw = 460, mh = 24 + MENU_COUNT * 66, mx = (W - mw) / 2, my = (H - mh) / 2;
        rrect(fb, x, y, w, h, 28, 0x000000, 140);
        rrect(fb, mx - 2, my - 2, mw + 4, mh + 4, 24, 0x3a3e49, 255);
        rrect(fb, mx, my, mw, mh, 22, 0x161922, 255);
        for (int i = 0; i < MENU_COUNT; i++) {
            const int iy = my + 12 + i * 66;
            if (i == menu) rrect(fb, mx + 12, iy + 2, mw - 24, 60, 14, 0xffffff, 255);
            text(fb, f, 28, mx + 36, iy + 42, menuLabel(i), i == menu ? 0x10131c : 0xffffff, 255);
        }
    }
    if (!doomed.empty()) {
        const int mw = 620, mh = 250, mx = (W - mw) / 2, my = (H - mh) / 2;
        rrect(fb, x, y, w, h, 28, 0x000000, 140);
        rrect(fb, mx - 2, my - 2, mw + 4, mh + 4, 24, 0x3a3e49, 255);
        rrect(fb, mx, my, mw, mh, 22, 0x161922, 255);
        const std::string ask = doomed.size() == 1 ? std::string(tr("Delete this notification?", "Удалить уведомление?"))
                              : doomed.size() >= list.size() ? std::string(tr("Delete all notifications?", "Удалить все уведомления?"))
                              : tr("Delete selected: ", "Удалить выбранные: ") + std::to_string(doomed.size()) + "?";
        centered(fb, f, 30, mx + mw / 2, my + 56, fitted(f, 30, ask, mw - 40), 0xffffff, 255);
        for (int i = 0; i < 2; i++) {
            const bool on = (i == 0) == yes;
            const int iy = my + 90 + i * 70;
            rrect(fb, mx + 24, iy, mw - 48, 60, 14, on ? (i ? 0xffffff : 0xd8434b) : 0xffffff, on ? 255 : 30);
            centered(fb, f, 28, mx + mw / 2, iy + 40, i ? tr("Cancel", "Отмена") : tr("Delete", "Удалить"), on && i ? 0x10131c : 0xffffff, 255);
        }
    }
}
// under the clock: a small bell while there are notifications not opened yet
static void drawUnread(uint32_t *fb) {
    if (!unread()) return;
    sign(fb, 1840, 139, 0xffffff, [](float i, float j) {
        const float dome = fmaxf(fminf(hypotf(i, j + 3) - 9, ui::box(i, j - 3, 9, 6, 1)), j - 8);
        return fminf(fminf(dome, line(i, j, -12, 8, 12, 8, 1.8f)), fminf(hypotf(i, j - 13) - 3, hypotf(i, j + 13) - 2.4f));
    });
}
// a new notification while Orbita is in front: a card at the top for a few seconds
static void drawBanner(uint32_t *fb, FT_Face f, const std::vector<ui::Game> &all) {
    const std::string line = ui::clip(banner.title, 60);
    const int w = std::max(ui::width(f, 30, line), ui::width(f, 22, banner.text)) + 168, x = (ui::W - w) / 2;
    ui::rrect(fb, x, 40, w, 120, 30, 0x10131c, 245);
    picture(fb, f, banner, all, x + 20, 60);
    ui::text(fb, f, 22, x + 124, 88, banner.text, 0x8fb4ff, 230);
    ui::text(fb, f, 30, x + 124, 130, line, 0xffffff, 255);
}

// trophies earned since the last look; the first look only remembers what is there
static int newTrophies(const std::vector<std::pair<std::string, std::string>> &earned, const char *seenList,
                       std::vector<std::pair<std::string, std::string>> &fresh) { // key, name
    std::set<std::string> seen;
    FILE *f = fopen(seenList, "r");
    const bool first = !f;
    char b[512];
    while (f && fgets(b, sizeof(b), f)) {
        std::string s = b;
        while (!s.empty() && s.back() == '\n') s.pop_back();
        seen.insert(s);
    }
    if (f) fclose(f);
    bool changed = first;
    for (auto &t : earned) {
        const std::string key = flat(t.first).substr(0, 400);
        if (!seen.insert(key).second) continue;
        changed = true;
        if (!first) fresh.push_back(t);
    }
    if (changed && (f = fopen(seenList, "w"))) {
        for (auto &k : seen) fprintf(f, "%s\n", k.c_str());
        fclose(f);
    }
    return fresh.size();
}
}
