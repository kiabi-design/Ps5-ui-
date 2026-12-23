// Waits for the PS button and brings the app to the front. Exits when FLAG is removed.
#include <orbis/Pad.h>
#include <orbis/SystemService.h>
#include "system.h"

int main() {
    initLanguage();
    if (jailbreak()) {
        sceSystemServiceRegisterDaemon();
        sceUserServiceInitialize(0);
        int user = 0, pad = -1;
        sceUserServiceGetForegroundUser(&user);
        scePadInit();
        ((int (*)(int))scePadSetProcessPrivilege)(1);
        pad = scePadOpen(user, 0, 0, 0);
        notify(pad >= 0 ? tr("Main menu pin is active", "Фиксация главного меню включена")
                        : tr("Daemon: pad error", "Служба: ошибка геймпада"), pad >= 0 ? 0 : pad);
        bool was = false, again = false;
        while (pad >= 0 && access(FLAG, F_OK) == 0) {
            OrbisPadData d = {};
            scePadReadState(pad, &d);
            bool now = d.buttons & 0x10000; // PS button
            // at once; if refused we were probably in front, so retry after the home screen appears
            if (now && !was && launch(APP_ID) < 0) again = true;
            if (again && !now) {
                sceKernelUsleep(700000);
                launch(APP_ID);
                again = false;
            }
            was = now;
            sceKernelUsleep(5000);
        }
    } else notify(tr("Daemon: no access", "Служба: нет доступа"));
    sceSystemServiceLoadExec("exit", 0);
    return 0;
}
