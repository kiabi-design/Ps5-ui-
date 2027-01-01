// Loads the pictures of the custom themes ("Spider web", "Forest") and remembers the chosen one.
#pragma once
#include <stdio.h>
#include <unistd.h>
#include "ui.h"
#define WEB_THEME_FILE "/user/data/ifps5_webtheme" // there: a theme is on; "2" inside: the forest

namespace webtheme {
const int THEMES = 2;
static uint32_t back[ui::W * ui::H];
static uint32_t *thumb[THEMES + 1] = {}; // 400 x 225, for the theme list

// The package (/app0) cannot be opened after the jailbreak, so the files are kept
// in memory from the start, still packed, and unpacked when a theme is wanted.
static const char *const FOLDERS[THEMES + 1] = {"", "webtheme/", "forest/"};
static const char *const WEB_PICTURES[] = {"background.jpg", "home.png", "edges.png", "tile.png", "tile2.png", "chosen.png", "corner.png", "thumb.jpg", "play.png", "more.png"};
static std::map<std::string, std::vector<unsigned char>> files;
static void preload(const std::string &assets) { // call before the jailbreak
    for (int id = 1; id <= THEMES; id++)
        for (const char *name : WEB_PICTURES) {
            const std::string key = std::string(FOLDERS[id]) + name;
            FILE *f = fopen((assets + key).c_str(), "rb");
            if (!f) continue;
            std::vector<unsigned char> &data = files[key];
            unsigned char part[65536];
            for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) data.insert(data.end(), part, part + n);
            fclose(f);
        }
}
static bool read(ui::Layer &l, int id, const char *name) {
    l = ui::Layer(); // a picture the theme does not have must not stay from the other one
    int w, h, c;
    const std::vector<unsigned char> &data = files[std::string(FOLDERS[id]) + name];
    if (data.empty()) return false;
    unsigned char *p = stbi_load_from_memory(data.data(), (int)data.size(), &w, &h, &c, 4);
    if (!p) return false;
    l.w = w, l.h = h, l.px.resize((size_t)w * h);
    for (size_t i = 0; i < l.px.size(); i++)
        l.px[i] = (uint32_t)p[i * 4 + 3] << 24 | p[i * 4] << 16 | p[i * 4 + 1] << 8 | p[i * 4 + 2];
    stbi_image_free(p);
    l.index();
    return true;
}
// the pictures are read when the theme is wanted
static bool load(int id) {
    if (ui::web.id == id) return true;
    ui::Layer bg;
    if (id < 1 || id > THEMES || !read(bg, id, "background.jpg") || bg.w != ui::W || bg.h != ui::H) return false;
    for (size_t i = 0; i < bg.px.size(); i++) back[i] = bg.px[i] & 0xffffff;
    read(ui::web.home, id, "home.png"), read(ui::web.edges, id, "edges.png");
    read(ui::web.tile, id, "tile.png"), read(ui::web.tile2, id, "tile2.png");
    read(ui::web.chosen, id, "chosen.png"), read(ui::web.corner, id, "corner.png");
    read(ui::web.play, id, "play.png"), read(ui::web.more, id, "more.png");
    ui::web.pad = id == 2 ? 18.f / 128 : 0;
    for (int i = 0; i < 4; i++) ui::bake(ui::web.ready[i], i < 2 ? ui::web.tile : ui::web.tile2, 128, i % 2);
    ui::bake(ui::web.big, ui::web.chosen, 220, false);
    ui::web.back = back, ui::web.id = id;
    return true;
}
static int current() { return ui::web.on ? ui::web.id : 0; }
static void readThumbs() {
    static uint32_t pixels[THEMES][400 * 225];
    for (int id = 1; id <= THEMES; id++) {
        ui::Layer l;
        if (thumb[id] || !read(l, id, "thumb.jpg") || l.w != 400 || l.h != 225) continue;
        for (int i = 0; i < 400 * 225; i++) pixels[id - 1][i] = l.px[i] & 0xffffff;
        thumb[id] = pixels[id - 1];
    }
}
static bool set(int id) { // 0: the usual look
    if (id && !load(id)) return false;
    ui::web.on = id != 0;
    if (!id) unlink(WEB_THEME_FILE);
    else if (FILE *f = fopen(WEB_THEME_FILE, "w")) fprintf(f, "%d", id), fclose(f);
    return true;
}
static void restore() { // at start; an empty file is from the version with the web only
    FILE *f = fopen(WEB_THEME_FILE, "r");
    if (!f) return;
    int id = 1;
    if (fscanf(f, "%d", &id) != 1) id = 1;
    fclose(f);
    if (load(id)) ui::web.on = true;
}
}
