#pragma once
// Geometry the game DLL draws inside the game's frame (client/Compositor.cpp): the HUD picture as one
// textured rectangle, and 3D lines (Hitbox, Block Outline) projected with the camera of the very frame
// being drawn, so they no longer lag behind the view like the overlay window did.
// The projection is the HUD's CamProjector maths (MyClient.cpp). Pure code: tests/compositor_geometry.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>
#include "TabListChannel.h"

namespace MyClientCompositor {

// Vertex: position in clip space (x, y in -1..1), texture coordinate (u < 0 = plain colour),
// premultiplied RGBA colour.
struct Vertex { float x, y, u, v, r, g, b, a; };
static_assert(sizeof(Vertex) == 32);

// Eye position, rotation in degrees (Bedrock: yaw 0 looks along +Z, positive pitch looks down), vertical FOV.
struct Camera { float x = 0, y = 0, z = 0, yaw = 0, pitch = 0, fov = 70; };

struct Rgba { float r, g, b, a; };
inline Rgba FromRgb(uint32_t rgb, float alpha = 1.f) {   // 0xRRGGBB -> premultiplied
    return {((rgb >> 16) & 0xFF) / 255.f * alpha, ((rgb >> 8) & 0xFF) / 255.f * alpha, (rgb & 0xFF) / 255.f * alpha, alpha};
}

// The game's own camera of the frame (LevelRendererPlayer::setupCamera): view and projection matrices,
// column-major like glm (element row r, column c at [c * 4 + r]), and the world position they are
// relative to. With these the lines land exactly where the game draws, view bobbing included.
struct Matrices {
    float view[16], proj[16];
    float origin[3];    // subtracted from world points before the view matrix (camera-relative rendering)
};

class Projector {
    Camera cam_;
    double width_, height_, rx, ry, rz, ux, uy, uz, fx, fy, fz, focal;
    bool matrices_ = false;
    double mvp_[16] = {};   // proj * view
    double projY_ = 1;      // proj[1][1]: pixels per unit at w = 1 are projY_ * height / 2
    double origin_[3] = {};
    void Clip(const float p[3], double out[4]) const {
        const double v[4] = {p[0] - origin_[0], p[1] - origin_[1], p[2] - origin_[2], 1.0};
        for (int r = 0; r < 4; r++) out[r] = mvp_[r] * v[0] + mvp_[4 + r] * v[1] + mvp_[8 + r] * v[2] + mvp_[12 + r] * v[3];
    }
public:
    Projector(const Matrices& m, int width, int height) : width_(width), height_(height), matrices_(true) {
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 4; r++) {
                double sum = 0;
                for (int k = 0; k < 4; k++) sum += double(m.proj[k * 4 + r]) * m.view[c * 4 + k];
                mvp_[c * 4 + r] = sum;
            }
        for (int i = 0; i < 3; i++) origin_[i] = m.origin[i];
        projY_ = m.proj[5];
        rx = ry = rz = ux = uy = uz = fx = fy = fz = 0; focal = 1;
    }
    Projector(const Camera& c, int width, int height) : cam_(c), width_(width), height_(height) {
        const double rad = 3.14159265358979323846 / 180.0;
        const double yaw = c.yaw * rad, pitch = c.pitch * rad;
        fx = -std::sin(yaw) * std::cos(pitch); fy = -std::sin(pitch); fz = std::cos(yaw) * std::cos(pitch);
        rx = -std::cos(yaw); ry = 0.0; rz = -std::sin(yaw);
        ux = ry * fz - rz * fy; uy = rz * fx - rx * fz; uz = rx * fy - ry * fx;
        focal = (height / 2.0) / std::tan((c.fov > 1 && c.fov < 179 ? c.fov : 70) * rad / 2.0);
    }
    // World point -> camera space (x right, y up, z forward).
    void ToCam(const float p[3], double out[3]) const {
        const double dx = p[0] - cam_.x, dy = p[1] - cam_.y, dz = p[2] - cam_.z;
        out[0] = dx * rx + dy * ry + dz * rz; out[1] = dx * ux + dy * uy + dz * uz; out[2] = dx * fx + dy * fy + dz * fz;
    }
    // World point -> pixel, and how many pixels one world unit takes there (facing the camera). False behind it.
    bool Point(const float p[3], double& x, double& y, double& pixelsPerUnit) const {
        const double kNear = 0.05;
        if (matrices_) {
            double c[4];
            Clip(p, c);
            if (c[3] < kNear) return false;
            x = (c[0] / c[3] * 0.5 + 0.5) * width_; y = (0.5 - c[1] / c[3] * 0.5) * height_;
            pixelsPerUnit = std::fabs(projY_) * height_ / 2.0 / c[3];
        } else {
            double c[3];
            ToCam(p, c);
            if (c[2] < kNear) return false;
            x = width_ / 2.0 + c[0] / c[2] * focal; y = height_ / 2.0 - c[1] / c[2] * focal;
            pixelsPerUnit = focal / c[2];
        }
        const double lim = 1e5;
        return std::fabs(x) < lim && std::fabs(y) < lim;
    }
    // Segment a-b in pixels (clipped against the near plane). False when it is fully behind the camera.
    bool Segment(const float a[3], const float b[3], double& x0, double& y0, double& x1, double& y1) const {
        if (matrices_) {
            // Clip against w (in front of the camera), then divide; NDC y points up.
            const double kNearW = 0.05;
            double ca[4], cb[4];
            Clip(a, ca); Clip(b, cb);
            if (ca[3] < kNearW && cb[3] < kNearW) return false;
            if (ca[3] < kNearW) { const double t = (kNearW - ca[3]) / (cb[3] - ca[3]); for (int i = 0; i < 4; i++) ca[i] += (cb[i] - ca[i]) * t; }
            if (cb[3] < kNearW) { const double t = (kNearW - cb[3]) / (ca[3] - cb[3]); for (int i = 0; i < 4; i++) cb[i] += (ca[i] - cb[i]) * t; }
            x0 = (ca[0] / ca[3] * 0.5 + 0.5) * width_; y0 = (0.5 - ca[1] / ca[3] * 0.5) * height_;
            x1 = (cb[0] / cb[3] * 0.5 + 0.5) * width_; y1 = (0.5 - cb[1] / cb[3] * 0.5) * height_;
            const double lim = 1e5;
            return std::fabs(x0) < lim && std::fabs(x1) < lim && std::fabs(y0) < lim && std::fabs(y1) < lim;
        }
        const double kNear = 0.05;
        double ca[3], cb[3];
        ToCam(a, ca); ToCam(b, cb);
        if (ca[2] < kNear && cb[2] < kNear) return false;
        if (ca[2] < kNear) { const double t = (kNear - ca[2]) / (cb[2] - ca[2]); for (int i = 0; i < 2; i++) ca[i] += (cb[i] - ca[i]) * t; ca[2] = kNear; }
        if (cb[2] < kNear) { const double t = (kNear - cb[2]) / (ca[2] - cb[2]); for (int i = 0; i < 2; i++) cb[i] += (ca[i] - cb[i]) * t; cb[2] = kNear; }
        x0 = width_ / 2.0 + ca[0] / ca[2] * focal; y0 = height_ / 2.0 - ca[1] / ca[2] * focal;
        x1 = width_ / 2.0 + cb[0] / cb[2] * focal; y1 = height_ / 2.0 - cb[1] / cb[2] * focal;
        const double lim = 1e5;
        return std::fabs(x0) < lim && std::fabs(x1) < lim && std::fabs(y0) < lim && std::fabs(y1) < lim;
    }
};

