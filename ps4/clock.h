// Console date and time, written the way the system settings ask for
#pragma once
#include <string>
#include <stdio.h>
#include <time.h>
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
static long long minutesSince1970(int y, int m, int d, int h, int min) {
    y -= m <= 2;
    int era = y / 400, yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return days * 1440 + h * 60 + min;
}
// "2026-12-12T21:57:46.00Z" (UTC, as the trophy database keeps it) in console time; "" if there is no real date
static std::string localStamp(const std::string &utc) {
    int y, m, d, h, min;
    if (sscanf(utc.c_str(), "%d-%d-%dT%d:%d", &y, &m, &d, &h, &min) != 5 || y < 2000) return "";
    long long shift = 0; // today's time zone offset, to the nearest quarter of an hour
    TimeTable now = {};
    if (sceRtcGetCurrentClockLocalTime(&now) >= 0) {
        long long diff = minutesSince1970(now.year, now.month, now.day, now.hour, now.minute) - (long long)(::time(0) / 60);
        shift = (diff + (diff < 0 ? -7 : 7)) / 15 * 15;
    }
    long long t = minutesSince1970(y, m, d, h, min) + shift;
    long long z = t / 1440 + 719468, era = z / 146097, doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153;
    int day = doy - (153 * mp + 2) / 5 + 1, month = mp < 10 ? mp + 3 : mp - 9, year = yoe + era * 400 + (month <= 2);
    int hour = t % 1440 / 60, minute = t % 60;
    int32_t df = 1, tf = 1;
    sceSystemServiceParamGetInt(ORBIS_SYSTEM_SERVICE_PARAM_ID_DATE_FORMAT, &df);
    sceSystemServiceParamGetInt(ORBIS_SYSTEM_SERVICE_PARAM_ID_TIME_FORMAT, &tf);
    char a[24], b[24];
    if (df == 0) snprintf(a, sizeof(a), "%04d/%02d/%02d", year, month, day);
    else if (df == 2) snprintf(a, sizeof(a), "%02d/%02d/%04d", month, day, year);
    else snprintf(a, sizeof(a), "%02d.%02d.%04d", day, month, year);
    if (tf == 0) snprintf(b, sizeof(b), "%d:%02d %s", hour % 12 ? hour % 12 : 12, minute, hour < 12 ? "AM" : "PM");
    else snprintf(b, sizeof(b), "%02d:%02d", hour, minute);
    return std::string(a) + "  " + b;
}
