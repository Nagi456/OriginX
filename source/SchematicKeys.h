#pragma once
// Schematic: the arrow keys while playing, as on HoloPrint (the author's wish, 2026-12-26). At once: left shows or hides it,
// right makes it less see-through, up and down change the layer. After the other key (F10): left and right choose one of all
// the controls, up and down use it. Only which key does what; SchematicUi.h does it. tests/schematic.cpp.
#include <cstdint>
#include <optional>

namespace MyClientSchematic::Keys {
enum class Control { Layer, Below, Show, Opacity, Rotate, Mirror, MoveX, MoveY, MoveZ, File, Materials, Count };
struct Press {
    Control control;
    int step;   // 1 or -1
};
struct Down {
    bool up = false, down = false, left = false, right = false, more = false;
    bool operator==(const Down& o) const { return up == o.up && down == o.down && left == o.left && right == o.right && more == o.more; }
};
// Held down, these go on.
inline bool Repeats(Control c) { return c == Control::Layer || c == Control::Opacity || c == Control::MoveX || c == Control::MoveY || c == Control::MoveZ; }

class Pad {
    static constexpr std::uint64_t kFirstMs = 400, kThenMs = 80;
    Down was_;
    std::optional<Press> held_;
    std::uint64_t again_ = 0;
public:
    bool more = false;
    Control chosen = Control::Layer;
    // The keys as they are now: what to do, if anything.
    std::optional<Press> Poll(const Down& now, std::uint64_t ms)
    {
        const Down was = was_;
        was_ = now;
        if (now.more && !was.more) { more = !more; held_.reset(); return {}; }
        std::optional<Press> pressed;
        const auto newly = [](bool is, bool before) { return is && !before; };
        if (newly(now.up, was.up)) pressed = Press{more ? chosen : Control::Layer, 1};
        else if (newly(now.down, was.down)) pressed = Press{more ? chosen : Control::Layer, -1};
        else if (newly(now.left, was.left) || newly(now.right, was.right)) {
            const bool right = newly(now.right, was.right);
            if (more) {
                constexpr int n = static_cast<int>(Control::Count);
                chosen = static_cast<Control>((static_cast<int>(chosen) + (right ? 1 : n - 1)) % n);
                held_.reset();
                return {};
            }
            pressed = Press{right ? Control::Opacity : Control::Show, 1};
        }
        if (pressed) {
            held_ = Repeats(pressed->control) ? pressed : std::nullopt;
            again_ = ms + kFirstMs;
            return pressed;
        }
        if (!(now == was) || now == Down{}) held_.reset();
        if (!held_ || ms < again_) return {};
        again_ = ms + kThenMs;
        return held_;
    }
    // The keys are not for us now: one that stays down is not a press later.
    void Quiet(const Down& now) { was_ = now; held_.reset(); }
};

inline int NextOpacity(int percent, int step)
{
    const int next = step > 0 ? percent / 10 * 10 + 10 : (percent + 9) / 10 * 10 - 10;
    return next > 100 ? 10 : next < 10 ? 100 : next;
}
}  // namespace MyClientSchematic::Keys
