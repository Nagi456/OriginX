#pragma once
// Hitbox occlusion (2026-12-01, user report: hitboxes were sometimes seen through walls). Which of the 8 segments of
// each of a box's 12 edges may be drawn. A segment counts only when both of its ends can be reached by a block-ray
// from the eye, so no segment pokes past a wall's edge. The game draws an actor (and the camera) between its last two
// tick positions, so when the box or the eye moved, the rays from a tick ago must be clear as well. Errs on the side
// of hiding. `clear(from, to)` is the block-ray (BlockSource::clip in the DLL). Tested by tests/hitbox_occlusion.cpp.
#include "TabListChannel.h"
#include <cmath>
#include <cstdint>

namespace MyClientHitbox {

// moved / eyeMoved: where the box / the eye was a tick ago, relative to now.
template <class Clear>
void EdgeMasks(const MyClientTabList::Box& box, const float eye[3], const float moved[3], const float eyeMoved[3],
               Clear&& clear, uint8_t out[12])
{
    constexpr int N = static_cast<int>(MyClientTabList::BoxSegments);
    const bool past = moved[0] != 0 || moved[1] != 0 || moved[2] != 0 || eyeMoved[0] != 0 || eyeMoved[1] != 0 || eyeMoved[2] != 0;
    const float eyeBefore[3] = {eye[0] + eyeMoved[0], eye[1] + eyeMoved[1], eye[2] + eyeMoved[2]};
    // A point, moved a little towards the eye so a box touching a wall is not hidden by that wall.
    const auto reach = [&](const float from[3], const float p[3]) {
        float q[3] = {p[0], p[1], p[2]};
        const float d[3] = {from[0] - p[0], from[1] - p[1], from[2] - p[2]};
        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len < 0.1f) return true;
        const float k = 0.06f / len;
        for (int i = 0; i < 3; i++) q[i] += d[i] * k;
        return static_cast<bool>(clear(from, q));
    };
    for (int e = 0; e < 12; e++) {
        float a[3], b[3];
        MyClientTabList::Corner(box, MyClientTabList::kEdges[e][0], a);
        MyClientTabList::Corner(box, MyClientTabList::kEdges[e][1], b);
        bool seen[N + 1];
        for (int i = 0; i <= N; i++) {
            const float t = static_cast<float>(i) / N;
            const float p[3] = {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
            seen[i] = reach(eye, p);
            if (seen[i] && past) {
                const float before[3] = {p[0] + moved[0], p[1] + moved[1], p[2] + moved[2]};
                seen[i] = reach(eyeBefore, before);
            }
        }
        uint8_t mask = 0;
        for (int s = 0; s < N; s++) if (seen[s] && seen[s + 1]) mask |= static_cast<uint8_t>(1u << s);
        out[e] = mask;
    }
    // Only scattered bits clear: rays slipping through block seams, not a box you can see (2026-12-01 test144 photo:
    // white fragments on a wall). A box that shows less than a fifth of its edges is hidden whole.
    int shown = 0;
    for (int e = 0; e < 12; e++) for (int s = 0; s < N; s++) shown += (out[e] >> s) & 1;
    if (shown * 5 < 12 * N) for (int e = 0; e < 12; e++) out[e] = 0;
}

} // namespace MyClientHitbox
