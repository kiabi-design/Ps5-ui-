// Is there a newer release on GitHub? Asked in a thread; certificates are always verified.
#pragma once
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <string>
#include <orbis/Sysmodule.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Http.h>
#include "cacerts.h"
#include "version.h" // written by build.sh: APP_VERSION, UPDATE_REPO

// "2.15" or "v2.15" as one number; -1 for anything else
static int versionNumber(const std::string &s) {
    const char *p = s.c_str();
    if (*p == 'v' || *p == 'V') p++;
    int major = 0, minor = 0, end = 0;
    if (sscanf(p, "%2d.%2d%n", &major, &minor, &end) != 2 || p[end] || major < 0 || minor < 0) return -1;
    return major * 100 + minor;
}
// the value of "tag_name" in GitHub's answer
static std::string tagName(const std::string &json) {
    size_t p = json.find("\"tag_name\"");
    if (p == std::string::npos) return "";
    p = json.find_first_not_of(" \t\r\n:", p + 10);
    if (p == std::string::npos || json[p] != '"') return "";
    size_t end = json.find('"', p + 1);
    return end == std::string::npos || end - p > 16 ? "" : json.substr(p + 1, end - p - 1);
}

struct UpdateCheck {
    std::atomic<int> state{0}; // 0 idle, 1 asking, 2 answered
    std::string latest;        // empty when the check failed
    int error = 0;             // HTTP status or system error code
    uint32_t verify = 0;       // why the certificate was refused (flags from the console)

    // the console keeps pointers to these, so they stay for as long as the app runs
    static int trust(int http) {
        const int count = sizeof(CA_LIST) / sizeof(CA_LIST[0]);
        static SslPem pem[count];
        static SslPem *list[count];
        for (int i = 0; i < count; i++) pem[i] = {CA_LIST[i], strlen(CA_LIST[i])}, list[i] = &pem[i];
        return sceHttpsLoadCert(http, count, list, 0, 0);
    }

    static int context() { // network, TLS and HTTP libraries, started once
        static int http = 0;
        if (http > 0) return http;
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
        sceNetInit();
        int net = sceNetPoolCreate("orbita", 16 * 1024, 0);
        if (net < 0) return net;
        int ssl = sceSslInit(304 * 1024);
        if (ssl < 0) return ssl;
        int ctx = sceHttpInit(net, ssl, 256 * 1024);
        if (ctx < 0) return ctx;
        int loaded = trust(ctx);
        if (loaded < 0) return loaded;
        return http = ctx;
    }
    int ask(std::string &answer) { // 0 on success
        int ctx = context();
        if (ctx < 0) return ctx;
        const char *url = "https://api.github.com/repos/" UPDATE_REPO "/releases/latest";
        verify = 0;
        int tpl = sceHttpCreateTemplate(ctx, "Orbita/" APP_VERSION, ORBIS_HTTP_VERSION_1_1, 1);
        if (tpl < 0) return tpl;
        sceHttpSetResolveTimeOut(tpl, 10000000);
        sceHttpSetConnectTimeOut(tpl, 10000000);
        sceHttpSetSendTimeOut(tpl, 10000000);
        // keep-alive on: without it the console may forget the certificates loaded above
        int conn = sceHttpCreateConnectionWithURL(tpl, url, 1), req = -1, result = conn;
        if (conn >= 0) result = req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
        if (req >= 0) {
            int32_t status = 0;
            result = sceHttpSendRequest(req, 0, 0);
            if (result < 0) { // the SDK declares this one without its parameters
                int sslError = 0;
                uint32_t flags = 0;
                if (((int (*)(int, int *, uint32_t *))sceHttpsGetSslError)(req, &sslError, &flags) >= 0) verify = flags;
            }
            if (result >= 0) result = sceHttpGetStatusCode(req, &status);
            if (result >= 0 && status != 200) result = status;
            else if (result >= 0) {
                char chunk[4096];
                int n;
                while ((n = sceHttpReadData(req, chunk, sizeof(chunk))) > 0 && answer.size() < 256 * 1024) answer.append(chunk, n);
                result = n < 0 ? n : 0;
            }
            sceHttpDeleteRequest(req);
        }
        if (conn >= 0) sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        return result;
    }
    static void *work(void *arg) {
        UpdateCheck *u = (UpdateCheck *)arg;
        std::string answer;
        u->error = u->ask(answer);
        u->latest = u->error ? "" : tagName(answer);
        u->state = 2;
        return 0;
    }
    void start() {
        if (!UPDATE_REPO[0] || state == 1) return;
        state = 1;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1 << 20);
        pthread_t t;
        if (pthread_create(&t, &attr, work, this)) state = 0;
        else pthread_detach(t);
        pthread_attr_destroy(&attr);
    }
    bool newer() const { return versionNumber(latest) > versionNumber(APP_VERSION); }
};

// the pop-up appears once a day for each new version, not after every game
static bool firstTimeToday(const std::string &version, const std::string &today) {
    const char *file = "/user/data/ifps5_update.txt";
    char was[64] = "";
    FILE *f = fopen(file, "r");
    if (f) {
        if (!fgets(was, sizeof(was), f)) was[0] = 0;
        fclose(f);
    }
    std::string now = version + " " + today;
    if (now == was) return false;
    f = fopen(file, "w");
    if (f) fputs(now.c_str(), f), fclose(f);
    return true;
}
