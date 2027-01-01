// Icon shapes with metal frames. A "stamp" is one shape prepared at one size: for every pixel
// how much of the icon is there, how much of it is the picture and what the frame looks like.
// No console calls here (same code on PS4 and PC).
#pragma once
#include <stdint.h>
#include <math.h>
#include <vector>
#include <algorithm>

namespace shapes {
const int SIMPLE = 18, COUNT = SIMPLE + 7; // the detailed frames come last (ornate.h)

struct Point { float x, y; };
typedef std::vector<Point> Outline; // in a square from -1 to 1, y goes down

static const char *const SHAPE_NAMES[COUNT][2] = { // English, Russian
    {"Rounded square", "Квадрат"},   {"Hexagon", "Шестиугольник"}, {"Circle", "Круг"},
    {"Octagon", "Восьмиугольник"},   {"Diamond", "Ромб"},          {"Shield", "Щит"},
    {"Superellipse", "Суперэллипс"}, {"Triangle", "Треугольник"},  {"Gamepad", "Геймпад"},
    {"Cyber", "Кибер"},              {"Vintage", "Винтаж"},        {"Gear", "Шестерня"},
    {"Capsule", "Капсула"},          {"Star", "Звезда"},           {"Sci-fi shard", "Осколок"},
    {"Arch", "Арка"},                {"Cross", "Крест"},           {"Fragment", "Фрагмент"},
    {"Rune stone", "Рунный камень"}, {"Skull and bones", "Череп и кости"}, {"Spider web", "Паучья сеть"},
    {"Lava rift", "Лавовый разлом"}, {"Racing wheel", "Гоночное колесо"},  {"Blade throne", "Трон клинков"},
    {"Smith's hammer", "Молот кузнеца"}};

// every corner replaced by a short curve that starts "r" away from it
static Outline rounded(const Outline &p, float r) {
    Outline out;
    const int n = p.size();
    for (int i = 0; i < n; i++) {
        const Point a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n];
        const float ab = hypotf(a.x - b.x, a.y - b.y), cb = hypotf(c.x - b.x, c.y - b.y);
        const float u = fminf(r / ab, 0.5f), v = fminf(r / cb, 0.5f);
        const Point s = {b.x + (a.x - b.x) * u, b.y + (a.y - b.y) * u}, e = {b.x + (c.x - b.x) * v, b.y + (c.y - b.y) * v};
        for (int k = 0; k <= 8; k++) {
            const float t = k / 8.f, q = 1 - t;
            out.push_back({q * q * s.x + 2 * q * t * b.x + t * t * e.x, q * q * s.y + 2 * q * t * b.y + t * t * e.y});
        }
    }
    return out;
}
static Outline ellipseArc(float cx, float cy, float rx, float ry, float from, float to, int steps) { // angles in turns
    Outline out;
    for (int i = 0; i <= steps; i++) {
        const float a = (from + (to - from) * i / steps) * 6.2831853f;
        out.push_back({cx + rx * cosf(a), cy + ry * sinf(a)});
    }
    return out;
}
static Outline outline(int shape) {
    switch (shape) {
    case 0: return rounded({{-.96f, -.96f}, {.96f, -.96f}, {.96f, .96f}, {-.96f, .96f}}, .36f);
    case 1: return rounded({{0, -1}, {.9f, -.51f}, {.9f, .51f}, {0, 1}, {-.9f, .51f}, {-.9f, -.51f}}, .12f);
    case 2: return ellipseArc(0, 0, .99f, .99f, 0, 1, 96);
    case 3: return rounded({{-.45f, -.98f}, {.45f, -.98f}, {.98f, -.45f}, {.98f, .45f}, {.45f, .98f}, {-.45f, .98f}, {-.98f, .45f}, {-.98f, -.45f}}, .08f);
    case 4: return rounded({{0, -1}, {1, 0}, {0, 1}, {-1, 0}}, .18f);
    case 5: return rounded({{-.92f, -.84f}, {0, -.98f}, {.92f, -.84f}, {.74f, .46f}, {0, 1}, {-.74f, .46f}}, .2f);
    case 6: {
        Outline out;
        for (int i = 0; i < 120; i++) {
            const float a = i * 6.2831853f / 120, c = cosf(a), s = sinf(a);
            out.push_back({.98f * copysignf(powf(fabsf(c), .6f), c), .95f * copysignf(powf(fabsf(s), .6f), s)});
        }
        return out;
    }
    case 7: return rounded({{0, -1}, {1, .84f}, {-1, .84f}}, .3f);
    case 8: return rounded({{-.62f, -.72f}, {-.22f, -.58f}, {.22f, -.58f}, {.62f, -.72f}, {.86f, -.5f}, {1, .5f}, {.86f, .76f}, {.62f, .72f},
                            {.34f, .46f}, {-.34f, .46f}, {-.62f, .72f}, {-.86f, .76f}, {-1, .5f}, {-.86f, -.5f}}, .2f);
    case 9: return rounded({{-.68f, -.96f}, {.68f, -.96f}, {.96f, -.68f}, {.96f, -.3f}, {.83f, -.17f}, {.83f, .17f}, {.96f, .3f}, {.96f, .68f},
                            {.68f, .96f}, {-.68f, .96f}, {-.96f, .68f}, {-.96f, .3f}, {-.83f, .17f}, {-.83f, -.17f}, {-.96f, -.3f}, {-.96f, -.68f}}, .05f);
    case 10: return rounded({{-.26f, -.96f}, {.26f, -.96f}, {1, .62f}, {.84f, .92f}, {-.84f, .92f}, {-1, .62f}}, .16f);
    case 11: { // eight teeth
        Outline out;
        const float turn[4] = {-.19f, .19f, .34f, .66f}, radius[4] = {1.f, 1.f, .82f, .82f};
        for (int t = 0; t < 8; t++)
            for (int k = 0; k < 4; k++) {
                const float a = (t + turn[k]) * 6.2831853f / 8 - 1.5707963f;
                out.push_back({radius[k] * cosf(a), radius[k] * sinf(a)});
            }
        return rounded(out, .06f);
    }
    case 12: {
        Outline out = ellipseArc(.3f, 0, .7f, .72f, -.25f, .25f, 32), left = ellipseArc(-.3f, 0, .7f, .72f, .25f, .75f, 32);
        out.insert(out.end(), left.begin(), left.end());
        return out;
    }
    case 13: {
        Outline out;
        for (int i = 0; i < 16; i++) {
            const float a = i * 6.2831853f / 16 - 1.5707963f, r = i & 1 ? .79f : 1.f;
            out.push_back({r * cosf(a), r * sinf(a)});
        }
        return rounded(out, .03f);
    }
    case 14: return {{-.56f, -.9f}, {.98f, -1}, {.82f, -.24f}, {.92f, -.08f}, {.54f, .9f}, {-.98f, 1}, {-.8f, .14f}, {-.92f, -.02f}};
    case 15: {
        Outline out = ellipseArc(0, -.1f, .9f, .9f, .5f, 1, 48);
        const Outline foot = rounded({{.9f, -.1f}, {.9f, .97f}, {-.9f, .97f}, {-.9f, -.1f}}, .22f);
        for (auto &p : foot)
            if (p.y > .2f) out.push_back(p);
        return out;
    }
    case 16: return rounded({{-.45f, -1}, {.45f, -1}, {.45f, -.45f}, {1, -.45f}, {1, .45f}, {.45f, .45f}, {.45f, 1}, {-.45f, 1},
                             {-.45f, .45f}, {-1, .45f}, {-1, -.45f}, {-.45f, -.45f}}, .12f);
    default: return rounded({{-.52f, -.96f}, {.96f, -.96f}, {.96f, .38f}, {.76f, .54f}, {.76f, .72f}, {.52f, .96f}, {-.96f, .96f},
                             {-.96f, -.38f}, {-.76f, -.54f}, {-.76f, -.72f}}, .06f);
    }
}
static uint32_t blend(uint32_t a, uint32_t b, float t) { // t: 0..1
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const int k = (int)(t * 256);
    const uint32_t rb = (((a & 0xff00ff) * (256 - k) + (b & 0xff00ff) * k) >> 8) & 0xff00ff;
    const uint32_t g = (((a & 0x00ff00) * (256 - k) + (b & 0x00ff00) * k) >> 8) & 0x00ff00;
    return rb | g;
}
struct Stamp {
    int n = 0;
    std::vector<uint8_t> cover;  // how much of the icon is in this pixel
    std::vector<uint8_t> art;    // how much of that is the picture, the rest is the frame
    std::vector<uint32_t> frame; // XRGB
    float x = 0, y = 0, side = 1;          // the square the picture is stretched over, in pixels
    float fitX = 0, fitY = 0, fitSide = 1; // the largest square inside the frame: nothing is cut off there
};
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
// the outline with a thin metal frame
static void paintSimple(Stamp &s, int shape) {
    const int n = s.n;
    const Outline o = outline(shape);
    const float half = n / 2.f, scale = half - 1;
    const int points = o.size();
    std::vector<float> dist((size_t)n * n); // to the outline, in pixels, negative inside
    std::vector<float> cross;
    for (int j = 0; j < n; j++) {
        const float py = (j + .5f - half) / scale;
        cross.clear(); // where this line crosses the outline
        for (int i = 0; i < points; i++) {
            const Point a = o[i], b = o[(i + 1) % points];
            if ((a.y > py) != (b.y > py)) cross.push_back(a.x + (py - a.y) / (b.y - a.y) * (b.x - a.x));
        }
        for (int i = 0; i < n; i++) {
            const float px = (i + .5f - half) / scale;
            float best = 1e9f;
            for (int k = 0; k < points; k++) {
                const Point a = o[k], b = o[(k + 1) % points];
                const float dx = b.x - a.x, dy = b.y - a.y, len = dx * dx + dy * dy;
                const float t = len > 0 ? clamp01(((px - a.x) * dx + (py - a.y) * dy) / len) : 0;
                const float ex = px - a.x - t * dx, ey = py - a.y - t * dy;
                best = fminf(best, ex * ex + ey * ey);
            }
            bool inside = false;
            for (float c : cross)
                if (px < c) inside = !inside;
            dist[(size_t)j * n + i] = (inside ? -1 : 1) * sqrtf(best) * scale;
        }
    }
    // accent light and metal of each shape, as on the sample sheet
    const uint32_t BLUE = 0x58bdf5, ORANGE = 0xf29a4a, RED = 0xff5d70, PURPLE = 0xa98bff, GOLD = 0xe8c87a;
    const uint32_t glow = shape == 3 || shape == 13 ? ORANGE : shape == 17 ? RED : shape == 11 ? PURPLE : shape == 10 || shape == 15 ? GOLD : BLUE;
    const bool warm = shape == 10 || shape == 15;
    const uint32_t dark = warm ? 0x6a5636 : 0x4a5568, light = warm ? 0xf6e3bc : 0xeef3fa, edge = 0x161b26;
    const float unit = n / 220.f, width = 4.5f * unit, line = 1.8f * unit; // only an edge: the picture is what matters
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            const size_t at = (size_t)j * n + i;
            const float d = dist[at];
            const float cover = clamp01(.5f - d);
            if (cover <= 0) continue;
            const float in = d + width; // to the inner edge of the frame
            const float art = clamp01(.5f - in);
            // the metal is lit from the upper left
            const float gx = dist[j * (size_t)n + std::min(i + 1, n - 1)] - dist[j * (size_t)n + std::max(i - 1, 0)];
            const float gy = dist[std::min(j + 1, n - 1) * (size_t)n + i] - dist[std::max(j - 1, 0) * (size_t)n + i];
            const float len = hypotf(gx, gy), facing = len > 0 ? (-gx - gy * 1.6f) / len / 1.89f : 0;
            uint32_t c = blend(dark, light, .62f + facing * .38f - (j / (float)n - .5f) * .3f);
            c = blend(c, edge, clamp01(d + unit) * .7f);                   // a hair of dark outside
            c = blend(c, glow, clamp01((in + line) / unit + .5f));         // the coloured light next to the picture
            const float amount = art;
            s.cover[at] = (uint8_t)(cover * 255 + .5f), s.art[at] = (uint8_t)(amount * 255 + .5f), s.frame[at] = c;
        }
}
#include "ornate.h"
static Stamp stamp(int shape, int n) {
    Stamp s;
    s.n = n;
    s.cover.assign((size_t)n * n, 0), s.art.assign((size_t)n * n, 0), s.frame.assign((size_t)n * n, 0);
    if (shape < SIMPLE) paintSimple(s, shape);
    else ornate::paint(s, shape - SIMPLE);
    int minX = n, minY = n, maxX = -1, maxY = -1; // where the picture shows
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++)
            if (s.art[(size_t)j * n + i] > 127) minX = std::min(minX, i), maxX = std::max(maxX, i), minY = std::min(minY, j), maxY = std::max(maxY, j);
    if (maxX < 0) minX = minY = 0, maxX = maxY = n - 1;
    const float w = maxX - minX + 1, h = maxY - minY + 1;
    s.side = w > h ? w : h;
    s.x = minX + (w - s.side) / 2, s.y = minY + (h - s.side) / 2;
    // the largest square inside, centred left to right; its height is searched
    auto insideAt = [&](int i, int j) { return i >= 0 && j >= 0 && i < n && j < n && s.art[(size_t)j * n + i] > 40; };
    const int cx = (minX + maxX + 1) / 2;
    int best = 0, bestY = (minY + maxY + 1) / 2;
    for (int cy = minY; cy <= maxY; cy += std::max(1, n / 110)) {
        int r = best;
        for (;; r++) { // grow while the next ring still fits
            bool fits = true;
            const int e = r + 1;
            for (int k = -e; k <= e && fits; k++)
                fits = insideAt(cx + k, cy - e) && insideAt(cx + k, cy + e - 1) && insideAt(cx - e, cy + k) && insideAt(cx + e - 1, cy + k);
            if (!fits) break;
        }
        if (r > best) best = r, bestY = cy;
    }
    s.fitSide = best > 0 ? 2.f * best : s.side;
    s.fitX = cx - s.fitSide / 2, s.fitY = bestY - s.fitSide / 2;
    return s;
}
} // namespace shapes
