// Console date and time, written the way the system settings ask for
#pragma once
#include <string>
extern "C" {
#include <orbis/Rtc.h>
}
#include <orbis/SystemService.h>

// fills both strings; true when the text changed
static bool readClock(std::string &time, std::string &date) {
    static int dateFormat = -1, timeFormat = -1;
    if (dateFormat < 0) {
        int32_t v = 1;
        dateFormat = sceSystemServiceParamGetInt(ORBIS_SYSTEM_SERVICE_PARAM_ID_DATE_FORMAT, &v) == 0 ? v : 1;
        v = 1;
        timeFormat = sceSystemServiceParamGetInt(ORBIS_SYSTEM_SERVICE_PARAM_ID_TIME_FORMAT, &v) == 0 ? v : 1;
    }
    TimeTable t = {};
    if (sceRtcGetCurrentClockLocalTime(&t) < 0) return false;
    char a[16], b[16];
    if (timeFormat == 0) snprintf(a, sizeof(a), "%d:%02d %s", t.hour % 12 ? t.hour % 12 : 12, t.minute, t.hour < 12 ? "AM" : "PM");
    else snprintf(a, sizeof(a), "%02d:%02d", t.hour, t.minute);
    if (dateFormat == 0) snprintf(b, sizeof(b), "%04d/%02d/%02d", t.year, t.month, t.day);
    else if (dateFormat == 2) snprintf(b, sizeof(b), "%02d/%02d/%04d", t.month, t.day, t.year);
    else snprintf(b, sizeof(b), "%02d.%02d.%04d", t.day, t.month, t.year);
    if (time == a && date == b) return false;
    time = a, date = b;
    return true;
}