class Builder {
    std::vector<Vertex>& out_;
    double width_, height_;
    void Push(double px, double py, float u, float v, const Rgba& c) {
        out_.push_back({static_cast<float>(px / width_ * 2.0 - 1.0), static_cast<float>(1.0 - py / height_ * 2.0), u, v, c.r, c.g, c.b, c.a});
    }
public:
    Builder(std::vector<Vertex>& out, int width, int height) : out_(out), width_(width), height_(height) {}
    // The whole HUD picture over the frame (two triangles).
    void Picture() {
        const Rgba w{1, 1, 1, 1};
        Push(0, 0, 0, 0, w); Push(width_, 0, 1, 0, w); Push(0, height_, 0, 1, w);
        Push(width_, 0, 1, 0, w); Push(width_, height_, 1, 1, w); Push(0, height_, 0, 1, w);
    }
    // A textured rectangle (the whole texture, u/v 0..1) in pixels.
    void Image(double x0, double y0, double x1, double y1) {
        const Rgba w{1, 1, 1, 1};
        Push(x0, y0, 0, 0, w); Push(x1, y0, 1, 0, w); Push(x0, y1, 0, 1, w);
        Push(x1, y0, 1, 0, w); Push(x1, y1, 1, 1, w); Push(x0, y1, 0, 1, w);
    }
    // A line of `thickness` pixels as a quad (two triangles).
    void Line(double x0, double y0, double x1, double y1, double thickness, const Rgba& c) {
        const double dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-6) return;
        const double nx = -dy / len * thickness / 2.0, ny = dx / len * thickness / 2.0;
        Push(x0 + nx, y0 + ny, -1, 0, c); Push(x1 + nx, y1 + ny, -1, 0, c); Push(x0 - nx, y0 - ny, -1, 0, c);
        Push(x1 + nx, y1 + ny, -1, 0, c); Push(x1 - nx, y1 - ny, -1, 0, c); Push(x0 - nx, y0 - ny, -1, 0, c);
    }
    void Line3D(const Projector& p, const float a[3], const float b[3], double thickness, const Rgba& c) {
        double x0, y0, x1, y1;
        if (p.Segment(a, b, x0, y0, x1, y1)) Line(x0, y0, x1, y1, thickness, c);
    }
};

