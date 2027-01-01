// Download and installation tasks from the system's log lines. No console headers: it also builds on a PC.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
#include <algorithm>

struct Task {
    unsigned id = 0;
    uint64_t total = 0, done = 0; // bytes; total 0: not said yet
    unsigned rest = 0;            // seconds left, 0: not said
    bool paused = false, finished = false;
    int error = 0, misses = 0;    // the progress could not be asked, and how many times in a row
    unsigned failed = 0;          // the installation ended with this error
    long long over = 0;           // when it finished or failed
    std::string title, name;      // title id once the system says it; its name, filled by the screen
    void end(bool ok, unsigned why = 0) {
        finished = ok, failed = why, over = ok || why ? (long long)time(0) : 0;
    }
};
struct TaskList {
    std::vector<Task> tasks;
    std::vector<std::string> before; // lines of the previous look at the whole buffer

    static bool ours(const std::string &line) {
        if (line.find("[BGFT] task(") != std::string::npos) return true;
        const size_t p = line.find("Task ");
        if (p == std::string::npos || line.size() < p + 16 || line.compare(p + 13, 3, " : ")) return false;
        return line.find_first_not_of("0123456789abcdefABCDEF", p + 5) == p + 13;
    }
    Task *find(unsigned id) {
        for (auto &t : tasks)
            if (t.id == id) return &t;
        return 0;
    }
    Task &need(unsigned id) {
        if (Task *t = find(id)) return *t;
        if (tasks.size() >= 8) tasks.erase(tasks.begin());
        tasks.push_back(Task());
        tasks.back().id = id;
        return tasks.back();
    }
    static uint64_t number(const std::string &s, size_t p) { return strtoull(s.c_str() + p, 0, 10); }
    // Lines as the console writes them:
    //   Task 00000adb : 0000008256403288 [type=1,subtype=6,slot=00] : started
    //   Task 00000adb : ...(12807 msec) [type=1,...] : ended (state=3,runstate=4,error=0x0)
    //   [BGFT] task(00000adb) tx started (524288/15532032)    also "tx stopped"
    //   [BGFT] task(00000adb) prepromote ready (IFPS00001, /user/bgft/task/00000adb/app.pkg)
    // Type 3 is the system's helper beside a real task and is not shown.
    void line(const std::string &s) {
        size_t p = s.find("[BGFT] task(");
        const bool detail = p != std::string::npos;
        if (!detail) p = s.find("Task ");
        const unsigned id = (unsigned)strtoul(s.c_str() + p + (detail ? 12 : 5), 0, 16);
        const std::string rest = s.substr(std::min(s.size(), p + (detail ? 21 : 16)));
        auto has = [&](const char *w) { return rest.find(w) != std::string::npos; };
        if (!detail) {
            if (has("delet")) {
                for (size_t i = 0; i < tasks.size(); i++)
                    if (tasks[i].id == id) tasks.erase(tasks.begin() + i--);
            } else if (has("[type=") && has("] : started")) {
                if (!has("[type=3,")) need(id).paused = false, need(id).end(false);
            } else if (has("] : ended (")) {
                const size_t e = rest.find("error=0x");
                const unsigned why = e == std::string::npos ? 0 : (unsigned)strtoul(rest.c_str() + e + 8, 0, 16);
                if (Task *t = why ? find(id) : 0) t->end(false, why);
            }
            return;
        }
        Task &t = need(id);
        const bool started = has("tx started ("), stopped = has("tx stopped (");
        if (started || stopped) {
            const size_t open = rest.find('('), slash = rest.find('/', open);
            if (slash == std::string::npos) return;
            const uint64_t done = number(rest, open + 1), total = number(rest, slash + 1);
            if (!total) return;
            t.total = total, t.done = done > total ? total : done;
            t.paused = stopped && done < total;
            if (done >= total) t.end(true);
        }
        const size_t ready = rest.find("prepromote ready (");
        if (ready != std::string::npos && rest.size() >= ready + 27) t.title = rest.substr(ready + 18, 9);
    }
    static std::vector<std::string> pick(const char *buf, size_t size) {
        std::vector<std::string> out;
        for (size_t i = 0, start = 0; i < size; i++) {
            if (buf[i] != '\n') continue;
            const std::string s(buf + start, i - start);
            start = i + 1;
            if (ours(s)) out.push_back(s.substr(0, 200));
        }
        return out;
    }
    // the whole system buffer: only the lines that were not there before are taken
    std::vector<std::string> snapshot(const char *buf, size_t size) {
        std::vector<std::string> now = pick(buf, size), fresh;
        size_t same = std::min(before.size(), now.size());
        while (same && !std::equal(before.end() - same, before.end(), now.begin())) same--;
        for (size_t i = same; i < now.size(); i++) line(now[i]), fresh.push_back(now[i]);
        before.swap(now);
        return fresh;
    }
};
