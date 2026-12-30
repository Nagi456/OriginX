#pragma once
// The recorded player's movement, evened out. The game writes a pose every 50 ms; the recording's times come from a clock with
// steps of 15.6 ms, so they read 47, 47, 63... Sent on as they are, some game ticks get two poses and some none, and the player
// stutters (author, 2026-12-30). The poses are put back on an even beat and shown a moment later, with the ones in between.
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>

class ReplayPoseTrack {
public:
    using Values = std::array<float, 6>;   // x, y, z, pitch, yaw, head yaw
    static constexpr double kBeat = 50, kBehind = 70;   // ms; behind: one beat and the clock's step

    void Clear() { poses_.clear(); }
    bool Empty() const { return poses_.empty(); }
    void Add(double at, const Values& pose) {
        double even = at;
        if (!poses_.empty()) {
            const double due = poses_.back().at + kBeat;
            if (std::fabs(at - due) < 40) even = due + (at - due) * 0.1;   // follow the clock slowly
            else if (at - poses_.back().at > kBeat) poses_.push_back({at - kBeat, poses_.back().pose});   // it stood still until now
            if (even <= poses_.back().at) even = poses_.back().at + 1;
        }
        poses_.push_back({even, pose});
        while (poses_.size() > 64) poses_.pop_front();
    }
    // The pose to show at this moment of the recording.
    bool At(double now, Values& out) {
        if (poses_.empty()) return false;
        const double at = now - kBehind;
        while (poses_.size() > 1 && poses_[1].at <= at) poses_.pop_front();
        const Timed& a = poses_[0];
        if (poses_.size() == 1 || at <= a.at) { out = a.pose; return true; }
        const Timed& b = poses_[1];
        const float t = static_cast<float>((at - a.at) / (b.at - a.at));
        for (size_t i = 0; i < out.size(); ++i) {
            float d = b.pose[i] - a.pose[i];
            if (i >= 4) { d = std::fmod(d, 360.f); if (d > 180) d -= 360; if (d < -180) d += 360; }
            out[i] = a.pose[i] + d * t;
            if (i >= 4) out[i] = out[i] > 180 ? out[i] - 360 : out[i] < -180 ? out[i] + 360 : out[i];
        }
        return true;
    }

private:
    struct Timed { double at; Values pose; };
    std::deque<Timed> poses_;
};
