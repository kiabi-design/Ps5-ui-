// Shared by the app and the PS-button daemon (jailbroken console only)
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>
static std::vector<std::string> history; // this app's own notifications
#include <unistd.h>
#include <orbis/libkernel.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include "i18n.h"
#define APP_ID "IFPS00001"
#define DAEMON_ID "IFPS00002"
#define FLAG "/user/data/ifps5_redirect"
#define GO_HOME "/user/data/ifps5_home"      // PS was pressed while the app was in front
#define PIN_OFF "/user/data/ifps5_redirect_off" // the user switched the pin off
#define BEAT "/user/data/ifps5_alive"           // the daemon writes the time here while it reads the pad

// linked at build time (library libSceLncUtil inside libSceSystemService);
// sceKernelDlsym cannot find these
extern "C" int sceLncUtilInitialize(void);

static void notify(const char *what, unsigned code = 0) { // system pop-up
    OrbisNotificationRequest r = {};
    r.targetId = -1;
    snprintf(r.message, sizeof(r.message), code ? "%s 0x%08X" : "%s", what, code);
    history.push_back(r.message);
    sceKernelSendNotificationRequest(0, &r, sizeof(r), 0);
}
static void *sym(const char *module, const char *name) {
    int h = sceKernelLoadStartModule(module, 0, 0, 0, 0, 0);
    void *f = 0;
    if (h > 0) sceKernelDlsym(h, name, &f);
    return f;
}
static bool goldhen() { // GoldHEN SDK: syscall 500, command 2
    uint64_t backup[16] = {0};
    long r;
    unsigned char failed;
    asm volatile("syscall; setc %1" : "=a"(r), "=q"(failed) : "a"(500L), "D"(2L), "S"(backup)
                 : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory");
    return !failed && r == 0;
}
static bool jailbreak() {
    if (goldhen() && access("/user/app", F_OK) == 0) return true;
    // fallback: jb.prx from the original Itemzflow
    int (*jb)() = (int (*)())sym("/app0/Media/jb.prx", "jailbreak_me");
    return jb && jb() == 0;
}
static void lncReady() {
    static bool ready = false;
    if (!ready) sceLncUtilInitialize(), ready = true;
}
static int launch(const char *id) {
    struct { uint32_t sz; int user, opt; uint64_t crash; int flag; } p = {sizeof(p), 0, 0, 0, 2};
    lncReady();
    sceUserServiceGetForegroundUser(&p.user);
    return sceLncUtilLaunchApp(id, 0, (LncAppParam *)&p);
}
