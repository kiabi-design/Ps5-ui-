// DualShock battery: a sleeping reader thread, the top-bar icons and the widget rows
#pragma once
#include <atomic>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#include <math.h>
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>
#include "battery_parse.h"
#include "ui.h"

extern "C" int sysctlbyname(const char *, void *, size_t *, const void *, size_t);

namespace batt {
static std::atomic<int> pads{0}, users[2], packed[2]; // packed: 0 unknown, else (level + 1) * 2 + charging
static std::atomic<unsigned> changes{0};
static unsigned char *mask[2];
// someone else who wants the log: (text, size, is it the whole buffer)
static void (*listener)(const char *, size_t, bool) = 0;
static int mw[2], mh[2];

// /data/orbita_battery.log only grows while the app runs, so nothing is lost when the
// lines leave the system buffer. A new start of Orbita begins it again.
static void note(const std::string &text) {
    static size_t total = 0;
    if (total > 256 * 1024) return;
    FILE *f = fopen("/data/orbita_battery.log", total ? "a" : "w");
    if (!f) return;
    fputs(text.c_str(), f);
    fclose(f);
    total += text.size();
}
// appends the controller and battery lines that were not there at the previous look
static void record(const char *buf, size_t size) {
    static std::vector<std::string> before;
    std::vector<std::string> now;
    for (size_t i = 0, start = 0; i < size; i++) {
        if (buf[i] != '\n') continue;
        const std::string line(buf + start, i - start);
        start = i + 1;
        if (line.find("Battery ") != std::string::npos || line.find("DeviceId") != std::string::npos ||
            line.find("deviceId : 0x") != std::string::npos)
            now.push_back(line.substr(0, 200));
    }
    // old lines leave from the front: find where the previous list continues
    size_t same = before.size() < now.size() ? before.size() : now.size();
    while (same && !std::equal(before.end() - same, before.end(), now.begin())) same--;
    for (size_t i = same; i < now.size(); i++) note(now[i] + "\n");
    before.swap(now);
}
static void publish(const BatteryState &s, const char *source) {
    for (int i = 0; i < 2; i++) {
        const int v = s.pad[i].level < 0 ? 0 : (s.pad[i].level + 1) * 2 + s.pad[i].charging;
        if (packed[i].exchange(v) != v) changes++;
    }
    static std::string shown;
    const std::string text = std::string("== ") + source + ", controllers " + std::to_string(pads.load()) + ", first " +
                             std::to_string(s.pad[0].level) + ", second " + std::to_string(s.pad[1].level) + "\n";
    if (text != shown) shown = text, note(text);
}
// The kernel's message buffer is read without taking lines away from klog viewers.
// If the console refuses that, listen to GoldHEN's klog server instead.
static void *reader(void *) {
    static char buffer[1 << 20];
    BatteryState state;
    std::string stream;
    int sock = -1, last = 0;
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
    sceNetInit();
    for (;;) {
        const int now = pads;
        if (!now) state = BatteryState();
        const int who[2] = {users[0], users[1]};
        size_t size = sizeof(buffer);
        if (!sysctlbyname("kern.msgbuf", buffer, &size, 0, 0) && size) {
            for (size_t i = 0; i < size; i++) // an empty byte must not cut off the newer lines
                if (!buffer[i]) buffer[i] = '\n';
            record(buffer, size);
            if (listener) listener(buffer, size, true);
            if (now) state.feed(std::string(buffer, size), now, who);
            publish(state, "kern.msgbuf");
            sleep(2);
            continue;
        }
        if (sock < 0) {
            sock = sceNetSocket("orbitaklog", 2 /* IPv4 */, 1 /* stream */, 0);
            struct { uint8_t len, family; uint16_t port; uint32_t address; char zero[8]; } to = {};
            to.len = sizeof(to), to.family = 2, to.port = sceNetHtons(3232), to.address = sceNetHtonl(0x7f000001);
            if (sock >= 0 && sceNetConnect(sock, (OrbisNetSockaddr *)&to, sizeof(to)) < 0) sceNetSocketClose(sock), sock = -1;
            if (sock < 0) { sleep(10); continue; }
        }
        const int n = sceNetRecv(sock, buffer, 4096, 0); // sleeps until there are new lines
        if (n <= 0) { sceNetSocketClose(sock), sock = -1; sleep(5); continue; }
        stream.append(buffer, n);
        if (listener) listener(buffer, n, false);
        note(std::string(buffer, n).find("Battery ") != std::string::npos ? std::string(buffer, n) : std::string());
        const int count = pads;
        if (count != last) last = count;
        if (count) state.feed(stream, count, who);
        publish(state, "klog:3232");
        if (stream.size() > 8192) stream.erase(0, stream.size() - 4096);
    }
    return 0;
}
static void load(const std::string &dir) { // before the jailbreak, while /app0 is reachable
    const char *name[2] = {"pad.png", "bolt.png"};
    for (int i = 0, c; i < 2; i++) mask[i] = stbi_load((dir + name[i]).c_str(), &mw[i], &mh[i], &c, 4);
}
static void start() {
    pthread_t t;
    if (!pthread_create(&t, 0, reader, 0)) pthread_detach(t);
}
// picture "kind" (0 controller, 1 lightning) scaled to width w, in one colour; returns nothing if missing
static void image(uint32_t *fb, int kind, int x, int y, int w, uint32_t color, int alpha) {
    if (!mask[kind]) return;
    const int sw = mw[kind], sh = mh[kind], h = sh * w / sw;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            unsigned sum = 0, n = 0;
            for (int v = j * sh / h; v <= ((j + 1) * sh - 1) / h; v++)
                for (int u = i * sw / w; u <= ((i + 1) * sw - 1) / w; u++, n++) sum += mask[kind][(v * sw + u) * 4 + 3];
            if (n) ui::put(fb, x + i, y + j, color, sum / n * alpha / 255);
        }
}
static const uint32_t GREY = 0xb6bac5, GREEN = 0x3cc87d, RED = 0xe85a50;
static uint32_t colorOf(int level, bool charging) {
    return charging ? GREEN : level >= 0 && level <= 20 ? RED : GREY;
}
static bool low() {
    for (int i = 0; i < 2 && i < pads; i++) {
        const int v = packed[i];
        if (v && !(v & 1) && v / 2 - 1 <= 20) return true;
    }
    return false;
}
// changes when the screen has to be drawn again for blinking: for 2 s out of every 10
static int blink(uint64_t us) {
    if (!low()) return 0;
    const int t = (int)(us / 1000 % 10000);
    return t < 2000 ? (t / 400) % 2 : 0;
}
// above the clock: the first controller over the hours, the second over the minutes
static void drawTop(uint32_t *fb, FT_Face f, int phase) {
    const std::string &time = ui::clockTime;
    const size_t colon = time.find(':');
    if (colon == std::string::npos) return;
    const int left = 1856 - ui::width(f, 42, time);
    const int centre[2] = {left + ui::width(f, 42, time.substr(0, colon)) / 2,
                           left + ui::width(f, 42, time.substr(0, colon + 1)) + ui::width(f, 42, time.substr(colon + 1, 2)) / 2};
    for (int i = 0; i < 2 && i < pads; i++) {
        const int v = packed[i], level = v ? v / 2 - 1 : -1;
        const bool charging = v & 1, red = v && !charging && level <= 20;
        const int alpha = red && phase ? 45 : 150; // dim, so that it does not stand out
        const int w = 38, h = mask[0] ? mh[0] * w / mw[0] : 26;
        image(fb, 0, centre[i] - w / 2, 30 - h / 2, w, colorOf(level, charging), alpha);
        if (charging) image(fb, 1, centre[i] + w / 2 - 4, 26, 11, GREEN, 230);
    }
}
// the charge in the widget: four parts, so that 85..100 look the same; lightning while charging
static void bar(uint32_t *fb, int y, int slot, int alpha) {
    const int v = packed[slot], level = v ? v / 2 - 1 : -1;
    const bool charging = v & 1;
    const int parts = level < 0 ? 0 : level <= 25 ? 1 : (level + 24) / 25;
    const uint32_t c = colorOf(level, charging);
    for (int k = 0; k < 4; k++)
        ui::rrect(fb, 764 + k * 104, y - 6, 96, 12, 6, k < parts ? c : 0x808898, k < parts ? alpha : alpha * 70 / 255);
    if (charging) image(fb, 1, 1184, y - 14, 18, GREEN, alpha);
}
static void icon(uint32_t *fb, int y, int slot, bool on, int alpha) { // slot < 0: charge not followed
    const int v = on && slot >= 0 ? (int)packed[slot] : 0;
    const int w = 38, h = mask[0] ? mh[0] * w / mw[0] : 26;
    image(fb, 0, 712, y - h / 2, w, v ? colorOf(v / 2 - 1, v & 1) : GREY, on ? alpha : alpha / 3);
}
}
