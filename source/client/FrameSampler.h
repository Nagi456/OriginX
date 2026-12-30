#pragma once
// test366 (temporary, see FrameParts.h): looks for three seconds at what the game's own thread does in a frame, and logs it.
#include "../FrameParts.h"

#include <cstdint>
#include <string>

namespace MyClientFrameParts {
// On the calling thread, for three seconds. `frameFunction` is the address of the game's renderCurrentFrame.
void Look(Take kind, double frameMs, uint32_t threadId, const void* frameFunction, void (*log)(const std::string&));
}
