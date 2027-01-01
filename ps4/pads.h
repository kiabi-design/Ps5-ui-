// Every signed-in user's controller (up to 4), read as one. Shared by the app and the PS-button daemon.
#pragma once
#include <stdlib.h>
#include <time.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

struct Pads {
    int user[4] = {-1, -1, -1, -1}, handle[4] = {-1, -1, -1, -1};
    time_t seen[4] = {0}, listed = 0; // last good reading; last look at who is signed in
    int active = -1;                  // user whose controller pressed something last
    bool connected = false;
    int count = 0;                    // controllers connected right now
    int who[4] = {-1, -1, -1, -1};    // their users, in the order shown
    void close(int i) {
        if (handle[i] >= 0) scePadClose(handle[i]);
        handle[i] = -1;
    }
    void reset() { // handles go stale after rest mode
        for (int i = 0; i < 4; i++) close(i), user[i] = -1;
        listed = 0;
    }
    // once a second: who is signed in now? "fallback" is used if the system does not say
    void refresh(int fallback) {
        time_t now = time(0);
        if (listed && now == listed) return;
        listed = now;
        OrbisUserServiceLoginUserIdList list;
        if (sceUserServiceGetLoginUserIdList(&list) != 0) list = {{fallback, -1, -1, -1}};
        for (int i = 0; i < 4; i++) // close first: a user may have moved to another place
            if (user[i] != list.userId[i] || (handle[i] >= 0 && now - seen[i] > 3)) close(i);
        for (int i = 0; i < 4; i++) {
            user[i] = list.userId[i];
            if (user[i] >= 0 && handle[i] < 0) handle[i] = scePadOpen(user[i], 0, 0, NULL), seen[i] = now;
        }
    }
    // buttons of all controllers together; the stick pushed furthest wins
    OrbisPadData read() {
        OrbisPadData out = {};
        out.leftStick.x = out.leftStick.y = 128;
        connected = false, count = 0;
        for (int i = 0; i < 4; i++) {
            OrbisPadData d = {};
            if (handle[i] < 0 || scePadReadState(handle[i], &d) != 0 || !d.connected) continue;
            seen[i] = time(0), connected = true, who[count++] = user[i];
            out.buttons |= d.buttons;
            if (abs(d.leftStick.x - 128) + abs(d.leftStick.y - 128) >
                abs(out.leftStick.x - 128) + abs(out.leftStick.y - 128))
                out.leftStick = d.leftStick;
            if (d.buttons || abs(d.leftStick.x - 128) > 70 || abs(d.leftStick.y - 128) > 70) active = user[i];
        }
        out.connected = connected;
        return out;
    }
};
