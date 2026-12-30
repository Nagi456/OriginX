#pragma once
// The launcher's loading screen, look B (chosen by the author on 2026-12-28; the clock and the stars are from the author's own
// idea of 2026-12-15): the night sky turns round a clock, and the stars' trails grow with the percent until they close into
// circles. Drawn in software into an opaque 0x00RRGGBB buffer, so it does not need Direct2D; the launcher writes the percent
// and the words on top with GDI. What stands still (the sky, the dial) is made once for a window size; a frame copies it and
// adds the trails, the ring's light and the hands.
//
// All sizes are authored for a window of 1180 x 740 and scaled by Layout::s.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace LoadingClock
{
constexpr double kPi = 3.14159265358979323846, kTau = 2 * kPi;

struct Layout { double s, cx, cy, R; };
inline Layout LayoutFor(int w, int h)
{
    const double s = std::min(w / 1180.0, h / 740.0);
    return {s, w / 2.0, h / 2.0 + 4 * s, 186 * s};
}

// progress: 0..1, or < 0 when nothing reports one (a short light then goes round the ring). trail: how long the stars' trails
// are, 0..1.
struct Frame { double t, progress, trail; };

// The percent as it is shown: it follows the real one smoothly.
struct Motion
{
    double shown = -1, trail = .12;
    void Step(double target, double seconds)
    {
        const double k = 1 - std::exp(-std::max(0.0, seconds) * 5);
        const double to = std::min(target, 1.0);
        if (to < 0) shown = -1;
        else if (shown < 0) shown = 0;
        else shown = Between(shown + (to - shown) * k, shown, to);
        const double length = to < 0 ? .12 : to;
        trail = Between(trail + (length - trail) * k, trail, length);
    }
private:
    static double Between(double v, double a, double b) { return std::clamp(v, std::min(a, b), std::max(a, b)); }
};

struct Rgb { double r, g, b; };
constexpr Rgb kWhite{233, 240, 255}, kDim{150, 170, 214}, kBlue{47, 91, 255}, kCyan{31, 208, 255};   // the last two: the logo's
inline Rgb Mix(Rgb a, Rgb b, double k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }

// The numbers of the approved sample: the same generator gives the same sky.
class Random
{
    uint64_t seed_;
public:
    explicit Random(uint64_t seed) : seed_(seed) {}
    double operator()() { seed_ = seed_ * 16807 % 2147483647; return static_cast<double>(seed_) / 2147483647; }
};

struct Point { double x, y; };

// Outlines filled with exact edges: every line adds the area it covers to the pixels of its rows; a running sum over a row is
// then how much of each pixel is inside. Outlines may overlap; a hole goes the other way round.
class Mask
{
    std::vector<float> area_;
public:
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<float> cover;   // 0..1 for each pixel, after Fill
    void Begin(double left, double top, double right, double bottom)
    {
        x = static_cast<int>(std::floor(left)) - 1; y = static_cast<int>(std::floor(top)) - 1;
        w = static_cast<int>(std::ceil(right)) + 3 - x; h = static_cast<int>(std::ceil(bottom)) + 2 - y;
        area_.assign(static_cast<size_t>(w) * h + 2, 0.f);
    }
    void Add(const std::vector<Point>& outline, bool hole = false)
    {
        double twice = 0;
        for (size_t i = 0; i < outline.size(); ++i)
        {
            const auto& a = outline[i]; const auto& b = outline[(i + 1) % outline.size()];
            twice += a.x * b.y - b.x * a.y;
        }
        const bool turn = (twice < 0) != hole;
        for (size_t i = 0; i < outline.size(); ++i)
        {
            const auto& a = outline[i]; const auto& b = outline[(i + 1) % outline.size()];
            if (turn) Edge(b, a); else Edge(a, b);
        }
    }
    void Fill()
    {
        cover.resize(static_cast<size_t>(w) * h);
        for (int row = 0; row < h; ++row)
        {
            float sum = 0;
            for (int i = row * w; i < (row + 1) * w; ++i) { sum += area_[i]; cover[i] = std::clamp(std::fabs(sum), 0.f, 1.f); }
        }
    }
private:
    void Edge(Point a, Point b)
    {
        const auto inside = [&](Point p) { return Point{std::clamp(p.x - x, 0.0, w - 2.0), std::clamp(p.y - y, 0.0, h - 1.0)}; };
        a = inside(a); b = inside(b);
        if (a.y == b.y) return;
        const float way = a.y < b.y ? 1.f : -1.f;
        if (a.y > b.y) std::swap(a, b);
        const double slope = (b.x - a.x) / (b.y - a.y);
        double at = a.x;
        for (int row = static_cast<int>(a.y); row < static_cast<int>(std::ceil(b.y)); ++row)
        {
            const double part = std::min(row + 1.0, b.y) - std::max<double>(row, a.y), next = at + slope * part;
            const double from = std::min(at, next), to = std::max(at, next), total = part * way;
            const int first = static_cast<int>(from), end = static_cast<int>(std::ceil(to));
            float* line = area_.data() + static_cast<size_t>(row) * w;
            if (end <= first + 1)
            {
                const double middle = (at + next) / 2 - first;
                line[first] += static_cast<float>(total * (1 - middle));
                line[first + 1] += static_cast<float>(total * middle);
            }
            else
            {
                double covered = 0;   // of `total`, to the right of the line, up to this pixel's right side
                for (int i = first; i < end; ++i)
                {
                    const double l = std::max<double>(from, i), r = std::min<double>(to, i + 1);
                    const double crossed = (r - l) / (to - from), before = (l - from) / (to - from);
                    const double here = before + crossed * (1 - ((l + r) / 2 - i));   // the part of pixel i inside
                    line[i] += static_cast<float>(total * (here - covered));
                    covered = here;
                }
                line[end] += static_cast<float>(total * (1 - covered));
            }
            at = next;
        }
    }
};

// An outline turned by `turn` (clockwise) round (cx, cy).
struct Place
{
    double cx, cy, sin, cos;
    Place(double x, double y, double turn) : cx(x), cy(y), sin(std::sin(turn)), cos(std::cos(turn)) {}
    Point operator()(double x, double y) const { return {cx + x * cos - y * sin, cy + x * sin + y * cos}; }
};
inline std::vector<Point> Circle(const Place& at, double x, double y, double r)
{
    std::vector<Point> out;
    for (int i = 0; i < 40; ++i) out.push_back(at(x + std::cos(i * kTau / 40) * r, y + std::sin(i * kTau / 40) * r));
    return out;
}
inline void Curve(std::vector<Point>& out, const Place& at, Point a, Point bend, Point b)   // without its last point
{
    for (int i = 0; i < 14; ++i)
    {
        const double k = i / 14.0, l = 1 - k;
        out.push_back(at(l * l * a.x + 2 * l * k * bend.x + k * k * b.x, l * l * a.y + 2 * l * k * bend.y + k * k * b.y));
    }
}

class Scene
{
    struct Star { double a, r, size, light, phase; Rgb color; uint32_t from = 0, count = 0; };
    struct Spot { uint32_t angle, pixel; uint8_t cover; };                    // a pixel of a star's circle
    struct RingSpot { uint32_t angle, pixel; float core, halo, r; };
    int w_ = 0, h_ = 0;
    Layout l_{};
    std::vector<uint32_t> base_;
    std::vector<Star> stars_;
    std::vector<Spot> spots_;
    std::vector<RingSpot> ring_;
    float fade_[257]{};
    Mask mask_;
    std::vector<float> blur_, line_;

    static uint32_t Turn(double radians)   // a whole turn is 2^32: it goes round by itself
    {
        const double k = radians / kTau;
        return static_cast<uint32_t>(static_cast<uint64_t>((k - std::floor(k)) * 4294967296.0));
    }
    static double Ringed(double r, double radius, double width)
    {
        return std::clamp(std::min(r + .5, radius + width / 2) - std::max(r - .5, radius - width / 2), 0.0, 1.0);
    }
    static uint32_t Over(uint32_t under, Rgb c, double alpha)
    {
        const int a = static_cast<int>(std::clamp(alpha, 0.0, 1.0) * 65536);
        const auto part = [&](int shift, double v) {
            const int u = (under >> shift) & 255;
            return static_cast<uint32_t>(u + (((static_cast<int>(v) - u) * a + 32768) >> 16)) << shift;
        };
        return part(16, c.r) | part(8, c.g) | part(0, c.b);
    }
    static uint32_t Lit(uint32_t under, Rgb c, double alpha)   // light added to it
    {
        const auto part = [&](int shift, double v) { return static_cast<uint32_t>(std::min(255, static_cast<int>(((under >> shift) & 255) + v * alpha + .5))) << shift; };
        return part(16, c.r) | part(8, c.g) | part(0, c.b);
    }
    void Paint(std::vector<uint32_t>& px, Rgb c, double alpha)
    {
        mask_.Fill();
        Paint(px, mask_.cover, 0, 0, c, alpha);
    }
    void Paint(std::vector<uint32_t>& px, const std::vector<float>& cover, int dx, int dy, Rgb c, double alpha) const
    {
        const int x0 = std::max(0, mask_.x + dx), x1 = std::min(w_, mask_.x + dx + mask_.w);
        for (int y = std::max(0, mask_.y + dy); y < std::min(h_, mask_.y + dy + mask_.h); ++y)
        {
            const float* from = cover.data() + static_cast<size_t>(y - dy - mask_.y) * mask_.w - dx - mask_.x;
            uint32_t* to = px.data() + static_cast<size_t>(y) * w_;
            for (int x = x0; x < x1; ++x) if (from[x] > .002f) to[x] = Over(to[x], c, from[x] * alpha);
        }
    }
    template <class F> void Around(double cx, double cy, double reach, F&& each) const
    {
        for (int y = std::max(0, static_cast<int>(cy - reach)); y <= std::min(h_ - 1, static_cast<int>(cy + reach)); ++y)
            for (int x = std::max(0, static_cast<int>(cx - reach)); x <= std::min(w_ - 1, static_cast<int>(cx + reach)); ++x)
                each(static_cast<size_t>(y) * w_ + x, std::hypot(x + .5 - cx, y + .5 - cy));
    }
    void Glow(std::vector<uint32_t>& px, double cx, double cy, double reach, Rgb c, double alpha) const
    {
        Around(cx, cy, reach, [&](size_t i, double r) {
            const double k = r / reach;
            if (k < 1) px[i] = Lit(px[i], c, alpha * (k < .35 ? 1 - .68 * k / .35 : .32 * (1 - k) / .65));
        });
    }
    void FourPoints(std::vector<uint32_t>& px, double cx, double cy, double size)
    {
        const Place at(cx, cy, 0);
        std::vector<Point> out;
        const Point tip[4] = {{size, 0}, {0, size}, {-size, 0}, {0, -size}};
        const double in = size * .13 * std::sqrt(.5);
        const Point bend[4] = {{in, in}, {-in, in}, {-in, -in}, {in, -in}};
        for (int i = 0; i < 4; ++i) Curve(out, at, tip[i], bend[i], tip[(i + 1) % 4]);
        mask_.Begin(cx - size, cy - size, cx + size, cy + size);
        mask_.Add(out);
        Paint(px, {255, 255, 255}, 1);
    }

    // ---- made once for a size
    void Sky()
    {
        Random random(11);
        double table[64 * 64];
        for (double& v : table) v = random();
        const auto noise = [&](double x, double y) {
            const auto wrap = [](double v) { return v - 64 * std::floor(v / 64); };
            x = wrap(x); y = wrap(y);
            const int i = static_cast<int>(x) & 63, j = static_cast<int>(y) & 63, i1 = (i + 1) & 63, j1 = (j + 1) & 63;
            const double u = x - std::floor(x), v = y - std::floor(y), s = u * u * (3 - 2 * u), t = v * v * (3 - 2 * v);
            const double top = table[j * 64 + i] + (table[j * 64 + i1] - table[j * 64 + i]) * s, low = table[j1 * 64 + i] + (table[j1 * 64 + i1] - table[j1 * 64 + i]) * s;
            return top + (low - top) * t;
        };
        const auto clouds = [&](double x, double y) {
            double sum = 0, a = .5;
            for (int k = 0; k < 5; ++k) { sum += a * noise(x, y); x = x * 2.03 + 7; y = y * 2.03 + 3; a *= .5; }
            return sum;
        };
        const int step = std::max(1, static_cast<int>(2 * l_.s + .5)), cols = w_ / step + 2, rows = h_ / step + 2;
        std::vector<Rgb> coarse(static_cast<size_t>(cols) * rows);
        const double turn = -.42, band = .55;
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < cols; ++i)
            {
                const double X = (i * step - l_.cx) / l_.s, Y = (j * step - l_.cy) / l_.s, r = std::min(1.0, std::hypot(X / 760, Y / 560));
                Rgb c = Mix({17, 26, 66}, {4, 6, 20}, r);
                const double u = X * std::cos(turn) + Y * std::sin(turn), v = -X * std::sin(turn) + Y * std::cos(turn);
                const double f = clouds(u / 150 + 9, v / 90 + 4), g = clouds(u / 60 + 40, v / 42 + 17), across = (v + 40 * (f - .5)) / 130;
                const double b = std::exp(-across * across) * band, dust = b * std::clamp((f - .28) * 1.9, 0.0, 1.0), dark = b * std::clamp((g - .5) * 3, 0.0, 1.0) * .6;
                c.r += dust * 46 - dark * 8; c.g += dust * 62 - dark * 12; c.b += dust * 120 - dark * 24;
                coarse[static_cast<size_t>(j) * cols + i] = c;
            }
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x)
            {
                const int i = x / step, j = y / step;
                const double u = (x - i * step + .5) / step, v = (y - j * step + .5) / step, d = (random() - .5) * 1.6 + .5;   // (no bands in the dark)
                const Rgb* at = &coarse[static_cast<size_t>(j) * cols + i];
                const Rgb c = Mix(Mix(at[0], at[1], u), Mix(at[cols], at[cols + 1], u), v);
                const auto part = [&](double value) { return static_cast<uint32_t>(std::clamp(static_cast<int>(value + d), 0, 255)); };
                base_[static_cast<size_t>(y) * w_ + x] = part(c.r) << 16 | part(c.g) << 8 | part(c.b);
            }
    }
    void Numeral(int n)
    {
        static const char* const names[12] = {"XII", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI"};
        const double R = l_.R, h = R * .125, thick = h * .17, thin = h * .055, serif = h * .055, t = -h / 2, b = h / 2;
        const auto width = [&](char k) { return h * (k == 'I' ? .34 : .80); };
        const Place turned(l_.cx, l_.cy, n * kTau / 12);
        const double out = R * (.80 + .575) / 2;
        const auto at = [&](double x, double y) { return turned(x, y - out); };
        const auto shape = [&](Point p, Point q, Point r, Point s) { mask_.Add({at(p.x, p.y), at(q.x, q.y), at(r.x, r.y), at(s.x, s.y)}); };
        const auto foot = [&](double x0, double x1, double y) { shape({x0, y - serif / 2}, {x1, y - serif / 2}, {x1, y + serif / 2}, {x0, y + serif / 2}); };
        double x = 0;
        for (const char* k = names[n]; *k; ++k) x -= width(*k) / 2;
        for (const char* k = names[n]; *k; ++k)
        {
            const double w = width(*k), m = x + w / 2, l = x + w * .17, r = x + w * .83;
            if (*k == 'I')
            {
                shape({m - thick / 2, t}, {m + thick / 2, t}, {m + thick / 2, b}, {m - thick / 2, b});
                foot(m - w * .42, m + w * .42, t); foot(m - w * .42, m + w * .42, b);
            }
            else if (*k == 'V')
            {
                shape({l - thick / 2, t}, {l + thick / 2, t}, {m + thick * .32, b}, {m - thick * .32, b});
                shape({r - thin / 2, t}, {r + thin / 2, t}, {m + thick * .3, b}, {m - thick * .05, b});
                foot(l - w * .17, l + w * .17, t); foot(r - w * .14, r + w * .14, t);
            }
            else
            {
                shape({l - thick / 2, t}, {l + thick / 2, t}, {r + thick / 2, b}, {r - thick / 2, b});
                shape({r - thin / 2, t}, {r + thin / 2, t}, {l + thin / 2, b}, {l - thin / 2, b});
                foot(l - w * .16, l + w * .16, t); foot(r - w * .14, r + w * .14, t);
                foot(l - w * .14, l + w * .14, b); foot(r - w * .16, r + w * .16, b);
            }
            x += w;
        }
    }
    void Whole() { mask_.Begin(l_.cx - l_.R, l_.cy - l_.R, l_.cx + l_.R, l_.cy + l_.R); }
    void Spoke(double turn, double from, double to, double width)
    {
        const Place at(l_.cx, l_.cy, turn);
        mask_.Add({at(-width / 2, -from), at(width / 2, -from), at(width / 2, -to), at(-width / 2, -to)});
    }
    void Dial()
    {
        const double R = l_.R;
        Around(l_.cx, l_.cy, R * 1.02 + 2, [&](size_t i, double r) {
            uint32_t& p = base_[i];
            const double k = r / R, inside = std::clamp(R + .5 - r, 0.0, 1.0);
            const Rgb depth = k < .6 ? Mix({38, 66, 160}, {16, 28, 84}, k / .6) : Mix({16, 28, 84}, {6, 10, 34}, std::min(1.0, (k - .6) / .4));
            p = Over(p, depth, inside * (k < .6 ? .34 - .04 * k / .6 : .30 + .20 * std::min(1.0, (k - .6) / .4)));
            const struct { double at, width, alpha; } lines[] = {{1, .004, .28}, {.80, .0032, .42}, {.575, .0032, .30}, {.955, .0026, .20}, {.30, .0032, .26}};
            for (const auto& line : lines) p = Over(p, kWhite, Ringed(r, R * line.at, R * line.width) * line.alpha);
            p = Over(p, {120, 150, 230}, Ringed(r, R * .978, R * .012) * .16);
        });
        for (int kind = 0; kind < 3; ++kind)   // the marks: hours, minutes, quarters of a minute
        {
            Whole();
            for (int i = 0; i < 240; ++i)
                if (kind == (i % 20 == 0 ? 0 : i % 4 == 0 ? 1 : 2))
                    Spoke(i * kTau / 240, R * .862, R * (.862 + (kind == 0 ? .052 : kind == 1 ? .030 : .014)), R * (kind == 0 ? .0085 : .0034));
            Paint(base_, kWhite, kind == 0 ? .95 : kind == 1 ? .55 : .22);
        }
        Whole();
        for (int i = 0; i < 12; ++i) Numeral(i);
        Paint(base_, kWhite, .94);
        // The ring the light runs on: its core and the soft light beside it.
        ring_.clear();
        const double wide = R * .014;
        Around(l_.cx, l_.cy, R * 1.06 + 2, [&](size_t i, double r) {
            double dark = 1;
            for (int q = 14; q > 0; --q) dark *= 1 - .018 * (1.25 - q / 14.0) * Ringed(r, R * .978, wide * (1 + q * .62));
            if (dark > .999) return;
            const double x = static_cast<double>(i % w_) + .5 - l_.cx, y = static_cast<double>(i / w_) + .5 - l_.cy;
            ring_.push_back({Turn(std::atan2(x, -y)), static_cast<uint32_t>(i), static_cast<float>(Ringed(r, R * .978, wide)), static_cast<float>(1 - dark), static_cast<float>(r)});
        });
    }
    void Stars()
    {
        Random random(77);
        stars_.clear();
        const double turn = -.42;
        while (stars_.size() < 330)
        {
            const double a = random() * kTau, r = std::sqrt(196.0 * 196 + (860.0 * 860 - 196.0 * 196) * random());
            const double v = (-std::cos(a) * std::sin(turn) + std::sin(a) * std::cos(turn)) * r;
            if (random() > .35 + .65 * std::exp(-(v / 150) * (v / 150))) continue;
            Star s{};
            const double big = std::pow(random(), 5), tone = random();
            s.a = a; s.r = r * l_.s; s.size = (.45 + big * 1.5) * l_.s;
            s.light = (.25 + .75 * std::pow(random(), 1.6)) * std::clamp((r - 196) / 60, 0.0, 1.0);
            s.phase = random() * kTau; random();
            const Rgb own = tone < .2 ? Rgb{168, 196, 255} : tone > .88 ? Rgb{255, 226, 196} : Rgb{236, 242, 255};
            s.color = Mix(own, Mix(kBlue, kCyan, a / kTau), .42);
            stars_.push_back(s);
        }
        // Every pixel a star's trail can pass, in the order it passes them: which stars are near a pixel is looked up by the
        // whole pixels of its distance from the middle.
        const int reach = static_cast<int>(std::hypot(std::max(l_.cx, w_ - l_.cx), std::max(l_.cy, h_ - l_.cy))) + 3;
        std::vector<std::vector<uint16_t>> beside(static_cast<size_t>(reach) + 1);
        for (size_t i = 0; i < stars_.size(); ++i)
            for (int r = static_cast<int>(stars_[i].r) - 3; r <= static_cast<int>(stars_[i].r) + 3; ++r)
                if (r >= 0 && r <= reach) beside[r].push_back(static_cast<uint16_t>(i));
        struct Found { uint16_t star; Spot spot; };
        std::vector<Found> found;
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x)
            {
                const double dx = x + .5 - l_.cx, dy = y + .5 - l_.cy, r = std::sqrt(dx * dx + dy * dy);
                uint32_t angle = 0;
                bool known = false;
                for (const uint16_t i : beside[std::min(reach, static_cast<int>(r))])
                {
                    const int cover = static_cast<int>(Ringed(r, stars_[i].r, stars_[i].size * 1.2) * 255 + .5);
                    if (!cover) continue;
                    if (!known) { angle = Turn(std::atan2(dy, dx)); known = true; }
                    found.push_back({i, {angle, static_cast<uint32_t>(y) * w_ + x, static_cast<uint8_t>(cover)}});
                }
            }
        for (const auto& f : found) ++stars_[f.star].count;
        uint32_t at = 0;
        for (auto& s : stars_) { s.from = at; at += s.count; s.count = 0; }
        spots_.resize(at);
        for (const auto& f : found) { auto& s = stars_[f.star]; spots_[s.from + s.count++] = f.spot; }
        for (const auto& s : stars_)
            std::sort(spots_.begin() + s.from, spots_.begin() + s.from + s.count, [](const Spot& a, const Spot& b) { return a.angle < b.angle; });
    }
    void Make(int w, int h)
    {
        w_ = w; h_ = h; l_ = LayoutFor(w, h);
        base_.assign(static_cast<size_t>(w) * h, 0);
        for (int i = 0; i < 257; ++i) fade_[i] = static_cast<float>(std::pow(1 - i / 256.0, 1.2));
        Sky(); Dial(); Stars();
    }

    // ---- a frame
    void Trails(std::vector<uint32_t>& px, const Frame& frame) const
    {
        const double grown = std::clamp(frame.trail, 0.0, 1.0);
        for (const auto& s : stars_)
        {
            if (s.light < .004) continue;
            const double a = s.a + frame.t * .012, length = .012 + grown * 2.3 * (.72 + .28 * std::sin(s.phase));
            const uint32_t head = Turn(a), reach = static_cast<uint32_t>(std::min(length / kTau, .999) * 4294967296.0);
            if (s.count)
            {
                const Spot* const first = spots_.data() + s.from;
                size_t i = std::upper_bound(first, first + s.count, head, [](uint32_t v, const Spot& spot) { return v < spot.angle; }) - first;
                const float strength = static_cast<float>(s.light * .95 / 255 * 65536), scale = 256.f / static_cast<float>(reach);
                const int r = static_cast<int>(s.color.r), g = static_cast<int>(s.color.g), b = static_cast<int>(s.color.b);
                for (uint32_t n = 0; n < s.count; ++n)
                {
                    i = i ? i - 1 : s.count - 1;
                    const uint32_t behind = head - first[i].angle;
                    if (behind >= reach) break;
                    const int k = static_cast<int>(strength * first[i].cover * fade_[static_cast<int>(static_cast<float>(behind) * scale)]);
                    uint32_t& p = px[first[i].pixel];
                    const int ur = (p >> 16) & 255, ug = (p >> 8) & 255, ub = p & 255;
                    p = static_cast<uint32_t>(ur + ((r - ur) * k >> 16)) << 16 | static_cast<uint32_t>(ug + ((g - ug) * k >> 16)) << 8 | static_cast<uint32_t>(ub + ((b - ub) * k >> 16));
                }
            }
            const double x = l_.cx + std::cos(a) * s.r, y = l_.cy + std::sin(a) * s.r, size = s.size * .95;
            if (x < -3 || y < -3 || x > w_ + 3 || y > h_ + 3) continue;
            const double weight = size < .5 ? size * size * 4 : 1, edge = std::max(size, .5) + .5;   // (smaller than a pixel: fainter)
            Around(x, y, edge, [&](size_t i, double r) { px[i] = Over(px[i], {255, 255, 255}, std::clamp(edge - r, 0.0, 1.0) * weight * s.light); });
        }
    }
    void Light(std::vector<uint32_t>& px, double from, double span) const
    {
        const uint32_t start = Turn(from), reach = static_cast<uint32_t>(std::min(span / kTau, .99999999) * 4294967296.0);
        const bool whole = span >= kTau - 1e-6;
        const double turnOf = kTau / 4294967296.0;
        if (span <= 1e-4) return;
        for (const auto& s : ring_)
        {
            const uint32_t along = s.angle - start;
            double ends = 1;
            if (!whole)
            {
                const double into = along < reach ? std::min(along, reach - along) : -static_cast<double>(std::min(along - reach, 0u - along));
                ends = std::clamp(into * turnOf * s.r + .5, 0.0, 1.0);
                if (ends <= 0) continue;
            }
            const Rgb c = Mix(kBlue, kCyan, along < reach ? static_cast<double>(along) / reach : along - reach < 0u - along ? 1 : 0);
            px[s.pixel] = Over(px[s.pixel], c, ends * (1 - (1 - s.halo) * (1 - s.core)));
        }
    }
    // A slender leaf with a pierced ring, and its soft shadow on the dial.
    void Hand(std::vector<uint32_t>& px, double turn, double length, double wide, double ringAt, double ringR)
    {
        const double reach = length + l_.R * .08;
        const Place at(l_.cx, l_.cy, turn);
        mask_.Begin(l_.cx - reach, l_.cy - reach, l_.cx + reach, l_.cy + reach);
        const double low = -ringAt + ringR, high = -ringAt - ringR, bend = high - (length - ringAt) * .35;
        mask_.Add({at(-wide * .34, length * .2), at(wide * .34, length * .2), at(wide * .5, low), at(-wide * .5, low)});
        mask_.Add(Circle(at, 0, -ringAt, ringR + wide * .31));
        mask_.Add(Circle(at, 0, -ringAt, ringR - wide * .31), true);
        std::vector<Point> leaf;
        Curve(leaf, at, {-wide * .5, high}, {-wide * 1.5, bend}, {0, -length});
        Curve(leaf, at, {0, -length}, {wide * 1.5, bend}, {wide * .5, high});
        leaf.push_back(at(wide * .5, high));
        mask_.Add(leaf);
        mask_.Add(Circle(at, 0, length * .2, wide * 1.15));
        mask_.Fill();
        blur_ = mask_.cover;
        const double soft = l_.R * .015;
        const int radius = std::max(1, static_cast<int>((std::sqrt(4 * soft * soft + 1) - 1) / 2 + .5));
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int y = 0; y < mask_.h; ++y) Smear(blur_.data() + static_cast<size_t>(y) * mask_.w, mask_.w, 1, radius);
            for (int x = 0; x < mask_.w; ++x) Smear(blur_.data() + x, mask_.h, mask_.w, radius);
        }
        Paint(px, blur_, 0, static_cast<int>(l_.R * .012 + .5), {2, 4, 18}, .75);
        Paint(px, mask_.cover, 0, 0, kWhite, 1);
    }
    void Smear(float* at, int n, int step, int radius)   // the mean of the 2 * radius + 1 around each
    {
        line_.resize(n);
        for (int i = 0; i < n; ++i) line_[i] = at[static_cast<size_t>(i) * step];
        const float part = 1.f / static_cast<float>(2 * radius + 1);
        float sum = 0;
        for (int i = 0; i < std::min(radius, n); ++i) sum += line_[i];
        for (int i = 0; i < n; ++i)
        {
            if (i + radius < n) sum += line_[i + radius];
            at[static_cast<size_t>(i) * step] = sum * part;
            if (i - radius >= 0) sum -= line_[i - radius];
        }
    }

