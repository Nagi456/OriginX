#pragma once
// The module list after a star was pressed (2026-12-30 author request): first only the star lights up where it is, then every
// card slides from where it was to its new place. Everything is known by its module, not by its place on the screen.
// Pure maths, unit-tested on the host (tests/card_motion.cpp).
#include <cmath>
#include <map>
#include <utility>

class CardMotion {
public:
    struct Place { float x = 0, y = 0; bool operator==(const Place& o) const { return x == o.x && y == o.y; } };
    static constexpr double kHoldMs = 90, kMoveMs = 200;
    static constexpr int kLine = -2, kBottom = -3;   // the line under the starred cards, the list's lower edge

    // `from`: where everything is shown now. `pressed`: the module whose star it was.
    void Start(double now, int pressed, std::map<int, Place> from) { start_ = now; pressed_ = pressed; from_ = std::move(from); on_ = true; }
    void Clear() { on_ = false; from_.clear(); }
    bool Moving(double now) const { return on_ && now - start_ < kHoldMs + kMoveMs; }
    bool Known(int key) const { return from_.count(key) != 0; }
    Place At(int key, Place to, double now) const {
        const auto it = from_.find(key);
        if (!Moving(now) || it == from_.end()) return to;
        const float t = static_cast<float>(std::fmax(0.0, now - start_ - kHoldMs) / kMoveMs), e = t * t * (3 - 2 * t);
        return {it->second.x + (to.x - it->second.x) * e, it->second.y + (to.y - it->second.y) * e};
    }
    // How much the pressed star glows: up while it stays, away while its card slides.
    float Star(int key, double now) const {
        if (key != pressed_ || !Moving(now)) return 0;
        const double t = now - start_;
        return static_cast<float>(t < kHoldMs ? std::sin(t / kHoldMs * 1.5707963) : 1 - (t - kHoldMs) / kMoveMs);
    }
    // The card on top of the others while it slides; -1 = none.
    int Lifted(double now) const { return Moving(now) ? pressed_ : -1; }

private:
    double start_ = 0;
    int pressed_ = -1;
    bool on_ = false;
    std::map<int, Place> from_;
};