// An OriginX user's name tag as the game draws it this frame (NameTagRenderObject): where, its scale (mScale,
// 1 for a normal tag), the line height in font pixels and the background size (0 = unknown).
// 2026-11-20 log (test64): scale=1 lineHeight=10 width=12 for the 4-letter name 'n9z6', so the scale is not world
// units per font pixel (a 10-block icon was dropped as too large: no logo) and width reads as half the text width.
struct NameMark { float pos[3]; float scale; float lineHeight; float width; };
constexpr uint32_t kMaxNameMarks = 64;
// Tuning of the icon beside the tag (author 2026-11-20: left of the name, seen through walls like the tag).
// The line height in font pixels when the game gives none.
constexpr double kDefaultLineHeight = 10.0;
constexpr double kFontPixel = 0.025;   // world units per font pixel at scale 1 (the usual Minecraft text in the world)
// 2026-12-10 author screenshot (test226, 4.5 screen px per font px): the logo was a whole line tall (10 px), sat
// below the capital letters (7 px, from the line's top) and 5 px left of the name. The author asked for it as tall as
// the letters, level with them and close to the name. The name moved 14 font px right for 3 inserted spaces.
constexpr double kMarkVisible = 0.7;          // the logo's height as a share of the line: the capitals' 7 of 10
constexpr double kLogoInset = 4.0 / 64.0;     // the clear border around the logo in LogoMarkPixels (4..60 of 64)
// How far below the line's top the logo starts, in font px. test234 (author 2026-12-11, "もうちょい下"): with 0 the
// logo's drawn part ended 0.7 font px above the name's baseline.
constexpr double kLogoDrop = 0.7;
// Three author screenshots (2026-12-10: test226, test227 and test231, where the logo overlapped the name, "ずれすぎ")
// fit one model: the game centres the text, a space is 4 font px, and the native half width belongs to the text the
// game measured. So the name starts (spaces * 2 + our widening + kNameOffset) font px after textLeft (the tag point
// minus the half width). The test227/226 tags showed a nick narrower than the real name; the background kept the real
// name's width (fixed now: NickHalfWidthDelta). Approved look (test227 preview): ~12 px left of the logo, ~6 px gap,
// ~10 px right of the name, at 4.3 px per font px.
constexpr double kSpaceAdvance = 4.0;         // font px per space
constexpr double kNameOffset = -0.35;         // measured: name start - textLeft - spaces * 2 - widening
constexpr double kLogoNameGap = 1.5;          // font px between the logo's visible right edge and the name
// The background's widening (half width) for n spaces: 2 per space keeps the native margin right of the name, +2 on
// both sides for room (6 for 2). test232 (author 2026-12-11) measured left of the logo 1 + widening + 2 * spaces -
// gap - logo and right of the name 1 + widening - 2 * spaces font px: 2 spaces and 6 give about 2.5 and 3.
inline int MarkWidening(int spaces) { return spaces > 0 ? spaces * 2 + 2 : 0; }
// Width of tag text in the game's font (advance including the 1 px gap), skipping the 3-byte colour codes.
inline int TagTextWidth(std::string_view text) {
    int width = 0;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA7) { i += 3; continue; }
        if (c >= 0x80) {   // other UTF-8 characters: one glyph
            size_t n = 1;
            while (i + n < text.size() && (static_cast<unsigned char>(text[i + n]) & 0xC0) == 0x80) ++n;
            width += 6; i += n; continue;
        }
        switch (c) {
            case '!': case '\'': case ',': case '.': case ':': case ';': case '|': case 'i': width += 2; break;
            case '`': case 'l': width += 3; break;
            case ' ': case '"': case '(': case ')': case '*': case 'I': case '[': case ']': case 't': case '{': case '}':
                width += 4; break;
            case '<': case '>': case 'f': case 'k': width += 5; break;
            case '@': case '~': width += 7; break;
            default: width += 6;
        }
        ++i;
    }
    return width;
}
// The change of the native half width when the nick replaces the real name in the text.
inline int NickHalfWidthDelta(std::string_view real, std::string_view nick) {
    return static_cast<int>(std::lround((TagTextWidth(nick) - TagTextWidth(real)) / 2.0));
}
// Spaces put before the name to make room for the logo and the gap after it.
// The logos are drawn last, over everything, so a game menu (settings, pause, inventory) would show the logos of
// the name tags in the world behind it. Chat is a game screen too, but the world and its name tags stay visible
// there, so the logos stay (author 2026-12-10).
inline bool NameLogosShown(bool gameMenuOpen, bool chatOpen) { return !gameMenuOpen || chatOpen; }

