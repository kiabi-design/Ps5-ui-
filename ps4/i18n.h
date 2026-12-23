// Interface language follows the console: Russian, otherwise English
#pragma once
#include <stdint.h>
#include <orbis/SystemService.h>

static bool g_russian = false;
static int g_language = -1; // system language number, used for localized game titles

static void initLanguage() {
    int32_t lang = -1;
    if (sceSystemServiceParamGetInt(ORBIS_SYSTEM_SERVICE_PARAM_ID_LANG, &lang) == 0) g_language = lang;
    g_russian = g_language == 8; // 8 = Russian
}
static const char *tr(const char *en, const char *ru) { return g_russian ? ru : en; }
