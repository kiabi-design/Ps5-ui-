// Game patches: the same XML files and on/off files that GoldHEN uses
#pragma once
#include <set>
#include "games.h"
#define PATCH_DIR "/data/GoldHEN/patches"

struct Patch { std::string name, note, author, version, file; bool on; };

// the hash GoldHEN's patch plugin uses to name the on/off file
static std::string patchFile(const std::string &title, const std::string &name, const std::string &version,
                             const std::string &xml, const std::string &elf) {
    char input[256]; // the plugin cuts the text at the same length
    snprintf(input, sizeof(input), "%s%s%s%s%s", title.c_str(), name.c_str(), version.c_str(), xml.c_str(), elf.c_str());
    uint64_t hash = 5381;
    for (const char *p = input; *p; p++) hash = hash * 33 ^ (uint32_t)*p;
    char path[128];
    snprintf(path, sizeof(path), PATCH_DIR "/settings/0x%016llx.txt", (unsigned long long)hash);
    return path;
}
static std::string unescape(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        size_t end = s[i] == '&' ? s.find(';', i) : std::string::npos;
        if (end == std::string::npos || end - i > 9) { out += s[i]; continue; }
        std::string e = s.substr(i + 1, end - i - 1);
        uint32_t c = e == "amp" ? '&' : e == "lt" ? '<' : e == "gt" ? '>' : e == "quot" ? '"' : e == "apos" ? '\'' : 0;
        if (e.size() > 1 && e[0] == '#') c = e[1] == 'x' ? strtoul(e.c_str() + 2, 0, 16) : strtoul(e.c_str() + 1, 0, 10);
        if (!c) { out += s[i]; continue; }
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) out += (char)(0xc0 | c >> 6), out += (char)(0x80 | (c & 63));
        else out += (char)(0xe0 | c >> 12), out += (char)(0x80 | (c >> 6 & 63)), out += (char)(0x80 | (c & 63));
        i = end;
    }
    return out;
}
// value of one attribute inside the text of a tag
static std::string attribute(const std::string &tag, const std::string &key) {
    size_t p = 0;
    while (p < tag.size()) {
        size_t eq = tag.find('=', p);
        if (eq == std::string::npos) break;
        size_t a = tag.find_last_not_of(" \t\r\n", eq - 1), b = tag.find_last_of(" \t\r\n", a);
        size_t q = tag.find_first_not_of(" \t\r\n", eq + 1);
        if (q == std::string::npos || (tag[q] != '"' && tag[q] != '\'')) break;
        size_t end = tag.find(tag[q], q + 1);
        if (end == std::string::npos) break;
        if (tag.substr(b + 1, a - b) == key) return unescape(tag.substr(q + 1, end - q - 1));
        p = end + 1;
    }
    return "";
}
static bool readOn(const std::string &file) {
    FILE *f = fopen(file.c_str(), "r");
    int c = f ? fgetc(f) : 0;
    if (f) fclose(f);
    return c == '1';
}
static bool writeOn(const std::string &file, bool on) {
    mkdir(PATCH_DIR, 0777);
    mkdir(PATCH_DIR "/settings", 0777);
    FILE *f = fopen(file.c_str(), "w");
    if (!f) return false;
    bool ok = fputs(on ? "1\n" : "0\n", f) >= 0;
    ok = fclose(f) == 0 && ok;
    chmod(file.c_str(), 0777);
    return ok;
}
// patches for this game version; if none match, all of them (the list shows their versions)
static std::vector<Patch> loadPatches(const std::string &id, const std::string &installed) {
    std::string xml = PATCH_DIR "/xml/" + id + ".xml", text;
    FILE *f = fopen(xml.c_str(), "rb");
    if (!f) return {};
    char chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof(chunk), f)) > 0 && text.size() < (4u << 20);) text.append(chunk, n);
    fclose(f);
    std::vector<Patch> all, matching;
    for (size_t p = 0; (p = text.find('<', p)) != std::string::npos;) {
        if (!text.compare(p, 4, "<!--")) {
            p = text.find("-->", p + 4);
            if (p == std::string::npos) break;
            continue;
        }
        size_t end = p + 1;
        for (char quote = 0; end < text.size(); end++) { // '>' may appear inside quotes
            if (quote) { if (text[end] == quote) quote = 0; }
            else if (text[end] == '"' || text[end] == '\'') quote = text[end];
            else if (text[end] == '>') break;
        }
        std::string tag = text.substr(p, end - p);
        p = end;
        if (tag.compare(0, 9, "<Metadata") || tag.size() < 10 || !strchr(" \t\r\n", tag[9])) continue;
        tag.erase(0, 9);
        std::string version = attribute(tag, "AppVer"), name = attribute(tag, "Name");
        Patch x = {name, attribute(tag, "Note"), attribute(tag, "Author"), version,
                   patchFile(attribute(tag, "Title"), name, version, xml, attribute(tag, "AppElf")), false};
        x.on = readOn(x.file);
        all.push_back(x);
        if (version == installed || !version.compare(0, 4, "mask") || !version.compare(0, 3, "all")) matching.push_back(x);
    }
    return matching.empty() ? all : matching;
}
// laid out like GoldHEN's own patch menu
static void drawPatches(uint32_t *fb, FT_Face f, const uint32_t *base, const ui::Game &g, const std::string &version,
                        const std::vector<Patch> &list, int row, const std::string &error) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    text(fb, f, 52, 96, 100, "\xe2\x98\x85 GoldHEN Patch Menu \xe2\x98\x85", 0xffffff, 255);
    rrect(fb, 64, 130, 1792, 3, 1, 0xffffff, 160);
    centered(fb, f, 32, W / 2, 190, clip(g.name, 50) + " - " + g.id + " v" + version, 0xffffff, 255);
    if (list.empty()) {
        centered(fb, f, 36, W / 2, 460, tr("No patches found for this game", "Для этой игры патчи не найдены"), 0xffffff, 255);
        centered(fb, f, 26, W / 2, 520, std::string(tr("File: ", "Файл: ")) + PATCH_DIR "/xml/" + g.id + ".xml", 0xffffff, 170);
        centered(fb, f, 26, W / 2, 565, tr("Download the patches in GoldHEN first", "Сначала скачайте патчи в GoldHEN"), 0xffffff, 170);
    }
    int top = row < 5 ? 0 : row - 4, y = 220;
    for (int i = top; i < (int)list.size() && y < 860; i++) {
        const Patch &x = list[i];
        bool sel = i == row;
        int h = sel ? 170 : 92;
        if (sel) rrect(fb, 310, y, 1300, h - 6, 14, 0xffffff, 50);
        rrect(fb, 330, y + 14, 60, 60, 12, 0x46557a, 255, g.icon);
        text(fb, f, 32, 420, y + 52, clip(x.name, 62), 0xffffff, 255);
        if (sel) {
            text(fb, f, 24, 420, y + 96, clip(x.note, 90), 0xffffff, 200);
            std::string by = x.author.empty() ? "" : std::string(tr("Author: ", "Автор: ")) + x.author + "   ";
            text(fb, f, 24, 420, y + 134, clip(by + tr("Version: ", "Версия: ") + x.version, 90), 0xffffff, 170);
        } else rrect(fb, 420, y + h - 4, 1170, 2, 1, 0xffffff, 70);
        rrect(fb, 1530, y + 22, 48, 48, 8, x.on ? 0x5b9bf0 : 0xffffff, x.on ? 255 : 80);
        if (x.on)
            for (int k = 0; k < 28; k++) // check mark
                rrect(fb, 1539 + k, y + 22 + (k < 9 ? 22 + k : 31 - (k - 9)), 5, 5, 2, 0xffffff, 255);
        y += h;
    }
    if (!error.empty()) centered(fb, f, 28, W / 2, 940, error, 0xff8080, 255);
    int x = icon(fb, f, 2, 96, 996);
    x = ui::text(fb, f, 28, x, 1028, tr("On / off", "Вкл / выкл"), 0xffffff, 220) + 48;
    x = icon(fb, f, 6, x, 996);
    x = ui::text(fb, f, 28, x, 1028, tr("Back", "Назад"), 0xffffff, 220) + 48;
    ui::text(fb, f, 24, x, 1028, tr("Changes apply the next time the game starts", "Изменения применятся при следующем запуске игры"), 0xffffff, 150);
}
