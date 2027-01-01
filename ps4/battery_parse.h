// DualShock battery from the system's log lines. No console headers: it also builds on a PC.
#pragma once
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>

// DeviceId looks like 0x230302: the front part changes between connections,
// the last byte (0, 1, 2 ...) tells apart the controllers that are on together.
struct PadPower { int level = -1; bool charging = false; };
struct BatteryState {
    PadPower pad[2]; // the first two controllers, as the screen shows them
    struct Device {
        PadPower power;
        unsigned id = 0, owner = 0; // full DeviceId; signed-in user, 0 if not said
        unsigned order = 0;         // when it was last heard of; 0: not there
    } known[256];                   // by that last byte
    unsigned at = 0;
    std::string trace; // every battery report in the text read last, for the log file

    // "users" are the signed-in users of the first two connected controllers.
    void choose(int pads, const int *users = 0) {
        // only as many devices as there are controllers: the ones heard of last
        std::vector<int> there;
        for (int i = 0; i < 256; i++)
            if (known[i].order) there.push_back(i);
        std::sort(there.begin(), there.end(), [&](int a, int b) { return known[a].order > known[b].order; });
        if ((int)there.size() > pads) there.resize(pads < 0 ? 0 : pads);
        std::sort(there.begin(), there.end());
        const int rows = pads < 2 ? pads : 2;
        int row[2] = {-1, -1};
        for (int r = 0; users && r < rows; r++) // the system said whose controller it is
            for (size_t i = 0; i < there.size(); i++)
                if (there[i] >= 0 && known[there[i]].owner && known[there[i]].owner == (unsigned)users[r]) {
                    row[r] = there[i], there[i] = -1;
                    break;
                }
        for (int r = 0; r < rows; r++) // otherwise by number
            for (size_t i = 0; row[r] < 0 && i < there.size(); i++)
                if (there[i] >= 0) row[r] = there[i], there[i] = -1;
        for (int r = 0; r < 2; r++) pad[r] = row[r] < 0 ? PadPower() : known[row[r]].power;
    }
    static unsigned hexAfter(const std::string &line, const char *key) {
        const size_t p = line.find(key);
        return p == std::string::npos ? 0 : (unsigned)strtoull(line.c_str() + p + strlen(key), 0, 16);
    }
    // the lines are taken in order, so a controller switched off forgets its charge
    void feed(const std::string &log, int pads, const int *users = 0) {
        trace.clear();
        unsigned reportId = 0; // DeviceId and status of the report being read
        int status = -1;
        size_t idAt = 0, statusAt = 0;
        for (size_t start = 0, end; (end = log.find('\n', start)) != std::string::npos; start = end + 1) {
            const std::string line = log.substr(start, end - start);
            const unsigned id = hexAfter(line, "DeviceId:");
            if (id) {
                reportId = id, idAt = start;
                Device &d = known[id & 0xff];
                const bool controller = line.find("ubType:2]") != std::string::npos; // subType / SubType
                if (controller && line.find("_DEVICE_ADDED ") != std::string::npos) d = Device(), d.id = id, d.order = ++at;
                if (controller && line.find("_DEVICE_REMOVED ") != std::string::npos && (!d.id || d.id == id)) d = Device();
                const unsigned owner = hexAfter(line, "UserId:");
                if (owner && owner != ~0u && d.order && d.id == id) d.owner = owner;
                if (owner && owner != ~0u && !d.order && line.find("[Assign]") != std::string::npos) d.id = id, d.owner = owner, d.order = ++at;
            }
            const size_t s = line.find("Battery status : "), l = line.find("Battery level : ");
            if (s != std::string::npos) status = atoi(line.c_str() + s + 17), statusAt = start;
            if (l == std::string::npos) continue;
            const int level = atoi(line.c_str() + l + 16);
            if (!reportId || status < 0 || start - statusAt > 200 || start - idAt > 600) continue;
            trace += "DeviceId " + std::to_string(reportId) + " status " + std::to_string(status) + " level " + std::to_string(level) + "\n";
            if (trace.size() > 1500) trace.erase(0, trace.find('\n') + 1);
            if (level < 0 || level > 100) continue;
            Device &d = known[reportId & 0xff];
            if (d.id != reportId) d = Device(), d.id = reportId;
            d.power.level = level, d.power.charging = status == 1, d.order = ++at;
        }
        choose(pads, users);
    }
};
