// Rename (inside this app), on-screen keyboard, uninstall
#pragma once
#include <orbis/ImeDialog.h>
#include <orbis/CommonDialog.h>
#include <orbis/Sysmodule.h>
#include "games.h"
#define NAMES "/user/data/ifps5_names.txt"

static void applyNames(std::vector<ui::Game> &games) { // later lines win
    FILE *f = fopen(NAMES, "r");
    char line[512];
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (strlen(line) > 10 && line[9] == '=')
            for (auto &g : games)
                if (!g.id.compare(0, 9, line, 9)) g.name = line + 10;
    }
    if (f) fclose(f);
}
template <class F>
static std::string keyboard(int user, const char *title, F present) { // keeps presenting frames while open
    static uint16_t heading[64];
    memset(heading, 0, sizeof(heading));
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)title; *p && n < 63; n++) { // UTF-8 (Latin, Cyrillic) to UTF-16
        if (*p < 0x80) heading[n] = *p++;
        else heading[n] = (p[0] & 0x1f) << 6 | (p[1] & 0x3f), p += 2;
    }
    static uint16_t text[65];
    memset(text, 0, sizeof(text));
    OrbisImeDialogSetting s = {};
    s.userId = user;
    s.title = (const wchar_t *)heading;
    s.maxTextLength = 64;
    s.inputTextBuffer = (wchar_t *)text; // the system uses UTF-16
    if (sceImeDialogInit(&s, 0) < 0) return "";
    while ((int)sceImeDialogGetStatus() == 1) present();
    OrbisDialogResult r = {};
    sceImeDialogGetResult(&r);
    sceImeDialogTerm();
    std::string out;
    if ((int)r.endstatus != 0) return out;
    for (int i = 0; text[i]; i++) {
        unsigned c = text[i];
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) out += (char)(0xc0 | c >> 6), out += (char)(0x80 | (c & 63));
        else out += (char)(0xe0 | c >> 12), out += (char)(0x80 | (c >> 6 & 63)), out += (char)(0x80 | (c & 63));
    }
    return out;
}
static bool uninstall(const std::string &id) {
    if (!id.compare(0, 4, "NPXS")) return false; // system titles cannot be uninstalled
    const char *lib = "/system/common/lib/libSceAppInstUtil.sprx";
    int (*init)() = (int (*)())sym(lib, "sceAppInstUtilInitialize");
    int (*del)(const char *) = (int (*)(const char *))sym(lib, "sceAppInstUtilAppUnInstall");
    return init && del && init() >= 0 && del(id.c_str()) == 0;
}