// The left margin minus the right one is spaces * 4 - gap - logo width (test232), so the count closest to 0.
// (The 3.04 that used to be added here put one space too many: 5.5 font px left of the logo, 1.8 right of the name.)
inline int MarkSpaces(float lineHeight) {
    const double line = lineHeight > 0.f ? lineHeight : kDefaultLineHeight;
    const double needed = std::round((kLogoNameGap + line * kMarkVisible) / kSpaceAdvance);
    return needed <= 512 ? static_cast<int>(needed) : 0;
}
// A tier colour is a three-byte Bedrock formatting code. Return the number of newly inserted
// spaces, 0 for an existing gap, or -1 when the native background cannot be widened.
inline int StyleNameMark(std::string& text, std::string_view colour, float lineHeight, int* halfWidth) {
    // MatchMarkName accepts at most 512 visible bytes. Reject nonsensical game dimensions before allocating.
    const int spaces = MarkSpaces(lineHeight);
    const size_t first = text.find_first_not_of(' ');
    const bool hasColour = first != text.npos && std::string_view(text).substr(first, colour.size()) == colour;
    const int oldSpaces = hasColour && first <= 512 ? static_cast<int>(first) : 0;
    const int delta = spaces - oldSpaces;
    const int extra = MarkWidening(spaces) - MarkWidening(oldSpaces);
    const bool canWiden = spaces && halfWidth && *halfWidth >= MarkWidening(oldSpaces) &&
                          (extra <= 0 || *halfWidth <= (std::numeric_limits<int>::max)() - extra);
    const int addSpaces = canWiden && delta > 0 ? delta : 0;
    const size_t growth = addSpaces + (hasColour ? 0 : colour.size());
    if (growth > text.capacity() - text.size()) text.reserve(text.size() + growth);
    if (!hasColour) text.insert(0, colour);
    if (!canWiden) return -1;
    if (addSpaces) text.insert(0, addSpaces, ' ');
    else if (delta < 0) text.erase(0, -delta);
    *halfWidth += extra;
    return addSpaces;
}

struct NameMarkBatch {
    NameMark marks[kMaxNameMarks]{};
    uint32_t count{};
    uint64_t frame{}, at{};
};

// Accessed under the compositor input lock. Keep the latest extraction for the legacy camera;
// with matrices a subsequent extraction must never change the batch that Present can see.
class NameMarkFrames {
    NameMarkBatch latest_, drawing_;
    bool pending_ = false, warned_ = false;
    unsigned mismatches_ = 0;
public:
    void Submit(const NameMark* list, uint32_t count, uint64_t frame, uint64_t at) {
        latest_.count = list ? (std::min)(count, kMaxNameMarks) : 0;
        if (latest_.count) std::copy_n(list, latest_.count, latest_.marks);
        latest_.frame = frame;
        latest_.at = at;
        pending_ = true;
    }
    bool Latch(uint64_t matrixFrame) {
        drawing_.count = pending_ ? latest_.count : 0;
        if (drawing_.count) std::copy_n(latest_.marks, drawing_.count, drawing_.marks);
        drawing_.at = pending_ ? latest_.at : 0;
        drawing_.frame = latest_.frame;
        const bool mismatch = pending_ && latest_.frame != matrixFrame;
        pending_ = false;
        if (!mismatch) mismatches_ = 0;
        else if (!warned_ && ++mismatches_ == 10) {
            warned_ = true;
            return true;
        }
        return false;
    }
    const NameMarkBatch& ForDraw(bool haveMatrices) const { return haveMatrices ? drawing_ : latest_; }
};

