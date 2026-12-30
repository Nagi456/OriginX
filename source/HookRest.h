#pragma once
// test366: a hook of a function the game calls hundreds of times a frame (the schematic's, Schematic.cpp) is taken out while its
// feature has not been used for a minute, and put back when it is. Putting one in or out stops the game's threads for a moment,
// so not at every show and hide. Pure rules: tests/hook_rest.cpp.
#include <cstdint>

namespace MyClientHook {

class HookRest {
public:
    enum class Do { Nothing, Enable, Disable };
    static constexpr uint64_t kRestAfterMs = 60000;

    void Installed() { in_ = made_ = true; }   // its own code put it in, when the feature was first used
    Do Next(bool needed, uint64_t nowMs) {
        if (needed) {
            idle_ = false;
            if (!made_ || in_) return Do::Nothing;
            in_ = true;
            return Do::Enable;
        }
        if (!idle_) { idle_ = true; since_ = nowMs; }
        if (!in_ || nowMs - since_ < kRestAfterMs) return Do::Nothing;
        in_ = false;
        return Do::Disable;
    }

private:
    bool made_ = false, in_ = false, idle_ = false;
    uint64_t since_ = 0;
};

}  // namespace MyClientHook
