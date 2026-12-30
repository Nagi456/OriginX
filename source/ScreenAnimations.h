#pragma once
// Fast Inventory (test334): the game's own "Screen Animations" setting is switched off while the module is on, so
// screens open at once and nothing has to be loaded again (the pack this replaces needed the game to read every
// resource pack anew, and on a server the title screen). Load() does not save options.txt, but the game writes the
// whole file whenever anything else is saved, so the player's own value is remembered outside the game (the note) until
// a start of the game shows the file has it again. Pure logic: tests/screen_animations.cpp.
#include <optional>

namespace MyClientScreens {

struct Step { std::optional<bool> set; bool noteChanged = false; };

// Held off only in a world: the game also stops turning the title screen's background while the setting is off
// (GameRenderer adds to mCubemapRotationSeconds only with getScreenAnimations()).
inline bool HeldOff(bool moduleOn, bool inWorld) { return moduleOn && inWorld; }

class Keeper {
    std::optional<bool> note_;   // the player's value (only ever `true`: with it off there is nothing to do)
    bool first_ = true, holding_ = false, restored_ = false;
public:
    Keeper() = default;
    explicit Keeper(std::optional<bool> note) : note_(note) {}
    const std::optional<bool>& Note() const { return note_; }
    bool Idle(bool wanted) const { return !wanted && !holding_ && !note_; }   // nothing to look at
    // Once a frame: `current` = the game's setting now.
    Step Next(bool wanted, bool current)
    {
        Step step;
        if (first_) {
            first_ = false;
            if (note_ && current && !wanted) { note_.reset(); step.noteChanged = true; }   // options.txt is right again
        }
        if (wanted) {
            holding_ = true;
            if (current) {
                if (!note_) { note_ = true; step.noteChanged = true; }
                step.set = false;
            }
        } else if (holding_) {
            holding_ = false;
            restored_ = true;
            if (note_ && !current) step.set = true;
        } else if (note_ && !current) {
            if (!restored_) { restored_ = true; step.set = true; }   // left changed by an earlier session
            else { note_.reset(); step.noteChanged = true; }         // the player's own choice since
        }
        return step;
    }
};

// The same for any on/off setting of the game, held at `forced` while wanted (Auto Jump: on; the hidden paper doll: off).
class SettingHold {
    bool forced_;
    Keeper keeper_;
public:
    explicit SettingHold(bool forced, bool noted = false) : forced_(forced), keeper_(noted ? std::optional<bool>(true) : std::nullopt) {}
    bool Noted() const { return keeper_.Note().has_value(); }   // the player's own value is the other one
    bool Idle(bool wanted) const { return keeper_.Idle(wanted); }
    Step Next(bool wanted, bool current)
    {
        Step step = keeper_.Next(wanted, current != forced_);
        if (step.set) step.set = *step.set ? !forced_ : forced_;
        return step;
    }
};

}  // namespace MyClientScreens
