// Trophy pictures (256x256 RGBA PNG), scaled smoothly to the size that is asked for
#pragma once
#include <map>
#include <vector>
#include "games.h"

namespace art {
enum { CUP = 0, PLATINUM, GOLD, SILVER, BRONZE };
static unsigned char *source[5];
static void load(const std::string &dir) { // call before the jailbreak, while /app0 is reachable
    const char *name[5] = {"cup", "platinum", "gold", "silver", "bronze"};
    for (int i = 0; i < 5; i++) {
        int w, h, c;
        source[i] = stbi_load((dir + name[i] + ".png").c_str(), &w, &h, &c, 4);
        if (source[i] && (w != 256 || h != 256)) stbi_image_free(source[i]), source[i] = 0;
    }
}
static void draw(uint32_t *fb, int kind, int x, int y, int size, int alpha) { // (x, y) is the top left corner
    if (kind < 0 || kind > 4 || !source[kind] || alpha <= 0 || size <= 0) return;
    static std::map<int, std::vector<uint32_t>> cache; // ARGB, averaged once per size
    std::vector<uint32_t> &p = cache[size * 8 + kind];
    if (p.empty()) {
        p.resize((size_t)size * size);
        for (int j = 0; j < size; j++)
            for (int i = 0; i < size; i++) {
                unsigned r = 0, g = 0, b = 0, a = 0, n = 0;
                for (int v = j * 256 / size; v < (j + 1) * 256 / size || v == j * 256 / size; v++)
                    for (int u = i * 256 / size; u < (i + 1) * 256 / size || u == i * 256 / size; u++, n++) {
                        const unsigned char *s = source[kind] + (v * 256 + u) * 4;
                        r += s[0] * s[3], g += s[1] * s[3], b += s[2] * s[3], a += s[3];
                    }
                if (a) p[j * size + i] = (a / n) << 24 | (r / a) << 16 | (g / a) << 8 | (b / a);
            }
    }
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            uint32_t c = p[j * size + i];
            ui::put(fb, x + i, y + j, c & 0xffffff, (c >> 24) * alpha / 255);
        }
}
}
