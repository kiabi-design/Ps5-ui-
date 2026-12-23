// Waits for the PS button and brings the app to the front. Exits when FLAG is removed.
#include <time.h>
#include <orbis/Pad.h>
#include <orbis/SystemService.h>
#include "system.h"

int main() {
    initLanguage();
    if (jailbreak()) {
        sceSystemServiceRegisterDaemon();
        sceUserServiceInitialize(0);
        scePadInit();
        int user = 0, pad = -1, idle = 0;
        auto reopen = [&] { // the handle goes stale after rest mode or a new login
            if (pad >= 0) scePadClose(pad);
            sceUserServiceGetForegroundUser(&user);
            ((int (*)(int))scePadSetProcessPrivilege)(1);
            pad = scePadOpen(user, 0, 0, 0);
        };
        reopen();
        notify(pad >= 0 ? tr("Main menu pin is active", "Фиксация главного меню включена")
                        : tr("Daemon: pad error", "Служба: ошибка геймпада"), pad >= 0 ? 0 : pad);
        bool was = false, again = false;
        time_t last = time(0), beat = 0;
        while (access(FLAG, F_OK) == 0) {
            if (time(0) - last > 3) { // the clock jumped: the console was asleep
                sceKernelUsleep(2000000);
                reopen();
                was = again = false;
            }
            last = time(0);
            OrbisPadData d = {};
            if (pad >= 0 && scePadReadState(pad, &d) == 0 && d.connected) {
                idle = 0;
                if (last - beat >= 2) {
                    FILE *f = fopen(BEAT, "w");
                    if (f) fprintf(f, "%lld\n", (long long)last), fclose(f);
                    beat = last;
                }
            } else if (++idle >= 400) { // about two seconds without the controller
                idle = 0;
                reopen();
            }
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
