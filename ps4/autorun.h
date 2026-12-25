// Puts autostart.bin where the HENs look for it and switches AutoRun on for it
#pragma once
#include "games.h"
#include "hen_ini.h"
#define AUTOSTART_OFF "/user/data/ifps5_autostart_off"

static std::string readText(const std::string &path) {
    std::string out;
    FILE *f = fopen(path.c_str(), "rb");
    char b[4096];
    for (size_t n; f && (n = fread(b, 1, sizeof(b), f)) > 0;) out.append(b, n);
    if (f) fclose(f);
    return out;
}
static bool writeText(const std::string &path, const std::string &text) { // write aside, then replace
    const std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = fclose(f) == 0 && ok;
    return ok && rename(tmp.c_str(), path.c_str()) == 0;
}
// "fresh" is true when something was added just now
static bool installAutostart(bool &fresh) {
    const std::string from = "/mnt/sandbox/pfsmnt/" APP_ID "-app0/payload/autostart.bin";
    bool any = false;
    fresh = false;
    struct Hen { const char *home, *dir, *file, *entry; std::string (*add)(std::string, const std::string &); };
    const Hen hens[2] = {
        {"/data/GoldHEN", "/data/payloads", "/data/payloads/orbita.bin", "/data/payloads/orbita.bin", goldhenAutorun},
        {"/data/nexHEN", "/data/nexHEN/payloads", "/data/nexHEN/payloads/orbita.elf", "orbita.elf", nexhenAutorun}};
    for (const Hen &h : hens) {
        if (access(h.home, F_OK) != 0) continue; // this HEN has never run here
        mkdir(h.dir, 0777);
        if (!sameFile(from, h.file) && !copy(from, h.file)) continue;
        const std::string ini = std::string(h.home) + "/payloads.ini", old = readText(ini), now = h.add(old, h.entry);
        if (now != old) {
            if (!writeText(ini, now)) continue;
            fresh = true;
        }
        any = true;
    }
    return any;
}
