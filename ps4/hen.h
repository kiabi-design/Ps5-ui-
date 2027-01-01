// Which HEN is running right now, and its logo
#pragma once
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include "games.h"
#include "hen_logo.h"

// nexHEN keeps a service listening on this local port while it is active (LOCAL_PORT in its ipc.h)
static bool nexhenActive() {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;
    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(9030);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool ok = connect(s, (sockaddr *)&a, sizeof(a)) == 0;
    close(s);
    return ok;
}
// GoldHEN answers on syscall 200 (the same test nexHEN uses to recognise it)
static long hen200(long command, const char *argument, unsigned char &failed) {
    long r;
    asm volatile("syscall; setc %1" : "=a"(r), "=q"(failed) : "a"(200L), "D"(command), "S"(argument)
                 : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory");
    return r;
}
static bool goldhenActive() {
    unsigned char failed;
    long r = hen200(6, 0, failed);
    if (!failed && r == 1) return true;
    r = hen200(2, "ORBITA", failed); // older versions: the print command
    return (!failed && r == 0) || goldhen();
}
// nexHEN first: started on top of GoldHEN it leaves GoldHEN's system calls in place
static const char *activeHen() { return nexhenActive() ? "nexHEN" : goldhenActive() ? "GoldHEN" : "HEN"; }

// 56x56 ARGB logo for the top button; a file in /data/orbita replaces the built-in one. NULL if none
static uint32_t *henLogo(const std::string &hen) {
    std::string file = hen == "nexHEN" ? "nexhen.png" : hen == "GoldHEN" ? "goldhen.png" : "";
    if (file.empty()) return 0;
    int w, h, c;
    unsigned char *p = stbi_load(("/data/orbita/" + file).c_str(), &w, &h, &c, 4);
    if (!p && hen == "nexHEN") p = stbi_load_from_memory(NEXHEN_PNG, sizeof(NEXHEN_PNG), &w, &h, &c, 4);
    if (!p && hen == "GoldHEN") p = stbi_load_from_memory(GOLDHEN_PNG, sizeof(GOLDHEN_PNG), &w, &h, &c, 4);
    if (!p) return 0;
    uint32_t *out = (uint32_t *)calloc(56 * 56, 4);
    int side = w > h ? w : h; // keep the proportions
    if (hen == "nexHEN") side = side * 56 / 44; // its square picture keeps the size it had
    for (int y = 0; out && y < 56; y++)
        for (int x = 0; x < 56; x++) { // average the source pixels under each target pixel
            unsigned sum[4] = {0}, n = 0;
            for (int sy = y * side / 56 - (side - h) / 2, ey = sy + (side + 55) / 56; sy < ey; sy++)
                for (int sx = x * side / 56 - (side - w) / 2, ex = sx + (side + 55) / 56; sx < ex; sx++, n++) {
                    if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
                    unsigned char *s = p + ((size_t)sy * w + sx) * 4;
                    for (int k = 0; k < 3; k++) sum[k] += s[k] * s[3];
                    sum[3] += s[3];
                }
            if (sum[3])
                out[y * 56 + x] = (uint32_t)(sum[3] / n) << 24 | (sum[0] / sum[3]) << 16 | (sum[1] / sum[3]) << 8 | sum[2] / sum[3];
        }
    stbi_image_free(p);
    return out;
}
