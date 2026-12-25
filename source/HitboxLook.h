#pragma once
// The look of the Hitbox module (author, 2026-12-23): a box whose colour runs through the rainbow (or a chosen colour), a
// red line round it at eye height and a blue line where the body looks. Pure code: tests/hitbox_look.cpp.
// client/HitboxWorld.cpp draws it inside the game's world the way the game draws its block outline, so what is behind a body or
// a block is hidden by the game's depth buffer. That way draws lines of one pixel: a wider one is several, side by side.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "FeatureData.h"
#include "TabListChannel.h"

namespace MyClientHitboxLook {

// ---- Colours ----
// Speed 1 (slow) to 10 (fast); 5 = once round in 4 seconds, as in the approved sample.
constexpr int kSlowest = 1, kFastest = 10, kDefaultSpeed = 5;
constexpr uint32_t PeriodMs(int speed)
{
    return 20000u / static_cast<uint32_t>(speed < kSlowest ? kSlowest : speed > kFastest ? kFastest : speed);
}
constexpr uint32_t kDefaultPeriodMs = PeriodMs(kDefaultSpeed);

inline uint32_t RainbowRgb(uint64_t ms, uint32_t periodMs)
{
    const uint32_t period = periodMs ? periodMs : kDefaultPeriodMs;
    const double hue = 6.0 * double(ms % period) / period;   // saturation 0.65, full brightness
    const auto channel = [hue](double shift) {
        const double k = std::fmod(shift + hue, 6.0);
        const double part = std::clamp(std::min(k, 4.0 - k), 0.0, 1.0);
        return static_cast<uint32_t>(std::lround(255.0 * (1.0 - 0.65 * part)));
    };
    return channel(5) << 16 | channel(3) << 8 | channel(1);
}
// A colour field of the channel: a chosen colour, or the rainbow of this moment.
inline uint32_t ColorOf(uint32_t field, uint64_t ms, uint32_t periodMs)
{
    return (field & MyClientFeatures::HitboxCustom) ? (field & 0xFFFFFFu) : RainbowRgb(ms, periodMs);
}
// The eye line and the look line have no rainbow: 0 = off.
inline bool LineOn(uint32_t field) { return (field & MyClientFeatures::HitboxCustom) != 0; }

// ---- Where a body looks ----
struct Vec { float x, y, z; };
// Degrees, as the game keeps them: yaw 0 looks along +Z and 90 along -X, a positive pitch looks down.
inline Vec LookDirection(float pitch, float yaw)
{
    constexpr double rad = 3.14159265358979323846 / 180;
    const double p = pitch * rad, y = yaw * rad;
    return {float(-std::sin(y) * std::cos(p)), float(-std::sin(p)), float(std::cos(y) * std::cos(p))};
}
// An angle between two ticks, the short way round.
inline float TurnBetween(float before, float now, float part)
{
    return before + std::remainder(now - before, 360.f) * part;
}
// Projectiles keep yaw and pitch the other way round (atan2 of their speed, without the minus signs of a head). Learned from
// a flight that fits only one of the two readings.
inline Vec Mirror(const Vec& v) { return {-v.x, -v.y, v.z}; }
enum class Flight { Unknown, Plain, Mirrored };
inline Flight FliesMirrored(float pitch, float yaw, const Vec& travel)
{
    const float speed = std::sqrt(travel.x * travel.x + travel.y * travel.y + travel.z * travel.z);
    if (!(speed > 0.2f)) return Flight::Unknown;   // blocks a tick
    const auto along = [&](const Vec& v) { return (v.x * travel.x + v.y * travel.y + v.z * travel.z) / speed; };
    const Vec plain = LookDirection(pitch, yaw);
    const float a = along(plain), b = along(Mirror(plain));
    if (a > 0.97f && b < 0.9f) return Flight::Plain;
    if (b > 0.97f && a < 0.9f) return Flight::Mirrored;
    return Flight::Unknown;
}
// Actor::getEyePos gives the eyes where the body was one tick ago: it asks for them with a share of 0 between the last two
// ticks. The body has moved on since (author, 2026-12-24: the eye line and the look line left the box in a jump).
inline Vec EyesNow(const Vec& eyes, const Vec& before, const Vec& now)
{
    return {eyes.x + (now.x - before.x), eyes.y + (now.y - before.y), eyes.z + (now.z - before.z)};
}
// The eyes above the box's bottom. Dropped items and most objects have none of their own: 85% of the height, as Minecraft does.
inline float EyeHeight(float own, float height)
{
    return own > height * 0.05f && own < height * 0.99f ? own : height * 0.85f;
}

// Where the game draws a body's picture, seen from the body's own place (blocks). The experience orb's model is a picture of 16
// by 16 that starts at 0 instead of being centred, drawn at scale 0.3: its middle is 0.15 blocks toward +X (the yaw does not
// turn it; author, 2026-12-24: the orb's box was beside the orb).
constexpr int kExperienceOrb = 69;   // the game's ActorType
inline Vec PictureOffset(int type) { return type == kExperienceOrb ? Vec{0.15f, 0, 0} : Vec{0, 0, 0}; }

// ---- Lines of a fixed width ----
constexpr int LineWidth(uint32_t screenHeight) { return screenHeight >= 1400 ? 3 : 2; }   // pixels
struct Line { float v[2][3]; };   // relative to the camera's render origin; one pixel wide as the game draws it

// The view and projection of the frame being drawn (column-major).
class Pen {
    double r_[9]{}, t_[3]{}, unit_ = 0;
    int width_ = 0;
    static constexpr double kNear = 0.05;
    static constexpr double kNearer = 1 - 1 / 512.0;   // toward the eye: no flicker on a surface the line lies on
    static constexpr double kApart = 0.97;             // pixels between two lines: a full one leaves holes where it rounds up
public:
    Pen(const float view[16], const float proj[16], float screenHeight, int width) : width_(width)
    {
        bool ok = screenHeight > 0 && width > 0 && std::isfinite(proj[5]) && std::fabs(proj[5]) > 1e-3f;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) { r_[row * 3 + col] = view[col * 4 + row]; ok = ok && std::isfinite(view[col * 4 + row]); }
            t_[row] = view[12 + row];
            ok = ok && std::isfinite(view[12 + row]);
        }
        if (ok) unit_ = 2 / (double(screenHeight) * std::fabs(proj[5]));   // one pixel, one block away
    }
    bool Usable() const { return unit_ > 0; }
    double Depth(const double p[3]) const { return -(r_[6] * p[0] + r_[7] * p[1] + r_[8] * p[2] + t_[2]); }
    // Where the eye is, relative to the render origin.
    void Eye(double out[3]) const { for (int k = 0; k < 3; ++k) out[k] = -(r_[k] * t_[0] + r_[3 + k] * t_[1] + r_[6 + k] * t_[2]); }
    double PixelsPerBlock(double depth) const { return 1 / (unit_ * std::max(depth, kNear)); }
    // Adds the lines for one of width_ pixels. raise: half line widths by which both ends are lifted (1 for one on the ground).
    void Make(const double from[3], const double to[3], double raise, std::vector<Line>& out) const
    {
        if (!Usable()) return;
        const double half = width_ / 2.0;
        double q[2][3];
        for (int end = 0; end < 2; ++end) {
            const double* p = end ? to : from;
            const double y = p[1] + raise * half * unit_ * std::max(Depth(p), kNear);
            for (int k = 0; k < 3; ++k) q[end][k] = r_[k * 3] * p[0] + r_[k * 3 + 1] * y + r_[k * 3 + 2] * p[2] + t_[k];
        }
        const double d0 = -q[0][2], d1 = -q[1][2];
        if (!(d0 > kNear) && !(d1 > kNear)) return;
        if (!(d0 > kNear) || !(d1 > kNear)) {
            double* cut = d0 > kNear ? q[1] : q[0];
            const double part = (kNear - d0) / (d1 - d0);
            for (int k = 0; k < 3; ++k) cut[k] = q[0][k] + (q[1][k] - q[0][k]) * part;
            cut[2] = -kNear;
        }
        // Along the line on the screen (y up). The lines lie apart in the direction it covers fewer pixels in.
        double ax = q[1][0] / -q[1][2] - q[0][0] / -q[0][2], ay = q[1][1] / -q[1][2] - q[0][1] / -q[0][2];
        const double length = std::sqrt(ax * ax + ay * ay);
        if (length > 1e-9) { ax /= length; ay /= length; } else { ax = 1; ay = 0; }
        const bool across = std::fabs(ax) >= std::fabs(ay);
        for (int n = 0; n < width_; ++n) {
            const double side = (n - (width_ - 1) / 2.0) * kApart;
            Line line;
            for (int end = 0; end < 2; ++end) {
                const double pixel = unit_ * -q[end][2], on = end ? half : -half;
                const double c[3] = {(q[end][0] + (ax * on + (across ? 0 : side)) * pixel) * kNearer - t_[0],
                                     (q[end][1] + (ay * on + (across ? side : 0)) * pixel) * kNearer - t_[1], q[end][2] * kNearer - t_[2]};
                for (int k = 0; k < 3; ++k) line.v[end][k] = float(r_[k] * c[0] + r_[3 + k] * c[1] + r_[6 + k] * c[2]);
            }
            out.push_back(line);
        }
    }
};

