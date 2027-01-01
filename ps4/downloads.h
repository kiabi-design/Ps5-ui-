// Downloads and installations: found in the system log, their progress asked from the download service
#pragma once
#include <atomic>
#include <pthread.h>
#include <unistd.h>
#include "downloads_parse.h"
#include "system.h"

#define BGFT_TRY "/user/data/ifps5_bgft_try"           // there: asking the service once closed the app

namespace downloads {
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static TaskList list;
static std::atomic<unsigned> changes{0};
static std::atomic<bool> watching{false}; // the panel is open: ask more often

// called by the log reader; "whole": the full buffer, otherwise only new text
static void feed(const char *buf, size_t size, bool whole) {
    static bool old = true; // the first full look is history: what ended there is not shown
    bool fresh = false;
    pthread_mutex_lock(&lock);
    if (whole) {
        fresh = !list.snapshot(buf, size).empty();
        if (old)
            for (auto &t : list.tasks)
                if (t.over) t.over = 1;
        old = false;
    } else {
        static std::string rest;
        rest.append(buf, size);
        const size_t end = rest.rfind('\n');
        if (end != std::string::npos) {
            for (auto &s : TaskList::pick(rest.data(), end + 1)) list.line(s), fresh = true;
            rest.erase(0, end + 1);
        }
        if (rest.size() > 4096) rest.clear();
    }
    pthread_mutex_unlock(&lock);
    if (fresh) changes++;
}
static std::vector<Task> tasks() {
    pthread_mutex_lock(&lock);
    std::vector<Task> out;
    for (auto &t : list.tasks) // finished and failed ones leave the panel after two minutes
        if (!t.over || time(0) - t.over < 120) out.push_back(t);
    pthread_mutex_unlock(&lock);
    return out;
}
// layout of the answer: flatz's bgft.h, where the four sizes are 64 bits wide
struct Progress {
    uint32_t bits;
    int32_t error;
    uint64_t length, done, lengthTotal, doneTotal;
    uint32_t index, count, rest, restTotal;
    int32_t preparing, copied;
    uint64_t spare[24]; // in case the console writes more
};
static void *ask(void *) {
    const char *lib = "/system/common/lib/libSceBgft.sprx";
    int (*start)(void *) = 0;
    int (*progress)(int, Progress *) = 0;
    for (;;) {
        sleep(watching ? 1 : 5);
        std::vector<Task> now = tasks();
        bool any = false;
        for (auto &t : now) any = any || !t.over;
        if (!any) continue;
        if (!progress) {
            if (access(BGFT_TRY, F_OK) == 0) return 0; // it closed the app last time
            if (FILE *f = fopen(BGFT_TRY, "w")) fclose(f);
            start = (int (*)(void *))sym(lib, "sceBgftServiceIntInit");
            progress = (int (*)(int, Progress *))sym(lib, "sceBgftServiceIntDownloadGetProgress");
            if (!start || !progress) { unlink(BGFT_TRY); return 0; }
            static uint8_t heap[1 << 20];
            struct { void *heap; size_t size; } init = {heap, sizeof(heap)};
            start(&init);
        }
        for (auto &t : now) {
            if (t.over) continue;
            static Progress p;
            memset(&p, 0, sizeof(p));
            const int r = progress((int)t.id, &p);
            unlink(BGFT_TRY); // it answered without closing the app
            pthread_mutex_lock(&lock);
            if (Task *real = list.find(t.id)) {
                const Task was = *real;
                real->error = r;
                real->misses = r ? real->misses + 1 : 0;
                if (real->misses >= 3) real->over = 1; // the service does not know it: not shown
                if (!r && p.error) real->end(false, p.error);
                else if (!r && p.lengthTotal && p.doneTotal <= p.lengthTotal) {
                    real->total = p.lengthTotal, real->done = p.doneTotal, real->rest = p.restTotal;
                    if (p.doneTotal == p.lengthTotal) real->end(true);
                }
                if (was.done != real->done || was.error != real->error || was.over != real->over) changes++;
            }
            pthread_mutex_unlock(&lock);
        }
    }
    return 0;
}
static void start() {
    static bool started = false;
    if (started) return;
    started = true;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1 << 20);
    pthread_t t;
    if (!pthread_create(&t, &attr, ask, 0)) pthread_detach(t);
    pthread_attr_destroy(&attr);
}
}