// The icon's rectangle in pixels, inside the widened tag. False when it is behind the camera or too small or large.
inline bool NameMarkRect(const Projector& p, const NameMark& m, double screenHeight, double& x0, double& y0, double& x1, double& y1) {
    double x, y, perUnit;
    if (!(m.scale > 0.f) || !p.Point(m.pos, x, y, perUnit)) return false;
    const double font = perUnit * m.scale * kFontPixel;         // screen pixels per font pixel
    const double line = m.lineHeight > 0.f ? m.lineHeight : kDefaultLineHeight;
    const double visible = line * kMarkVisible * font;
    const double size = visible / (1.0 - 2.0 * kLogoInset);   // the texture, clear border included
    if (size < 3.0 || size > screenHeight / 2) return false;
    // width is the widened half width; the name starts spaces * 2 + widening + kNameOffset after x - width (see
    // kNameOffset). The logo ends kLogoNameGap before the name, its top kLogoDrop below the line's top.
    const double textLeft = x - (m.width > 0.f ? m.width : 0.0) * font;
    const int spaces = MarkSpaces(m.lineHeight);
    const double nameStart = spaces * kSpaceAdvance / 2 + MarkWidening(spaces) + kNameOffset;
    const double visibleRight = textLeft + (nameStart - kLogoNameGap) * font;
    x1 = visibleRight + kLogoInset * size;
    x0 = x1 - size;
    y0 = y + kLogoDrop * font - kLogoInset * size;
    y1 = y0 + size;
    return true;
}

// Hitboxes: only the visible segments of each edge, of the kinds in `filter` (bit = kind), in `colors`
// (0xRRGGBB by kind). For games where client/HitboxWorld.cpp cannot draw them in the world.
inline void AddHitboxes(Builder& b, const Projector& p, const MyClientTabList::Box* boxes, uint32_t count, uint32_t filter, double thickness,
                        const uint32_t colors[4]) {
    for (uint32_t i = 0; i < count; i++) {
        const auto& box = boxes[i];
        if (!((filter >> (box.kind & 3)) & 1u)) continue;
        const Rgba c = FromRgb(colors[box.kind & 3]);
        for (int e = 0; e < 12; e++) {
            float a[3], z[3];
            MyClientTabList::Corner(box, MyClientTabList::kEdges[e][0], a);
            MyClientTabList::Corner(box, MyClientTabList::kEdges[e][1], z);
            const int n = static_cast<int>(MyClientTabList::BoxSegments);
            for (int s = 0; s < n; s++) {
                if (!((box.visible[e] >> s) & 1)) continue;
                float p0[3], p1[3];
                for (int k = 0; k < 3; k++) { p0[k] = a[k] + (z[k] - a[k]) * s / n; p1[k] = a[k] + (z[k] - a[k]) * (s + 1) / n; }
                b.Line3D(p, p0, p1, thickness, c);
            }
        }
    }
}

// Block Outline: the 12 edges of the block at (x, y, z), slightly enlarged so it sits on the game's own outline.
inline void AddBlockOutline(Builder& b, const Projector& p, int x, int y, int z, uint32_t rgb, double thickness) {
    const float g = 0.004f;
    MyClientTabList::Box box{};
    box.min[0] = x - g; box.min[1] = y - g; box.min[2] = z - g;
    box.max[0] = x + 1 + g; box.max[1] = y + 1 + g; box.max[2] = z + 1 + g;
    const Rgba c = FromRgb(rgb);
    for (int e = 0; e < 12; e++) {
        float a[3], z2[3];
        MyClientTabList::Corner(box, MyClientTabList::kEdges[e][0], a);
        MyClientTabList::Corner(box, MyClientTabList::kEdges[e][1], z2);
        b.Line3D(p, a, z2, thickness, c);
    }
}
}  // namespace MyClientCompositor