// ---- One body ----
struct Body {
    double min[3]{}, max[3]{};   // relative to the camera's render origin
    float eye = 0;               // above min[1]
    Vec look{0, 0, 1};
    bool hasLook = true;
};
constexpr double kLookLength = 2;    // blocks
constexpr double kEyeRim = 0.01;     // the eye line is this much above and below the eyes

// The eye is in this body, or nearly: the own one in first person, whose lines would run across the picture.
inline bool EyeInside(const Pen& pen, const Body& body)
{
    constexpr double kNearly = 0.25;
    double eye[3];
    pen.Eye(eye);
    for (int k = 0; k < 3; ++k)
        if (!(eye[k] > body.min[k] - kNearly && eye[k] < body.max[k] + kNearly)) return false;
    return true;
}

inline void AddBody(const Pen& pen, const Body& body, std::vector<Line>& box, std::vector<Line>* eye, std::vector<Line>* look)
{
    for (const auto& edge : MyClientTabList::kEdges) {
        double p[2][3];
        for (int end = 0; end < 2; ++end)
            for (int k = 0; k < 3; ++k) p[end][k] = ((edge[end] >> k) & 1) ? body.max[k] : body.min[k];
        const bool ground = p[0][1] == body.min[1] && p[1][1] == body.min[1];
        pen.Make(p[0], p[1], ground ? 1 : 0, box);
    }
    const double level = body.min[1] + body.eye;
    const double middle[3] = {(body.min[0] + body.max[0]) / 2, level, (body.min[2] + body.max[2]) / 2};
    if (eye) {
        const bool apart = 2 * kEyeRim * pen.PixelsPerBlock(pen.Depth(middle)) > 3;
        for (int rim = 0; rim < (apart ? 2 : 1); ++rim) {
            const double y = apart ? level + (rim ? kEyeRim : -kEyeRim) : level;
            const double c[4][3] = {{body.min[0], y, body.min[2]}, {body.max[0], y, body.min[2]},
                                    {body.max[0], y, body.max[2]}, {body.min[0], y, body.max[2]}};
            for (int i = 0; i < 4; ++i) pen.Make(c[i], c[(i + 1) % 4], 0, *eye);
        }
    }
    if (look && body.hasLook) {
        const double end[3] = {middle[0] + body.look.x * kLookLength, middle[1] + body.look.y * kLookLength,
                               middle[2] + body.look.z * kLookLength};
        pen.Make(middle, end, 0, *look);
    }
}
}  // namespace MyClientHitboxLook
