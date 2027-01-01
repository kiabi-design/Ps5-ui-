// A picture from the Capture Gallery used as the background of titles that have none of their own
#pragma once
#include <atomic>
#include <dirent.h>
#include <pthread.h>
#include "games.h"
#include "webtheme.h"
#define THEME_FILE "/user/data/ifps5_theme.img" // a copy, so deleting the screenshot keeps the theme

static uint32_t themePixels[ui::W * ui::H];
const int THUMB_W = 400, THUMB_H = 225;

// fills w*h keeping the proportions (the overflow is cut off); NULL if the file cannot be read
static uint32_t *loadCover(const std::string &path, int w, int h) {
    int iw, ih, c;
    unsigned char *p = stbi_load(path.c_str(), &iw, &ih, &c, 3);
    if (!p) return 0;
    uint32_t *out = (uint32_t *)malloc((size_t)w * h * 4);
    int cw = iw, ch = (long long)iw * h / w;
    if (ch > ih) ch = ih, cw = (long long)ih * w / h;
    int left = (iw - cw) / 2, top = (ih - ch) / 2;
    for (int y = 0; out && y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned sum[3] = {0};
            for (int k = 0; k < 4; k++) { // four samples per pixel soften the scaling
                int sx = left + (int)((long long)(x * 2 + k % 2) * cw / (w * 2));
                int sy = top + (int)((long long)(y * 2 + k / 2) * ch / (h * 2));
                const unsigned char *s = p + ((size_t)sy * iw + sx) * 3;
                for (int i = 0; i < 3; i++) sum[i] += s[i];
            }
            out[y * w + x] = (sum[0] / 4) << 16 | (sum[1] / 4) << 8 | sum[2] / 4;
        }
    stbi_image_free(p);
    return out;
}
static bool useTheme(const std::string &path) {
    uint32_t *p = loadCover(path, ui::W, ui::H);
    if (!p) return false;
    memcpy(themePixels, p, sizeof(themePixels));
    free(p);
    ui::theme = themePixels;
    return true;
}
// Decodes and saves the chosen picture away from the screen thread; "" is the standard background
struct ThemeJob {
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 ready
    std::string path;
    uint32_t *pixels = 0;
    static void *work(void *arg) {
        ThemeJob *j = (ThemeJob *)arg;
        j->pixels = loadCover(j->path, ui::W, ui::H);
        if (j->pixels && copy(j->path, THEME_FILE ".tmp")) rename(THEME_FILE ".tmp", THEME_FILE);
        j->state = 2;
        return 0;
    }
    void start(const std::string &picture) {
        path = picture, pixels = 0;
        if (path.empty()) { state = 2; return; }
        state = 1;
        if (!spawn(work, this)) state = 2; // reported as a picture that cannot be opened
    }
    // call only while nothing is composing a wallpaper; false if the picture could not be read
    bool apply() {
        state = 0;
        if (path.empty()) {
            unlink(THEME_FILE);
            ui::theme = 0;
            return true;
        }
        if (!pixels) return false;
        memcpy(themePixels, pixels, sizeof(themePixels));
        free(pixels), pixels = 0;
        ui::theme = themePixels;
        return true;
    }
};
static void findPictures(const std::string &dir, std::vector<std::pair<std::string, std::string>> &out, int depth) {
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        std::string name = e->d_name, path = dir + "/" + name;
        if (name[0] == '.' || name.find("thumb") != std::string::npos) continue;
        size_t dot = name.rfind('.');
        std::string ext = dot == std::string::npos ? "" : name.substr(dot + 1);
        for (auto &c : ext) c = tolower(c);
        if (ext == "jpg" || ext == "jpeg" || ext == "png") out.push_back({name, path});
        else if (depth < 4) findPictures(path, out, depth + 1); // opendir fails on ordinary files
    }
    closedir(d);
}
struct Gallery { // thumbnails are decoded one at a time in a thread
    std::vector<std::string> files; // the first entry "" is the standard background
    std::vector<uint32_t *> thumbs; // freed by close()
    std::vector<bool> tried;
    int row = 0, top = 0; // selected entry, first visible line
    int section = 0, custom = 0; // 0 pictures, 1 custom themes; the chosen card there
    std::atomic<int> state{0};
    int job = 0, jobVisit = 0, visit = 0;
    std::string jobPath;
    uint32_t *result = 0;
    static void *work(void *arg) {
        Gallery *g = (Gallery *)arg;
        g->result = loadCover(g->jobPath, THUMB_W, THUMB_H);
        g->state = 2;
        return 0;
    }
    void close() { // thumbnails take about 360 KB each
        for (auto *p : thumbs) free(p);
        thumbs.assign(files.size(), 0), tried.assign(files.size(), false);
        visit++;
    }
    void open() {
        std::vector<std::pair<std::string, std::string>> found;
        findPictures("/user/av_contents", found, 0);
        findPictures("/data/orbita/themes", found, 0);
        std::sort(found.rbegin(), found.rend()); // screenshot names start with the date: newest first
        for (auto *p : thumbs) free(p);
        files.assign(1, "");
        for (auto &f : found) files.push_back(f.second);
        thumbs.assign(files.size(), 0), tried.assign(files.size(), false);
        tried[0] = true, row = top = 0, visit++;
        section = ui::web.on ? 1 : 0, custom = webtheme::current();
        webtheme::readThumbs();
    }
    void move(int by) {
        if (row + by >= 0 && row + by < (int)files.size()) row += by;
        if (row / 4 < top) top = row / 4;
        if (row / 4 > top + 2) top = row / 4 - 2;
    }
    bool pump() { // true when a new thumbnail has arrived
        bool arrived = false;
        if (state == 2) {
            if (jobVisit == visit) thumbs[job] = result, arrived = true;
            else free(result);
            state = 0;
        }
        for (int i = top * 4; state == 0 && i < top * 4 + 12 && i < (int)files.size(); i++)
            if (!tried[i]) {
                tried[i] = true, job = i, jobVisit = visit, jobPath = files[i], state = 1;
                pthread_t t;
                pthread_attr_t attr;
                pthread_attr_init(&attr);
                pthread_attr_setstacksize(&attr, 1 << 20);
                if (pthread_create(&t, &attr, work, this)) state = 0;
                else pthread_detach(t);
                pthread_attr_destroy(&attr);
            }
        return arrived;
    }
};
// the two sections at the top of the theme page
static void drawSections(uint32_t *fb, FT_Face f, int section) {
    using namespace ui;
    const char *name[2] = {tr("Pictures", "Картинки"), tr("Custom themes", "Кастомные темы")};
    int x = 560;
    x = icon(fb, f, 0, x, 62);
    for (int i = 0; i < 2; i++) {
        const int w = width(f, 30, name[i]) + 56;
        if (i == section) rrect(fb, x, 56, w, 56, 28, 0xffffff, 255);
        text(fb, f, 30, x + 28, 94, name[i], i == section ? 0x10131c : 0xffffff, i == section ? 255 : 190);
        x += w + 16;
    }
    icon(fb, f, 1, x, 62);
}
static void drawCustomThemes(uint32_t *fb, FT_Face f, const uint32_t *base, const Gallery &g) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    text(fb, f, 48, 96, 100, tr("Theme", "Тема"), 0xffffff, 255);
    text(fb, f, 28, 98, 150, tr("Themes that dress the whole screen", "Темы, которые оформляют весь экран"), 0xffffff, 170);
    drawSections(fb, f, 1);
    const char *name[3] = {tr("Usual look", "Обычный вид"), tr("Spider web", "Паутина"), tr("Forest", "Лес")};
    for (int i = 0; i < 1 + webtheme::THEMES; i++) {
        const int x = 96 + i * 443, y = 196;
        if (i == g.custom) rrect(fb, x - 6, y - 6, THUMB_W + 12, THUMB_H + 12, 8, 0xffffff, 255);
        rrect(fb, x, y, THUMB_W, THUMB_H, 0, 0x243a75, 255);
        if (webtheme::thumb[i])
            for (int j = 0; j < THUMB_H; j++) memcpy(fb + (y + j) * W + x, webtheme::thumb[i] + j * THUMB_W, THUMB_W * 4);
        centered(fb, f, 30, x + THUMB_W / 2, y + THUMB_H + 48, name[i], 0xffffff, 255);
        if (i == webtheme::current()) centered(fb, f, 24, x + THUMB_W / 2, y + THUMB_H + 86, tr("In use", "Сейчас выбрана"), 0x2ecc71, 255);
    }
    int x = icon(fb, f, 2, 96, 996);
    x = text(fb, f, 28, x, 1028, tr("Apply", "Применить"), 0xffffff, 220) + 48;
    x = icon(fb, f, 6, x, 996);
    text(fb, f, 28, x, 1028, tr("Back", "Назад"), 0xffffff, 220);
}
static void drawGallery(uint32_t *fb, FT_Face f, const uint32_t *base, const Gallery &g) {
    using namespace ui;
    if (g.section) { drawCustomThemes(fb, f, base, g); return; }
    memcpy(fb, base, W * H * 4);
    text(fb, f, 48, 96, 100, tr("Theme", "Тема"), 0xffffff, 255);
    text(fb, f, 28, 98, 150, tr("For games and apps without their own background", "Для игр и приложений без своего фона"), 0xffffff, 170);
    drawSections(fb, f, 0);
    for (int i = g.top * 4; i < g.top * 4 + 12 && i < (int)g.files.size(); i++) {
        int x = 96 + i % 4 * 443, y = 196 + (i / 4 - g.top) * 255;
        if (i == g.row) rrect(fb, x - 6, y - 6, THUMB_W + 12, THUMB_H + 12, 8, 0xffffff, 255);
        rrect(fb, x, y, THUMB_W, THUMB_H, 0, i ? 0x10162a : 0x243a75, 255);
        if (!i) centered(fb, f, 30, x + THUMB_W / 2, y + 122, tr("Standard background", "Стандартный фон"), 0xffffff, 255);
        else if (g.thumbs[i])
            for (int j = 0; j < THUMB_H; j++) memcpy(fb + (y + j) * W + x, g.thumbs[i] + j * THUMB_W, THUMB_W * 4);
        else centered(fb, f, 26, x + THUMB_W / 2, y + 122, "...", 0xffffff, 150);
    }
    if (g.files.size() < 2)
        text(fb, f, 30, 96, 520, tr("No pictures. Take a screenshot with SHARE or put files into /data/orbita/themes",
                                    "Картинок нет. Сделайте снимок кнопкой SHARE или положите файлы в /data/orbita/themes"), 0xffffff, 220);
    int x = icon(fb, f, 2, 96, 996);
    x = text(fb, f, 28, x, 1028, tr("Apply", "Применить"), 0xffffff, 220) + 48;
    x = icon(fb, f, 6, x, 996);
    text(fb, f, 28, x, 1028, tr("Back", "Назад"), 0xffffff, 220);
}
