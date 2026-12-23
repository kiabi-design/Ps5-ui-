// PS5-like interface sounds: raw 48 kHz 16-bit stereo, mixed in a thread of its own
#pragma once
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <string>
#include <vector>
#define MUTE "/user/data/ifps5_mute"

// declared here; the functions come from libSceAudioOut
extern "C" int32_t sceAudioOutInit(void);
extern "C" int32_t sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t frames, uint32_t rate, uint32_t format);
extern "C" int32_t sceAudioOutOutput(int32_t handle, const void *samples);
extern "C" int32_t sceAudioOutClose(int32_t handle);

namespace sfx {
enum Sound { NAV, ENTER, BACK, PROMPT, PROMPT_ENTER, PROMPT_BACK, WIDGETS_ON, WIDGETS_OFF, COUNT, NONE };
const int FRAMES = 256;
static std::vector<int16_t> data[COUNT];
struct Voice { int sound; size_t pos; };
static Voice voice[4] = {{NONE, 0}, {NONE, 0}, {NONE, 0}, {NONE, 0}};
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static bool enabled = true;

static void play(Sound s) {
    if (!enabled || s >= COUNT || data[s].empty()) return;
    pthread_mutex_lock(&lock);
    int pick = 0; // the same sound restarts; else a free voice; else the one furthest along
    for (int i = 0; i < 4; i++) {
        if (voice[i].sound == s) { pick = i; break; }
        if (voice[pick].sound != NONE && (voice[i].sound == NONE || voice[i].pos > voice[pick].pos)) pick = i;
    }
    voice[pick] = {s, 0};
    pthread_mutex_unlock(&lock);
}
static void *mixer(void *) {
    static int16_t out[FRAMES * 2];
    int port = -1;
    for (;;) {
        if (port < 0) {
            port = sceAudioOutOpen(0xff, 0, 0, FRAMES, 48000, 1); // system user, main port, 16-bit stereo
            if (port < 0) {
                sleep(1);
                continue;
            }
        }
        int mix[FRAMES * 2] = {0};
        pthread_mutex_lock(&lock);
        for (auto &v : voice) {
            if (v.sound == NONE) continue;
            const std::vector<int16_t> &d = data[v.sound];
            for (int i = 0; i < FRAMES * 2 && v.pos < d.size(); i++) mix[i] += d[v.pos++];
            if (v.pos >= d.size() || !enabled) v.sound = NONE;
        }
        pthread_mutex_unlock(&lock);
        for (int i = 0; i < FRAMES * 2; i++) out[i] = mix[i] > 32767 ? 32767 : mix[i] < -32768 ? -32768 : mix[i];
        if (sceAudioOutOutput(port, out) < 0) sceAudioOutClose(port), port = -1; // reopen, e.g. after rest mode
    }
    return 0;
}
static void start(const std::string &dir) { // call before the jailbreak, while /app0 is reachable
    const char *name[COUNT] = {"nav", "enter", "back", "prompt", "prompt_enter", "prompt_back", "widgets_on", "widgets_off"};
    for (int i = 0; i < COUNT; i++) {
        FILE *f = fopen((dir + name[i] + ".pcm").c_str(), "rb");
        if (!f) continue;
        int16_t block[4096];
        size_t n;
        while ((n = fread(block, 2, 4096, f)) > 0) data[i].insert(data[i].end(), block, block + n);
        fclose(f);
    }
    sceAudioOutInit();
    pthread_t t;
    if (!pthread_create(&t, 0, mixer, 0)) pthread_detach(t);
}
static void loadSetting() { enabled = access(MUTE, F_OK) != 0; } // after the jailbreak
static void setEnabled(bool on) {
    enabled = on;
    if (on) unlink(MUTE);
    else {
        int f = open(MUTE, O_WRONLY | O_CREAT, 0777);
        if (f >= 0) close(f);
    }
}
}
