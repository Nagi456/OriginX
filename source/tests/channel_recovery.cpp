#include "TabListChannel.h"
#include "SkinChannel.h"
#include "ChatChannel.h"
#include "ReplayCameraChannel.h"
#include "ReplayVideoChannel.h"
#include "GameDataMirror.h"
#include <cassert>
#include <limits>

int main() {
    MyClientTabList::Shared published{}, input{};
    input.hive = 1; input.count = 1; input.total = 2;
    MyClientTabList::CopySnapshot(published, input, 123);
    assert(published.hive == 1 && published.at == 123 && published.total == 2);
    input.hive = 0;
    MyClientTabList::CopySnapshot(published, input, 124);
    assert(published.hive == 0);

    MyClientSkin::Shared skin{};
    skin.magic = MyClientSkin::Magic; skin.version = MyClientSkin::Version;
    skin.size = sizeof skin; skin.pid = 4; skin.width = 64; skin.height = 64;
    assert(MyClientSkin::ReadablePicture(skin, 4));
    skin.width = MyClientSkin::MaxSide + 1;
    assert(!MyClientSkin::ReadablePicture(skin, 4));
    skin.width = 1; skin.height = UINT32_MAX;
    assert(!MyClientSkin::ReadablePicture(skin, 4));
    char name[64]{};
    MyClientSkin::CopyRequestName(name, std::string(62, 'x') + "\xE3\x81\x82");
    assert(std::strlen(name) == 62);

    MyClientChat::CompletionRetry ack;
    unsigned dispatched = 0, attempts = 0;
    auto take = [](std::string& line, uint32_t& serial) { line = "hello"; serial = 7; return true; };
    auto dispatch = [&](const std::string&) { ++dispatched; return MyClientChat::Result::Sent; };
    auto finish = [&](uint32_t serial, MyClientChat::Result result) {
        assert(serial == 7 && result == MyClientChat::Result::Sent);
        return ++attempts == 3;
    };
    ack.Tick(take, dispatch, finish);
    ack.Tick(take, dispatch, finish);
    ack.Tick(take, dispatch, finish);
    assert(dispatched == 1 && attempts == 3);

    MyClientReplayCameraChannel::Shared camera{};
    camera.at = 100; camera.active = 1; camera.count = 4;
    MyClientReplayCameraChannel::Invalidate(camera);
    assert(!camera.active && !camera.at && !camera.count);
    MyClientReplayVideo::Shared video{};
    MyClientReplayVideo::Reset(video, 4); video.hudAt = 100; video.exportId = 3;
    MyClientReplayVideo::Invalidate(video);
    assert(!video.hudAt && !video.exportId && video.requestFrame == MyClientReplayVideo::NoFrame);

    using MyClientGameData::ValidStamp;
    assert(ValidStamp("v6|C:\\Game|123|456"));
    assert(ValidStamp("v6|C:\\Game|123|456|early"));
    assert(ValidStamp("v6|C:\\Game|123|456|partial"));
    for (const auto* bad : {"", "v5|C:\\Game|123|456", "v6|C:\\Game|123|", "v6|C:\\Game|123|456|ear", "v6|C:\\Game|x|456", "v6||123|456"})
        assert(!ValidStamp(bad));
}
