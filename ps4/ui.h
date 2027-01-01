// PS5-style home screen. Draws into a 1920x1080 XRGB buffer (same code on PS4 and PC).
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <string>
#include <set>
#include <utility>
#include <vector>
#include <map>
#include <unordered_map>
#include <emmintrin.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "i18n.h"
#include "rtl.h"
#include "shapes.h"

namespace ui {
const int W = 1920, H = 1080;
struct Game { std::string id, name, meta; uint32_t *icon; };

static uint32_t mix(uint32_t a, uint32_t b, int t) { // t: 0..255
    uint32_t rb = (((a & 0xff00ff) * (255 - t) + (b & 0xff00ff) * t) >> 8) & 0xff00ff;
    uint32_t g = (((a & 0x00ff00) * (255 - t) + (b & 0x00ff00) * t) >> 8) & 0x00ff00;
    return rb | g;
}
// line[i] = mix(src[i], colour, t), four pixels at a time; the result is the same as mix()
static void blendRow(uint32_t *out, const uint32_t *src, uint32_t colour, int t, int n) {
    int i = 0;
    const __m128i zero = _mm_setzero_si128();
    const __m128i keep = _mm_set1_epi16((short)(255 - t));
    const __m128i add = _mm_mullo_epi16(_mm_unpacklo_epi8(_mm_set1_epi32((int)(colour & 0xffffff)), zero), _mm_set1_epi16((short)t));
    const __m128i rgb = _mm_set1_epi32(0xffffff);
    for (; i + 4 <= n; i += 4) {
        __m128i p = _mm_loadu_si128((const __m128i *)(src + i));
        __m128i lo = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(p, zero), keep), add), 8);
        __m128i hi = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(p, zero), keep), add), 8);
        _mm_storeu_si128((__m128i *)(out + i), _mm_and_si128(_mm_packus_epi16(lo, hi), rgb));
    }
    for (; i < n; i++) out[i] = mix(src[i], colour, t);
}
static void put(uint32_t *fb, int x, int y, uint32_t c, int a) {
    if (a <= 0 || x < 0 || y < 0 || x >= W || y >= H) return;
    fb[y * W + x] = a >= 255 ? c : mix(fb[y * W + x], c, a);
}
// rounded rectangle; img (220x220) is stretched over it when given
static void rrect(uint32_t *fb, int x, int y, int w, int h, int r, uint32_t c, int a, const uint32_t *img = 0) {
    if (a <= 0 || w <= 0 || h <= 0) return;
    int i0 = x < 0 ? -x : 0, i1 = x + w > W ? W - x : w, j0 = y < 0 ? -y : 0, j1 = y + h > H ? H - y : h;
    if (i0 >= i1 || j0 >= j1) return;
    static int column[W]; // image column for every pixel column, so no division per pixel
    if (img)
        for (int i = i0; i < i1; i++) column[i] = i * 220 / w;
    for (int j = j0; j < j1; j++) {
        uint32_t *line = fb + (y + j) * W + x;
        const uint32_t *src = img ? img + j * 220 / h * 220 : 0;
        int dy = j < r ? r - j : (j >= h - r ? j - (h - r - 1) : 0);
        auto corner = [&](int i) { // smooth rounded corners
            int dx = i < r ? r - i : (i >= w - r ? i - (w - r - 1) : 0);
            float cov = dx && dy ? 0.5f + r - sqrtf((float)(dx * dx + dy * dy)) : 1.f;
            if (cov > 0) put(fb, x + i, y + j, src ? src[column[i]] : c, cov < 1 ? (int)(a * cov) : a);
        };
        int left = dy ? r : 0, right = dy ? w - r : w; // the straight part of this line
        if (left < i0) left = i0;
        if (right > i1) right = i1;
        if (left > right) left = right = i1;
        for (int i = i0; i < left; i++) corner(i);
        if (a >= 255) {
            if (src)
                for (int i = left; i < right; i++) line[i] = src[column[i]];
            else
                for (int i = left; i < right; i++) line[i] = c;
        } else if (src) {
            for (int i = left; i < right; i++) line[i] = mix(line[i], src[column[i]], a);
        } else if (right > left) blendRow(line + left, line + left, c, a, right - left);
        for (int i = right; i < i1; i++) corner(i);
    }
}
// ---- title icons: the rounded square of the system, or one of the shapes with a frame ----
static int iconStyle = -1; // chosen in App settings > Icons; -1: as usual
struct TileStamp {
    shapes::Stamp s;
    std::vector<uint32_t> fill, fit; // where in a 220x220 picture every pixel comes from
};
static const uint32_t OUTSIDE = ~0u; // fit: around the picture, painted with its corner colour
static const TileStamp &tileStamp(int shape, int size) {
    static std::map<int, TileStamp> cache;
    const int n = size > 110 ? 220 : 110;
    auto found = cache.find(shape * 1000 + n);
    if (found != cache.end()) return found->second;
    TileStamp &t = cache[shape * 1000 + n];
    t.s = shapes::stamp(shape, n);
    t.fill.resize((size_t)n * n), t.fit.resize((size_t)n * n);
    // a folder keeps its four small icons (18..202 of 220) whole
    // in the narrow shapes the corners may be trimmed a little, so that the four stay readable
    const float side = fmaxf(t.s.fitSide * 1.04f, t.s.side * 0.64f), fx = t.s.fitX - (side - t.s.fitSide) / 2, fy = t.s.fitY - (side - t.s.fitSide) / 2;
    auto clip = [](int v) { return v < 0 ? 0 : v > 219 ? 219 : v; };
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            t.fill[j * n + i] = clip((int)((j + .5f - t.s.y) / t.s.side * 220)) * 220 + clip((int)((i + .5f - t.s.x) / t.s.side * 220));
            const int u = 14 + (int)floorf((i + .5f - fx) / side * 192), v = 14 + (int)floorf((j + .5f - fy) / side * 192);
            t.fit[j * n + i] = u < 0 || v < 0 || u > 219 || v > 219 ? OUTSIDE : v * 220 + u;
        }
    return t;
}
static void shapeTile(uint32_t *fb, int shape, int x, int y, int size, const uint32_t *img, int a, bool whole) {
    if (a <= 0 || size <= 0) return;
    const TileStamp &t = tileStamp(shape, size);
    const int n = t.s.n;
    const std::vector<uint32_t> &from = whole ? t.fit : t.fill;
    for (int j = y < 0 ? -y : 0; j < size && y + j < H; j++) {
        const int row = j * n / size * n;
        for (int i = x < 0 ? -x : 0; i < size && x + i < W; i++) {
            const int at = row + i * n / size, cover = t.s.cover[at];
            if (!cover) continue;
            uint32_t c = t.s.frame[at];
            if (const int art = t.s.art[at]) {
                const uint32_t p = !img ? 0x46557a : from[at] == OUTSIDE ? img[0] : img[from[at]];
                c = art == 255 ? p : mix(c, p, art);
            }
            put(fb, x + i, y + j, c, cover * a / 255);
        }
    }
}
// folders and the library are pictures with an empty border: nothing of them may be cut off
static bool wholeIcon(const std::string &id) { return id.size() > 1 && id[1] == ':'; }
static void tile(uint32_t *fb, int x, int y, int size, int radius, const uint32_t *img, int a = 255, bool whole = false) {
    if (iconStyle < 0) rrect(fb, x, y, size, size, radius, 0x46557a, a, img);
    else shapeTile(fb, iconStyle, x, y, size, img, a, whole);
}
// silk on a game's picture outside the home row (the library, favourites, the information page)
static void webOn(uint32_t *fb, int x, int y, int size, int alpha = 255);
// the white edge around the selected title
static void tileGlow(uint32_t *fb, int x, int y, int size, int radius, int a, int style) {
    if (style < 0) return rrect(fb, x, y, size, size, radius, 0xffffff, a);
    const TileStamp &t = tileStamp(style, size);
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) put(fb, x + i, y + j, 0xffffff, t.s.cover[j * t.s.n / size * t.s.n + i * t.s.n / size] * a / 255);
}
// letters are rendered by FreeType once and kept
struct Glyph { int left, top, w, h, advance; std::vector<uint8_t> a; };
static const Glyph &glyph(FT_Face f, int size, uint32_t ch) {
    static std::unordered_map<uint64_t, Glyph> cache; // references stay valid when it grows
    static int current = 0;
    uint64_t key = (uint64_t)size << 32 | ch;
    auto found = cache.find(key);
    if (found != cache.end()) return found->second;
    if (current != size) FT_Set_Pixel_Sizes(f, 0, current = size);
    Glyph g = {0, 0, 0, 0, 0, {}};
    if (!FT_Load_Char(f, ch, FT_LOAD_RENDER)) {
        FT_GlyphSlot s = f->glyph;
        g.left = s->bitmap_left, g.top = s->bitmap_top, g.w = s->bitmap.width, g.h = s->bitmap.rows, g.advance = s->advance.x >> 6;
        g.a.resize((size_t)g.w * g.h);
        for (int j = 0; j < g.h; j++)
            for (int i = 0; i < g.w; i++) g.a[j * g.w + i] = s->bitmap.buffer[j * s->bitmap.pitch + i];
    }
    return cache[key] = g;
}
// calls draw(letter) for every glyph of the line, from left to right
template <class F> static void letters(const std::string &s, F draw) {
    if (rtl::needed(s)) {
        for (uint32_t ch : rtl::visual(s, g_lang == LANG_AR)) draw(ch);
        return;
    }
    for (size_t p = 0; p < s.size();) draw(rtl::utf8(s, p));
}
static int text(uint32_t *fb, FT_Face f, int size, int x, int y, const std::string &s, uint32_t c, int a) {
    letters(s, [&](uint32_t ch) {
        const Glyph &g = glyph(f, size, ch);
        if (a > 0) { // clipped once per letter instead of once per pixel
            const int gx = x + g.left, gy = y - g.top;
            const int i0 = gx < 0 ? -gx : 0, i1 = gx + g.w > W ? W - gx : g.w;
            const int j0 = gy < 0 ? -gy : 0, j1 = gy + g.h > H ? H - gy : g.h;
            for (int j = j0; j < j1; j++) {
                const uint8_t *cover = g.a.data() + j * g.w;
                uint32_t *line = fb + (ptrdiff_t)(gy + j) * W + gx;
                for (int i = i0; i < i1; i++) {
                    if (!cover[i]) continue;
                    const int k = a >= 255 ? cover[i] : cover[i] * a / 255;
                    if (k >= 255) line[i] = c;
                    else if (k > 0) line[i] = mix(line[i], c, k);
                }
            }
        }
        x += g.advance;
    });
    return x;
}
static int width(FT_Face f, int size, const std::string &s) {
    int x = 0;
    letters(s, [&](uint32_t ch) { x += glyph(f, size, ch).advance; });
    return x;
}
static void centered(uint32_t *fb, FT_Face f, int size, int cx, int y, const std::string &s, uint32_t c, int a) {
    text(fb, f, size, cx - width(f, size, s) / 2, y, s, c, a);
}
// at most n characters; never cuts a UTF-8 letter in half
static std::string clip(const std::string &s, size_t n) {
    size_t count = 0;
    for (size_t p = 0; p < s.size(); p++)
        if ((s[p] & 0xc0) != 0x80 && count++ == n) return s.substr(0, p) + "...";
    return s;
}
// PS5-like button glyphs, drawn from shapes so they stay sharp
static float seg(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypotf(px - ax - t * dx, py - ay - t * dy);
}
static float box(float px, float py, float hw, float hh, float r) {
    float qx = fabsf(px) - hw + r, qy = fabsf(py) - hh + r;
    return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
}
static int cover(float d) { return d < -0.5f ? 255 : d > 0.5f ? 0 : (int)((0.5f - d) * 255); }
// 0 L1, 1 R1, 2 cross, 3 square, 4 triangle, 5 options, 6 circle; returns x after the glyph
static int icon(uint32_t *fb, FT_Face f, int b, int x, int y) {
    const int w = b < 2 ? 64 : 44;
    for (int j = 0; j < 44; j++)
        for (int i = 0; i < w; i++) {
            float px = i + 0.5f - w / 2.f, py = j + 0.5f - 22, s = 100;
            float d = b < 2 ? box(px, py, 32, 19, 12) : b == 5 ? box(px, py, 22, 14, 14) : hypotf(px, py) - 21.5f;
            put(fb, x + i, y + j, 0xf4f5f8, cover(d));
            if (b == 2) s = fminf(seg(px, py, -8, -8, 8, 8), seg(px, py, 8, -8, -8, 8)) - 1.6f;
            if (b == 3) s = fabsf(box(px, py, 9, 9, 1)) - 1.6f;
            if (b == 4) s = fminf(seg(px, py, 0, -11, 10.5f, 7), fminf(seg(px, py, 10.5f, 7, -10.5f, 7), seg(px, py, -10.5f, 7, 0, -11))) - 1.6f;
            if (b == 5) s = fminf(seg(px, py, -8, -6, 8, -6), fminf(seg(px, py, -8, 0, 8, 0), seg(px, py, -8, 6, 8, 6))) - 1.3f;
            if (b == 6) s = fabsf(hypotf(px, py) - 10) - 1.6f;
            put(fb, x + i, y + j, 0x141824, cover(s));
        }
    if (b < 2) text(fb, f, 28, x + 17, y + 32, b ? "R1" : "L1", 0x141824, 255);
    return x + w + 12;
}
// round top-bar buttons: 0 HEN (star), 1 settings (gear), 2 power; 4x4 supersampled
static bool shape(int kind, float x, float y) {
    float r = hypotf(x, y);
    if (kind == 0) { // five-pointed star
        float t = fabsf(remainderf(atan2f(x, -y), 1.256637f));
        return (7.6f * 0.809f - 18) * r * sinf(t) - 7.6f * 0.5878f * (r * cosf(t) - 18) > 0;
    }
    if (kind == 1) return r > 6 && r < (cosf(8 * atan2f(y, x)) > 0 ? 17.5f : 13.5f);
    return (r > 11.5f && r < 15.5f && !(fabsf(x) < 6 && y < 0)) || (fabsf(x) < 2.3f && y > -18 && y < -1);
}
static void roundButton(uint32_t *fb, int kind, int x, int y, bool on, const uint32_t *logo = 0) {
    static uint8_t mask[3][64 * 64];
    static bool ready[3];
    if (!ready[kind]) {
        ready[kind] = true;
        for (int j = 12; j < 52; j++)
            for (int i = 12; i < 52; i++) {
                int hits = 0;
                for (int s = 0; s < 16; s++)
                    hits += shape(kind, i + 0.5f - 32 + (s % 4) / 4.f - 0.375f, j + 0.5f - 32 + (s / 4) / 4.f - 0.375f);
                mask[kind][j * 64 + i] = hits * 255 / 16;
            }
    }
    if (!on && !logo) // soft shadow keeps white icons visible on a light wallpaper
        for (int j = 0; j < 62; j++)
            for (int i = 0; i < 62; i++) put(fb, x + i + 2, y + j + 2, 0, mask[kind][j * 64 + i] / 2);
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 64; i++) {
            float px = i + 0.5f - 32, py = j + 0.5f - 32;
            if (on) put(fb, x + i, y + j, 0xffffff, cover(hypotf(px, py) - 31.5f));
            if (!logo) put(fb, x + i, y + j, on ? 0x10131c : 0xffffff, mask[kind][j * 64 + i]);
            else if (i >= 4 && i < 60 && j >= 4 && j < 60) {
                uint32_t p = logo[(j - 4) * 56 + i - 4];
                put(fb, x + i, y + j, p & 0xffffff, p >> 24);
            }
        }
}
// The "Spider web" theme: pictures of silk drawn over the screen. Loaded by webtheme.h.
struct Layer {
    int w = 0, h = 0;
    std::vector<uint32_t> px; // 0xAARRGGBB
    // where the threads are: most of a picture is empty and is never looked at again
    std::vector<uint32_t> first;                          // h + 1 places in "spans"
    std::vector<std::pair<uint16_t, uint16_t>> spans;     // from, to
    void index() { // call after the pixels are set
        first.clear(), spans.clear();
        for (int y = 0; y < h; y++) {
            first.push_back(spans.size());
            const uint32_t *line = &px[(size_t)y * w];
            for (int x = 0; x < w;) {
                if (!(line[x] >> 24)) { x++; continue; }
                const int from = x;
                int to = x + 1;
                for (x = to; x < w && x - to < 8; x++) // a short gap is cheaper than a new span
                    if (line[x] >> 24) to = x + 1;
                spans.push_back({(uint16_t)from, (uint16_t)to});
                x = to;
            }
        }
        first.push_back(spans.size());
    }
};
// out[i] = mix(out[i], p[i], alpha of p[i] * alpha / 255), four at a time; empty points stay
static void silkRow(uint32_t *out, const uint32_t *p, int n, int alpha) {
    int i = 0;
    const __m128i zero = _mm_setzero_si128(), full = _mm_set1_epi16(255), rgb = _mm_set1_epi32(0xffffff);
    const __m128i scale = _mm_set1_epi16((short)alpha), one = _mm_set1_epi16(1);
    for (; i + 4 <= n; i += 4) {
        const __m128i s = _mm_loadu_si128((const __m128i *)(p + i)), d = _mm_loadu_si128((const __m128i *)(out + i));
        const __m128i empty = _mm_cmpeq_epi32(_mm_srli_epi32(s, 24), zero);
        if (_mm_movemask_epi8(empty) == 0xffff) continue;
        __m128i half[2];
        for (int k = 0; k < 2; k++) {
            const __m128i sk = k ? _mm_unpackhi_epi8(s, zero) : _mm_unpacklo_epi8(s, zero);
            const __m128i dk = k ? _mm_unpackhi_epi8(d, zero) : _mm_unpacklo_epi8(d, zero);
            __m128i t = _mm_shufflehi_epi16(_mm_shufflelo_epi16(sk, 0xff), 0xff); // its alpha, in every channel
            if (alpha < 255) { // t * alpha / 255, exact
                t = _mm_mullo_epi16(t, scale);
                t = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(t, one), _mm_srli_epi16(t, 8)), 8);
            }
            half[k] = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(dk, _mm_sub_epi16(full, t)), _mm_mullo_epi16(sk, t)), 8);
        }
        const __m128i mixed = _mm_and_si128(_mm_packus_epi16(half[0], half[1]), rgb);
        _mm_storeu_si128((__m128i *)(out + i), _mm_or_si128(_mm_and_si128(empty, d), _mm_andnot_si128(empty, mixed)));
    }
    for (; i < n; i++)
        if (p[i] >> 24) out[i] = mix(out[i], p[i] & 0xffffff, (int)(p[i] >> 24) * alpha / 255);
}
static struct Web {
    bool on = false;
    Layer home, edges, tile, tile2, chosen, corner;
    Layer play, more;  // a theme's own "Play" and "..." buttons (empty: the usual ones)
    int id = 0;        // which theme is loaded: 1 spider web, 2 forest
    float pad = 0;     // how far a tile's frame reaches outside the tile, per point of its size
    const uint32_t *back = 0; // the theme's own background
    Layer ready[4], big;      // the frames already at the row's sizes: tile, tile mirrored, tile2, mirrored; chosen
} web;
// draws a layer at (x, y), scaled to w by h; "mirror" flips it
static void frameOn(uint32_t *fb, const Layer &l, int x, int y, int size, int alpha, bool mirrorX = false);
static void lay(uint32_t *fb, const Layer &l, int x, int y, int w, int h, int alpha, bool mirrorX = false, bool mirrorY = false) {
    if (l.px.empty() || alpha <= 0 || w <= 0 || h <= 0) return;
    if (w == l.w && h == l.h && !mirrorX && !mirrorY && (int)l.first.size() == l.h + 1) { // as it is: only the threads
        for (int j = y < 0 ? -y : 0; j < h && y + j < H; j++)
            for (uint32_t k = l.first[j]; k < l.first[j + 1]; k++) {
                int from = l.spans[k].first, to = l.spans[k].second;
                if (x + from < 0) from = -x;
                if (x + to > W) to = W - x;
                if (from < to) silkRow(fb + (size_t)(y + j) * W + x + from, &l.px[(size_t)j * l.w + from], to - from, alpha);
            }
        return;
    }
    // resized or mirrored: the column of every point is worked out once, not once per point
    static int column[W];
    static uint32_t line[W];
    const int i0 = x < 0 ? -x : 0, i1 = x + w > W ? W - x : w;
    if (i0 >= i1) return;
    for (int i = i0; i < i1; i++) {
        const int sx = i * l.w / w;
        column[i] = mirrorX ? l.w - 1 - sx : sx;
    }
    for (int j = y < 0 ? -y : 0; j < h && y + j < H; j++) {
        const int sy = j * l.h / h;
        const uint32_t *row = &l.px[(size_t)(mirrorY ? l.h - 1 - sy : sy) * l.w];
        for (int i = i0; i < i1; i++) line[i] = row[column[i]];
        silkRow(fb + (size_t)(y + j) * W + x + i0, line + i0, i1 - i0, alpha);
    }
}
// a tile's frame: silk lies on the tile, vines also reach a little around it
static void frameOn(uint32_t *fb, const Layer &l, int x, int y, int size, int alpha, bool mirrorX) {
    const int m = (int)(size * web.pad + 0.5f), full = size + 2 * m;
    const int k = &l == &web.tile ? 0 : &l == &web.tile2 ? 2 : -1;
    const Layer *baked = k >= 0 ? &web.ready[k + mirrorX] : &l == &web.chosen && !mirrorX ? &web.big : 0;
    if (baked && baked->w == full) lay(fb, *baked, x - m, y - m, full, full, alpha); // no resizing while scrolling
    else lay(fb, l, x - m, y - m, full, full, alpha, mirrorX);
}
// a frame at the size it has around a tile of "size", so it is not resized in every picture
static void bake(Layer &out, const Layer &l, int size, bool mirrorX) {
    out = Layer();
    if (l.px.empty()) return;
    const int full = size + 2 * (int)(size * web.pad + 0.5f);
    out.w = out.h = full, out.px.resize((size_t)full * full);
    for (int j = 0; j < full; j++)
        for (int i = 0; i < full; i++) {
            const int sx = i * l.w / full;
            out.px[(size_t)j * full + i] = l.px[(size_t)(j * l.h / full) * l.w + (mirrorX ? l.w - 1 - sx : sx)];
        }
    out.index();
}
static void webOn(uint32_t *fb, int x, int y, int size, int alpha) {
    if (web.on) frameOn(fb, (x / 8 + y / 8) % 2 ? web.tile2 : web.tile, x, y, size, alpha);
}
// the home screen's silk over one band of rows
static void layRows(uint32_t *fb, const Layer &l, int from, int to, int alpha) {
    if (l.w != W || l.h != H || alpha <= 0 || (int)l.first.size() != H + 1) return;
    for (int y = from < 0 ? 0 : from; y < to && y < H; y++)
        for (uint32_t k = l.first[y]; k < l.first[y + 1]; k++)
            silkRow(fb + (size_t)y * W + l.spans[k].first, &l.px[(size_t)y * W + l.spans[k].first], l.spans[k].second - l.spans[k].first, alpha);
}
// The colour of the cards under the game row. A menu lies over tiles and text, so the plain
// background (under) is put back first: the same look, and nothing shows through the lines.
static const uint32_t CARD = 0x000000;
static const int CARD_ALPHA = 130;
static void menuCard(uint32_t *fb, const uint32_t *under, int x, int y, int w, int h, int r) {
    for (int j = 0; j < h; j++) {
        if (y + j < 0 || y + j >= H) continue;
        const int d = j < r ? r - j : j >= h - r ? j - (h - r - 1) : 0; // rows into a rounded corner
        const int inset = d ? r - (int)sqrtf((float)(r * r - d * d)) : 0;
        const int from = x + inset < 0 ? 0 : x + inset, to = x + w - inset > W ? W : x + w - inset;
        if (to > from) memcpy(fb + (y + j) * W + from, under + (y + j) * W + from, (to - from) * 4);
    }
    rrect(fb, x, y, w, h, r, CARD, CARD_ALPHA);
    if (web.on) { // silk in two corners of every menu
        lay(fb, web.corner, x - 24, y - 20, web.corner.w, web.corner.h, 230);
        lay(fb, web.corner, x + w - web.corner.w + 24, y + h - web.corner.h + 20, web.corner.w, web.corner.h, 230, true, true);
    }
}
static void panel(uint32_t *fb, FT_Face f, const uint32_t *under, const std::vector<std::string> &rows, int sel, int left, int top) {
    int w = 520;
    for (auto &row : rows)
        if (width(f, 32, row) + 110 > w) w = width(f, 32, row) + 110;
    if (left + w > W - 60) left = W - 60 - w;
    menuCard(fb, under, left, top, w, 80 + 70 * (int)rows.size(), 32);
    for (int i = 0; i < (int)rows.size(); i++) {
        if (i == sel) rrect(fb, left + 24, top + 32 + i * 70, w - 48, 62, 20, 0xffffff, 60);
        text(fb, f, 32, left + 48, top + 75 + i * 70, rows[i], 0xffffff, 255);
    }
}
static const uint32_t *theme = 0; // picture for titles without a wallpaper of their own
// darkened wallpaper, prepared once per selection
static void compose(uint32_t *out, const uint32_t *wall) {
    if (web.on && web.back) { // the theme's picture for every title, as it is
        memcpy(out, web.back, (size_t)W * H * 4);
        return;
    }
    if (!wall) wall = theme;
    for (int y = 0; y < H; y++) {
        int shade = 70 + y * 150 / H;
        uint32_t *line = out + y * W;
        if (wall) blendRow(line, wall + y * W, 0x05070d, shade, W);
        else {
            const uint32_t flat = mix(0x243a75, 0x05070d, shade);
            for (int x = 0; x < W; x++) line[x] = flat;
        }
    }
}
static const uint32_t *logo = 0; // of the active HEN; without one the star is drawn
static std::string clockTime, clockDate; // top right corner
// what the trophy card under Play shows; filled by cardText() in details.h
static struct TrophyCard {
    std::string name, when; // the trophy earned last
    int grade = 0, got[5] = {0};
    void (*cup)(uint32_t *fb, int grade, int x, int y, int size, int alpha) = 0; // grade 0: the plain cup
} trophyCard;
static void roundButtons(uint32_t *fb, FT_Face f, int focus, const char *hen) {
    const char *name[3] = {hen, tr("Settings", "Настройки"), tr("Power", "Питание")};
    int clock = width(f, 42, clockTime), date = width(f, 24, clockDate);
    int right = 1856 - (clock > date ? clock : date) - 24; // the buttons stand next to the clock
    for (int i = 0; i < 3; i++) {
        int x = right - 64 - (2 - i) * 72;
        roundButton(fb, i, x, 48, focus == 4 + i, i ? 0 : logo);
        if (focus == 4 + i) centered(fb, f, 24, x + 32, 142, name[i], 0xffffff, 230);
    }
    text(fb, f, 42, 1856 - width(f, 42, clockTime), 84, clockTime, 0xffffff, 255);
    text(fb, f, 24, 1856 - width(f, 24, clockDate), 116, clockDate, 0xffffff, 170);
}
// folder != "" means a folder is open; counts[i] >= 0 means tile i is a folder with that many items
static void draw(uint32_t *fb, FT_Face f, const std::vector<Game> &games, const std::vector<int> &counts, const std::string &folder,
                 int sel, float pos, const uint32_t *base, const std::string &status, int focus, int tab,
                 const std::set<std::string> &running, const char *hen, int fade,
                 const std::string &card1, const std::string &card2, int percent, float dash = 0,
                 const std::string &played = "") {
    memcpy(fb, base, W * H * 4);
    roundButtons(fb, f, focus, hen);
    if (folder.empty()) {
        if (focus == 2 || focus == 3) rrect(fb, focus == 2 ? 72 : 246, 46, 170, 64, 32, 0xffffff, 55);
        centered(fb, f, 40, 157, 90, tr("Games", "Игры"), 0xffffff, tab ? 110 : 255);
        centered(fb, f, 40, 331, 90, tr("Media", "Медиа"), 0xffffff, tab ? 255 : 110);
        rrect(fb, tab ? 275 : 101, 106, 112, 4, 2, 0xffffff, 255);
    } else {
        int x = text(fb, f, 40, 96, 90, clip(folder, 32), 0xffffff, 255);
        x = icon(fb, f, 6, x + 40, 54);
        text(fb, f, 26, x, 85, tr("Back", "Назад"), 0xffffff, 180);
    }
    for (int i = 0; i < (int)games.size(); i++) {
        float rel = i - pos, d = rel < 0 ? -rel : rel, k = d < 1 ? 1 - d : 0;
        int s = 128 + (int)(92 * k), px = 248 + (int)(rel * 152) + (rel > 0 ? (int)(92 * (rel < 1 ? rel : 1)) : 0);
        if (px < -s || px > W) continue;
        if (k > 0.5f) tileGlow(fb, px - 6, 154, s + 12, 34, (int)((web.on ? 70 : 255) * k), iconStyle);
        tile(fb, px, 160, s, 28, games[i].icon, 255, wholeIcon(games[i].id));
        if (web.on) { // the silk moves with its tile; the chosen one is only held by the edges
            if (s > 160) frameOn(fb, web.chosen, px, 160, s, 255);
            else frameOn(fb, i % 3 == 1 ? web.tile2 : web.tile, px, 160, s, 255, i % 2 == 0);
        }
        if (running.count(games[i].id)) { // green dot: this app is open
            rrect(fb, px + s - 30, 154, 36, 36, 18, 0xffffff, 255);
            rrect(fb, px + s - 25, 159, 26, 26, 13, 0x2ecc71, 255);
        }
    }
    text(fb, f, 30, 96, 470, status, 0xffffff, 230);
    if (games.empty()) {
        if (dash > 0) return; // the widgets or favourites are there
        text(fb, f, 48, 96, 690, folder.empty() ? tr("Nothing here", "Здесь пусто") : tr("The folder is empty", "Папка пуста"), 0xffffff, 255);
        int x = icon(fb, f, 5, 96, 750);
        text(fb, f, 30, x, 782, folder.empty() ? tr("Create a folder", "Создать папку") : tr("Choose games and apps", "Выбрать игры и приложения"), 0xffffff, 200);
        return;
    }
    int shown = dash < 0.5f ? (int)(fade * (1 - dash * 2)) : 0; // gives way to the widgets
    if (!shown) return; // hidden while scrolling: nothing to draw
    auto a = [shown](int v) { return v * shown / 255; }; // the whole lower block fades in
    bool dir = counts[sel] >= 0, open = running.count(games[sel].id), play = focus == 0 || focus == 8;
    text(fb, f, 72, 96, 690, clip(games[sel].name, 44), 0xffffff, a(255));
    std::string sub = games[sel].id == "L:" ? std::string(tr("Items: ", "Элементов: ")) + std::to_string(counts[sel]) : dir ? std::string(tr("Folder. Items: ", "Папка. Элементов: ")) + std::to_string(counts[sel]) : games[sel].id;
    int end = text(fb, f, 30, 100, 748, sub, 0xffffff, a(150));
    if (open) text(fb, f, 30, end + 40, 748, tr("Running now", "Запущено"), 0x2ecc71, a(255));
    const bool own = web.on && !web.play.px.empty(); // wooden buttons: dimmed while not chosen
    if (own) lay(fb, web.play, 83, 779, web.play.w, web.play.h, a(play ? 255 : 165));
    else rrect(fb, 96, 800, 280, 80, 40, 0xffffff, a(play ? 255 : 60));
    const char *label = dir ? tr("Open", "Открыть") : open ? tr("Resume", "Вернуться") : tab ? tr("Open", "Открыть") : tr("Play", "Играть");
    centered(fb, f, 36, 236, 853, label, play && !own ? 0x10131c : 0xffffff, a(own && !play ? 210 : 255));
    if (own) lay(fb, web.more, 383, 786, web.more.w, web.more.h, a(focus == 1 ? 255 : 165));
    else rrect(fb, 396, 800, 80, 80, 40, 0xffffff, a(focus == 1 ? 255 : 60));
    text(fb, f, 36, 421, 849, "...", focus == 1 && !own ? 0x10131c : 0xffffff, a(own && focus != 1 ? 210 : 255));
    if (dir) return;
    if (!played.empty()) { // PS5-style pills: progress and play time, right edge fixed
        const int top = 848, high = 54;
        int w = 66 + width(f, 26, played), x = 1747 - w;
        rrect(fb, x, top, w, high, 14, 0x0b0d12, a(215));
        rrect(fb, x + 18, top + 16, 22, 22, 11, 0xffffff, a(255)); // clock face and hands
        rrect(fb, x + 28, top + 20, 3, 9, 1, 0x0b0d12, a(255));
        rrect(fb, x + 28, top + 26, 8, 3, 1, 0x0b0d12, a(255));
        text(fb, f, 26, x + 50, top + 36, played, 0xffffff, a(255));
        if (percent >= 0) {
            std::string done = std::to_string(percent) + "%";
            w = 68 + width(f, 26, done), x -= w + 32;
            rrect(fb, x, top, w, high, 14, 0x0b0d12, a(215));
            rrect(fb, x + 18, top + 32, 7, 6, 1, 0xffffff, a(255)); // three steps and a marker
            rrect(fb, x + 26, top + 27, 7, 11, 1, 0xffffff, a(255));
            rrect(fb, x + 34, top + 21, 7, 17, 1, 0xffffff, a(255));
            rrect(fb, x + 21, top + 17, 8, 8, 4, 0xffffff, a(255));
            text(fb, f, 26, x + 52, top + 36, done, 0xffffff, a(255));
        }
    }
    { // information card
        bool on = focus == 9;
        uint32_t ink = on ? 0x10131c : 0xffffff;
        rrect(fb, 96, 915, 420, 140, 24, on ? 0xffffff : 0x000000, a(on ? 255 : 130));
        text(fb, f, 30, 124, 962, tr("Information", "Сведения"), ink, a(255));
        text(fb, f, 24, 124, 1012, card1, ink, a(190));
    }
    bool on = focus == 10;
    uint32_t ink = on ? 0x10131c : 0xffffff;
    const TrophyCard &t = trophyCard;
    rrect(fb, 540, 915, 1000, 140, 24, on ? 0xffffff : 0x000000, a(on ? 255 : 130));
    if (card2.empty() || percent < 0 || !t.cup) { // still loading, or the game has no trophies
        text(fb, f, 30, 568, 962, tr("Trophies", "Трофеи"), ink, a(255));
        text(fb, f, 24, 568, 1012, card2.empty() ? std::string(tr("Loading...", "Загрузка...")) : card2, ink, a(190));
        return;
    }
    t.cup(fb, t.grade, 556, 931, 108, a(t.grade ? 255 : 110)); // large cup of the latest trophy
    int x = text(fb, f, 30, 684, 956, tr("Trophies", "Трофеи"), ink, a(255));
    text(fb, f, 24, x + 24, 955, card2 + "   " + std::to_string(percent) + "%", ink, a(180));
    text(fb, f, 28, 684, 998, t.name.empty() ? std::string(tr("Nothing earned yet", "Пока ничего не получено")) : clip(t.name, 30), ink, a(255));
    text(fb, f, 22, 684, 1028, t.when, ink, a(170));
    for (int k = 1; k < 5; k++) { // earned of each kind
        int cx = 1218 + (web.on ? 4 - k : k - 1) * 78; // the web theme: platinum first
        t.cup(fb, k, cx - 28, 931, 56, a(255));
        centered(fb, f, 26, cx, 1018, std::to_string(t.got[k]), ink, a(255));
    }
    rrect(fb, 684, 1040, 828, 7, 3, 0x808898, a(130));
    if (percent) rrect(fb, 684, 1040, percent < 2 ? 10 : 828 * percent / 100, 7, 3, 0x2ecc71, a(255));
}
}