public:
    void Render(int w, int h, const Frame& frame, std::vector<uint32_t>& px)
    {
        if (w < 1 || h < 1) { px.clear(); return; }
        if (w != w_ || h != h_) Make(w, h);
        px = base_;
        const double R = l_.R, t = frame.t;
        Trails(px, frame);
        for (int kind = 0; kind < 2; ++kind)   // fine engraved rays, turning slowly
        {
            Whole();
            for (int i = 0; i < 72; ++i)
                if ((i % 6 == 0) == (kind == 0)) Spoke(i * kTau / 72 + t * .02, R * .30, R * (kind ? .44 : .52), R * .0026);
            Paint(px, kDim, kind ? .10 : .24);
        }
        const bool known = frame.progress >= 0;
        const double head = known ? std::min(frame.progress, 1.0) * kTau : t * 1.2;
        Light(px, known ? 0 : head - 1.2, known ? head : 1.2);
        const double x = l_.cx + std::sin(head) * R * .978, y = l_.cy - std::cos(head) * R * .978;
        Glow(px, x, y, R * .16, kCyan, .55);
        FourPoints(px, x, y, R * .052);
        Hand(px, -.98 + t * .05, R * .50, R * .024, R * .335, R * .030);
        Hand(px, known ? head : t * .5, R * .775, R * .019, R * .56, R * .024);
        Glow(px, l_.cx, l_.cy, R * .13, kCyan, .40);
        FourPoints(px, l_.cx, l_.cy, R * (.085 + .006 * std::sin(t * 2)));
    }
};
}
