#pragma once
// Puts a module's picture (ModulePictures.h) together at the size the menu needs: the game's own pictures below, our
// pixels over them, and the paler look of a module that is off. Host-tested (tests/module_pictures.cpp).
#include "ItemIcons.h"
#include "ModulePictures.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace ModulePictures {
constexpr int kGrid = 32;

// The picture's size in pixels for the menu's scale. The game's items are 16 pixels wide: where a whole multiple of that is
// close, it is taken, so their pixels are all the same size.
inline int PixelSize(float scale)
{
    const float size = kGrid * scale;
    const float whole = std::max(1.0f, std::round(size / 16)) * 16;
    return std::max(8, (int)std::lround(std::fabs(size / whole - 1) <= 0.12f ? whole : size));
}

// `in` (premultiplied) at w x h: each new pixel is the average of what it covers. Enlarged by whole steps it stays sharp.
inline ItemIcons::Image Scaled(const ItemIcons::Image& in, int w, int h)
{
    ItemIcons::Image out;
    if (in.w <= 0 || in.h <= 0 || w <= 0 || h <= 0 || in.bgra.size() < (size_t)in.w * in.h) return out;
    out.w = w; out.h = h;
    out.bgra.assign((size_t)w * h, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double x0 = (double)x * in.w / w, x1 = (double)(x + 1) * in.w / w, y0 = (double)y * in.h / h, y1 = (double)(y + 1) * in.h / h;
            double sum[4] = {}, area = 0;
            for (int v = (int)y0; v < in.h && v < y1; ++v)
                for (int u = (int)x0; u < in.w && u < x1; ++u) {
                    const double part = (std::min<double>(x1, u + 1) - std::max<double>(x0, u)) * (std::min<double>(y1, v + 1) - std::max<double>(y0, v));
                    if (part <= 1e-9) continue;
                    const uint32_t p = in.bgra[(size_t)v * in.w + u];
                    for (int c = 0; c < 4; ++c) sum[c] += part * ((p >> (c * 8)) & 0xFF);
                    area += part;
                }
            uint32_t p = 0;
            for (int c = 0; c < 4; ++c) p |= (uint32_t)std::lround(sum[c] / area) << (c * 8);
            out.bgra[(size_t)y * w + x] = p;
        }
    return out;
}

// `from` over `to`, its corner at (x, y); both premultiplied. What is outside `to` is cut.
inline void Over(ItemIcons::Image& to, const ItemIcons::Image& from, int x, int y)
{
    for (int v = std::max(0, -y); v < from.h && y + v < to.h; ++v)
        for (int u = std::max(0, -x); u < from.w && x + u < to.w; ++u) {
            const uint32_t s = from.bgra[(size_t)v * from.w + u], left = 255 - (s >> 24);
            uint32_t& d = to.bgra[(size_t)(y + v) * to.w + x + u];
            uint32_t p = 0;
            for (int c = 0; c < 32; c += 8) p |= std::min<uint32_t>(255, ((s >> c) & 0xFF) + (((d >> c) & 0xFF) * left + 127) / 255) << c;
            d = p;
        }
}

inline int Index(char letter)
{
    if (letter >= 'A' && letter <= 'Z') return letter - 'A';
    if (letter >= 'a' && letter <= 'z') return letter - 'a' + 26;
    if (letter >= '0' && letter <= '9') return letter - '0' + 52;
    return letter == '+' ? 62 : letter == '*' ? 63 : -1;
}

inline ItemIcons::Image Art(const Picture& picture)
{
    ItemIcons::Image out;
    if (!picture.art) return out;
    out.w = out.h = kGrid;
    out.bgra.assign(kGrid * kGrid, 0);
    for (int i = 0; i < kGrid * kGrid && picture.art[i]; ++i)
        if (const int c = Index(picture.art[i]); c >= 0) out.bgra[i] = kColours[picture.firstColour + c];
    ItemIcons::Premultiply(out);
    return out;
}

// `game`: a picture for each of the layers, in order.
inline ItemIcons::Image Compose(const Picture& picture, int size, bool on, const std::vector<const ItemIcons::Image*>& game)
{
    ItemIcons::Image out;
    out.w = out.h = size;
    out.bgra.assign((size_t)size * size, 0);
    const auto at = [&](int v) { return (int)std::lround((double)v * size / kGrid); };
    for (int l = 0; l < picture.layers && l < (int)game.size(); ++l) {
        const Layer& layer = kLayers[picture.firstLayer + l];
        const int side = at(layer.size);
        if (game[l]) Over(out, game[l]->w == side && game[l]->h == side ? *game[l] : Scaled(*game[l], side, side), at(layer.x), at(layer.y));
    }
    if (const ItemIcons::Image art = Art(picture); art.w) Over(out, Scaled(art, size, size), 0, 0);
    if (!on)
        for (uint32_t& p : out.bgra) {
            const uint32_t b = p & 0xFF, g = (p >> 8) & 0xFF, r = (p >> 16) & 0xFF;
            const float grey = 0.299f * r + 0.587f * g + 0.114f * b;
            const auto pale = [&](uint32_t c) { return (uint32_t)std::lround(std::min<float>((float)(p >> 24), (grey + (c - grey) * 0.70f) * 0.86f)); };
            p = (p & 0xFF000000u) | pale(r) << 16 | pale(g) << 8 | pale(b);
        }
    return out;
}
}  // namespace ModulePictures
