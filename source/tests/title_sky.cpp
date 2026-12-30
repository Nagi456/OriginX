// The title screen's background after the game threw its pictures away (client/game/TitleSky.h).
#include "../client/game/TitleSky.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace MyClientGame::TitleSky;

// As the game keeps them: a texture's data begins with its resource (after a vtable up to 26.51), whose byte 0x12 says "made".
struct Resource { uint8_t bytes[32]{}; explicit Resource(bool made) { bytes[0x12] = made ? 0x81 : 0x80; } };
struct Data { void* first = nullptr; void* second = nullptr; uint8_t rest[128]{}; };

int main()
{
    for (unsigned build = 0; build < 5; ++build) {
        const Shape s = ShapeOf(build);
        std::vector<std::byte> memory(0x440);
        auto* sky = memory.data();
        auto& images = *reinterpret_cast<std::array<Held, 6>*>(new (sky + s.images) std::array<Held, 6>{});
        auto& joined = *new (sky + s.joined) std::shared_ptr<void>();
        auto& overlay = *new (sky + s.overlay) Held{};
        Resource made(true), empty(false);
        const auto put = [&](Held& h, Resource* r) {
            auto d = std::make_shared<Data>();
            (s.resource ? d->second : d->first) = r;
            h = {d, std::make_shared<int>(1)};
            return d;
        };
        assert(LetGo(sky, s) == 0);   // no title screen: nothing is held

        std::array<std::shared_ptr<Data>, 7> data;
        const auto fill = [&] { for (int i = 0; i < 6; ++i) data[i] = put(images[i], &made); data[6] = put(overlay, &made); joined = std::make_shared<int>(5); };
        fill();
        assert(LetGo(sky, s) == 0 && images[3].data && overlay.data && joined);   // everything is there: nothing changes

        // The game empties the data in place while the background still holds it: one picture is enough, they are shown together.
        (s.resource ? data[2]->second : data[2]->first) = nullptr;
        std::weak_ptr<void> old = joined;
        assert(LetGo(sky, s) == 1);
        for (const auto& i : images) assert(!i.data && !i.name);
        assert(!joined && old.expired() && overlay.data);          // the joined picture is of the old ones; the overlay is fine
        assert(data[0].use_count() == 1 && data[2].use_count() == 1);   // given back, not leaked
        assert(LetGo(sky, s) == 0);

        // The overlay alone: a clear picture that would cover the whole screen in pink.
        fill();
        (s.resource ? data[6]->second : data[6]->first) = &empty;   // there, but not made
        assert(LetGo(sky, s) == 1 && !overlay.data && !overlay.name && images[0].data && joined);

        // Made, but of the game's magenta stand-in, because its file could not be read. A picture on its way says "missing" too.
        fill();
        const auto say = [&](int i, uint8_t missing, uint8_t state) {
            auto* bytes = reinterpret_cast<uint8_t*>(data[i].get()) + s.resource;
            bytes[0x50] = missing; bytes[0x51] = state;
        };
        for (int i = 0; i < 7; ++i) say(i, 1, 2);
        assert(StandIns(sky, s) == 0);
        say(1, 0, 0); say(6, 0, 2);
        assert(StandIns(sky, s) == (1u << 1 | 1u << 6));
        say(1, 0, 1); say(6, 0, 4);
        assert(StandIns(sky, s) == 0);
        say(1, 0, 0); (s.resource ? data[1]->second : data[1]->first) = nullptr;
        assert(StandIns(sky, s) == 0);

        // All of them, as when the packs are read again.
        fill();
        for (auto& d : data) (s.resource ? d->second : d->first) = nullptr;
        assert(LetGo(sky, s) == 7 && !images[0].data && !overlay.data && !joined);
        joined.~shared_ptr();
        overlay.~Held();
        images.~array();
    }
    std::puts("title_sky ok");
}
