// App settings > Icons: a preview row on top, the shapes below, apply and reset with a question first
#pragma once
#include "folders.h"
#define ICON_SETTINGS "/user/data/ifps5_icons.txt" // two numbers: shape in Orbita, shape on the PS4 menu; -1: none

struct IconPage {
    enum Action { NONE, APPLY_ORBITA, APPLY_ALL, RESET, LEAVE };
    static const int SHOWN = 10, COLUMNS = 6, ROWS = 3; // rows of shapes on the screen
    int cursor = 0, zone = 1; // zone: 0 the reset button, 1 the shapes
    int menu = 0, row = 0;    // menu: 0 none, 1 where to apply, 2 are you sure
    Action asking = NONE;
    int preview = -1; // shape of the preview row, -1: the usual icons
    int system = -1;  // shape on the PS4 menu
    std::string status;
    std::vector<ui::Game> sample; // the preview row
    std::vector<uint32_t *> own;  // folder pictures made for it
    std::vector<const uint32_t *> art; // pictures of games for the grid of shapes

    int firstRow() const { // the list scrolls so that the chosen shape stays in sight
        const int rows = (shapes::COUNT + COLUMNS - 1) / COLUMNS, top = cursor / COLUMNS - 1;
        return top < 0 ? 0 : top > rows - ROWS ? rows - ROWS : top;
    }
    static int valid(int v) { return v >= 0 && v < shapes::COUNT ? v : -1; }
    void load() {
        int orbita = -1, ps4 = -1;
        FILE *f = fopen(ICON_SETTINGS, "r");
        if (f) {
            if (fscanf(f, "%d %d", &orbita, &ps4) != 2) orbita = ps4 = -1;
            fclose(f);
        }
        ui::iconStyle = valid(orbita), system = valid(ps4);
    }
    bool save() const {
        FILE *f = fopen(ICON_SETTINGS, "w");
        if (!f) return false;
        const bool ok = fprintf(f, "%d %d\n", ui::iconStyle, system) > 0;
        return fclose(f) == 0 && ok;
    }
    static const char *name(int shape) {
        return shape < 0 ? tr("Usual", "Обычные") : tr(shapes::SHAPE_NAMES[shape][0], shapes::SHAPE_NAMES[shape][1]);
    }
    void open(const std::vector<ui::Game> &all, const std::vector<Folder> &folders) {
        for (auto *p : own) free(p);
        own.clear(), sample.clear(), art.clear();
        for (auto &g : all)
            if (g.icon && (int)art.size() < shapes::COUNT) art.push_back(g.icon);
        // up to two of the folders, or one made of the newest titles, so that folders are seen too
        std::vector<Folder> shown(folders.begin(), folders.begin() + (folders.size() < 2 ? folders.size() : 2));
        if (shown.empty() && !all.empty()) {
            shown.push_back({tr("Folder", "Папка"), {}});
            for (size_t i = 0; i < all.size() && i < 4; i++) shown[0].ids.insert(all[i].id);
        }
        size_t next = 0;
        for (int i = 0; i < SHOWN; i++) {
            const int folder = i == 2 ? 0 : i == 6 ? 1 : -1;
            if (folder >= 0 && folder < (int)shown.size()) {
                own.push_back(folderIcon(shown[folder], all));
                sample.push_back({"F:" + std::to_string(folder), shown[folder].name, "", own.back()});
            } else if (!all.empty()) sample.push_back(all[next++ % all.size()]);
        }
        preview = ui::iconStyle;
        cursor = preview < 0 ? 0 : preview, zone = 1, menu = 0, status.clear();
    }
    // "down" holds the buttons pressed just now
    Action input(unsigned down) {
        const bool up = down & ORBIS_PAD_BUTTON_UP, dn = down & ORBIS_PAD_BUTTON_DOWN;
        const bool left = down & ORBIS_PAD_BUTTON_LEFT, right = down & ORBIS_PAD_BUTTON_RIGHT;
        const bool ok = down & ORBIS_PAD_BUTTON_CROSS, back = down & ORBIS_PAD_BUTTON_CIRCLE;
        if (menu == 2) { // row: 0 no, 1 yes
            if (left || up) row = 0;
            if (right || dn) row = 1;
            if (back || (ok && row == 0)) {
                menu = asking == RESET ? 0 : 1, row = asking == APPLY_ALL ? 1 : 0;
                return NONE;
            }
            if (ok) return menu = 0, asking;
            return NONE;
        }
        if (menu == 1) { // row: 0 Orbita, 1 everywhere, 2 cancel
            if (up && row > 0) row--;
            if (dn && row < 2) row++;
            if (back || (ok && row == 2)) menu = 0;
            else if (ok) asking = row ? APPLY_ALL : APPLY_ORBITA, menu = 2, row = 0;
            return NONE;
        }
        if (back) return LEAVE;
        if (zone == 0) {
            if (dn) zone = 1;
            if (ok) asking = RESET, menu = 2, row = 0;
            return NONE;
        }
        if (left && cursor % COLUMNS) cursor--;
        if (right && cursor % COLUMNS < COLUMNS - 1 && cursor + 1 < shapes::COUNT) cursor++;
        if (up) cursor >= COLUMNS ? cursor -= COLUMNS : zone = 0;
        if (dn && cursor / COLUMNS < (shapes::COUNT - 1) / COLUMNS) // the last row may be short
            cursor = cursor + COLUMNS < shapes::COUNT ? cursor + COLUMNS : shapes::COUNT - 1;
        if (down & ORBIS_PAD_BUTTON_SQUARE) preview = cursor, status.clear();
        if (ok) preview = cursor, status.clear(), menu = 1, row = 0;
        return NONE;
    }
    // words wrapped to "room" pixels, every line centred; returns the y below the last one
    static int paragraph(uint32_t *fb, FT_Face f, int size, int cx, int y, int room, const std::string &s, int a) {
        std::string line;
        for (size_t p = 0; p <= s.size();) {
            size_t q = s.find(' ', p);
            if (q == std::string::npos) q = s.size();
            const std::string word = s.substr(p, q - p), longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && ui::width(f, size, longer) > room) {
                ui::centered(fb, f, size, cx, y, line, 0xffffff, a);
                line = word, y += size * 3 / 2;
            } else line = longer;
            p = q + 1;
        }
        ui::centered(fb, f, size, cx, y, line, 0xffffff, a);
        return y + size * 3 / 2;
    }
    static void button(uint32_t *fb, FT_Face f, int x, int y, int w, const std::string &label, bool on) {
        ui::rrect(fb, x, y, w, 76, 38, 0xffffff, on ? 255 : 45);
        ui::centered(fb, f, 30, x + w / 2, y + 49, label, on ? 0x10131c : 0xffffff, 255);
    }
    void draw(uint32_t *fb, FT_Face f, const uint32_t *base) const {
        using namespace ui;
        memcpy(fb, base, W * H * 4);
        text(fb, f, 48, 96, 96, tr("Icons", "Иконки"), 0xffffff, 255);
        const std::string now = std::string(tr("Now in Orbita: ", "Сейчас в Orbita: ")) + name(iconStyle) +
                                tr("   On the PS4 menu: ", "   В меню PS4: ") + name(system);
        text(fb, f, 26, 98, 142, now, 0xffffff, 170);
        const std::string reset = tr("Restore usual icons", "Вернуть обычные иконки");
        const int rw = width(f, 30, reset) + 80;
        button(fb, f, 1856 - rw, 62, rw, reset, zone == 0 && menu == 0);

        rrect(fb, 64, 166, 1792, 260, 28, 0x000000, 130);
        const std::string title = std::string(tr("Preview: ", "Предпросмотр: ")) + name(preview);
        text(fb, f, 28, 96, 212, title, 0xffffff, 220);
        for (int i = 0; i < (int)sample.size(); i++) {
            const int x = 100 + i * 176, y = 246;
            if (i == 0) {
                if (preview < 0) rrect(fb, x - 6, y - 6, 152, 152, 34, 0xffffff, 255);
                else tileGlow(fb, x - 6, y - 6, 152, 34, 255, preview);
            }
            const Game &g = sample[i];
            if (preview < 0) rrect(fb, x, y, 140, 140, 28, 0x46557a, 255, g.icon);
            else shapeTile(fb, preview, x, y, 140, g.icon, 255, wholeIcon(g.id));
        }

        rrect(fb, 64, 446, 1792, 528, 28, 0x000000, 130);
        const int first = firstRow(), rows = (shapes::COUNT + COLUMNS - 1) / COLUMNS;
        rrect(fb, 1836, 466, 8, 488, 4, 0xffffff, 40); // where in the list we are
        rrect(fb, 1836, 466 + 488 * first / rows, 8, 488 * ROWS / rows, 4, 0xffffff, 170);
        for (int i = first * COLUMNS; i < shapes::COUNT && i < (first + ROWS) * COLUMNS; i++) {
            const int x = 96 + i % COLUMNS * 288, y = 460 + (i / COLUMNS - first) * 168;
            const bool on = zone == 1 && i == cursor;
            if (on) rrect(fb, x + 8, y, 272, 164, 22, 0xffffff, 70);
            shapeTile(fb, i, x + 89, y + 8, 110, art.empty() ? 0 : art[i % art.size()], 255, false);
            centered(fb, f, 24, x + 144, y + 150, name(i), 0xffffff, on ? 255 : 170);
            if (i == preview) rrect(fb, x + 28, y + 20, 18, 18, 9, 0x58bdf5, 255); // shown above
            if (i == iconStyle) text(fb, f, 18, x + 206, y + 32, "Orbita", 0x58bdf5, 255);
            if (i == system) text(fb, f, 18, x + 206, y + 56, "PS4", 0x2ecc71, 255);
        }
        int x = icon(fb, f, 3, 96, 996);
        x = text(fb, f, 28, x, 1028, tr("Preview", "Предпросмотр"), 0xffffff, 220) + 48;
        x = icon(fb, f, 2, x, 996);
        x = text(fb, f, 28, x, 1028, tr("Apply", "Применить"), 0xffffff, 220) + 48;
        x = icon(fb, f, 6, x, 996);
        x = text(fb, f, 28, x, 1028, tr("Back", "Назад"), 0xffffff, 220) + 48;
        text(fb, f, 24, x, 1027, status, 0xffffff, 230);
        if (!menu) return;

        rrect(fb, 0, 0, W, H, 0, 0x000000, 160);
        menuCard(fb, base, 510, 190, 900, 700, 36);
        if (menu == 1) {
            centered(fb, f, 40, 960, 268, std::string(tr("Apply shape: ", "Применить форму: ")) + name(cursor), 0xffffff, 255);
            const char *label[3] = {tr("Apply in Orbita only", "Применить только внутри Orbita"), tr("Apply everywhere", "Применить везде"),
                                    tr("Cancel", "Отмена")};
            for (int i = 0; i < 3; i++) button(fb, f, 610, 310 + i * 96, 700, label[i], row == i);
            rrect(fb, 560, 620, 800, 240, 22, 0xffffff, 25);
            const char *hint =
                row == 0 ? tr("The shape changes only inside Orbita: home screen, folders, library and favourites. The PS4 menu stays as it is now.",
                              "Форма поменяется только внутри Orbita: главный экран, папки, библиотека и избранное. Меню PS4 останется как сейчас.")
                : row == 1 ? tr("The shape changes in Orbita and on the usual PS4 menu, also when Orbita is not running. Installed games and apps only.",
                                "Форма поменяется в Orbita и в обычном меню PS4, даже когда Orbita не запущена. Только установленные игры и приложения.")
                           : tr("Nothing changes.", "Ничего не изменится.");
            paragraph(fb, f, 28, 960, 676, 740, hint, 220);
            return;
        }
        const char *question = asking == RESET ? tr("Restore the usual icons?", "Вернуть обычные иконки?")
                               : asking == APPLY_ALL ? tr("Apply everywhere?", "Применить везде?")
                                                     : tr("Apply in Orbita only?", "Применить только в Orbita?");
        centered(fb, f, 44, 960, 310, question, 0xffffff, 255);
        const char *about =
            asking == RESET ? tr("Orbita and the PS4 menu get their usual icons back.", "В Orbita и в меню PS4 вернутся обычные иконки.")
            : asking == APPLY_ALL ? tr("Icon files on the console are rewritten, the originals are kept for restoring. Do not turn the console off meanwhile. The PS4 menu may show the change only after a restart. For games installed later, apply again.",
                                       "Файлы иконок на консоли будут заменены, оригиналы сохранятся для возврата. Не выключайте консоль во время замены. Меню PS4 может показать изменения только после перезагрузки. Для новых игр примените ещё раз.")
                                  : tr("Only Orbita changes.", "Изменится только Orbita.");
        paragraph(fb, f, 30, 960, 400, 760, about, 200);
        button(fb, f, 560, 740, 370, tr("No, cancel", "Нет, отмена"), row == 0);
        button(fb, f, 990, 740, 370, asking == RESET ? tr("Yes, restore", "Да, вернуть") : tr("Yes, apply", "Да, применить"), row == 1);
    }
};
// over whatever is on the screen while the icon files are being written
static void drawIconJob(uint32_t *fb, FT_Face f, const uint32_t *base, const iconfiles::Job &job) {
    using namespace ui;
    rrect(fb, 0, 0, W, H, 0, 0x000000, 180);
    menuCard(fb, base, 560, 390, 800, 300, 32);
    const int done = job.done, total = job.total;
    centered(fb, f, 34, 960, 470, job.shape < 0 ? tr("Restoring icons...", "Возвращаю иконки...") : tr("Changing PS4 menu icons...", "Меняю иконки в меню PS4..."), 0xffffff, 255);
    centered(fb, f, 28, 960, 525, std::to_string(done) + " / " + std::to_string(total), 0xffffff, 190);
    rrect(fb, 640, 560, 640, 14, 7, 0xffffff, 50);
    if (done && total) rrect(fb, 640, 560, 640 * done / total, 14, 7, 0x58bdf5, 255);
    centered(fb, f, 26, 960, 640, tr("Do not turn off the console", "Не выключайте консоль"), 0xffffff, 190);
}
