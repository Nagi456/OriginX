#include "FeatureData.h"
#include "../JavaChatChannel.h"
#include <cstddef>
#include <cassert>
#include <iostream>
#include <limits>
using namespace MyClientFeatures;
int main() {
    static_assert(Version == 26 && sizeof(Shared) == 2704 && offsetof(Shared, lookMore) == 1936 && offsetof(LookMore, mining) == 320 && offsetof(LookMore, item) == 336 && offsetof(Shared, hitboxEye) == 1920 && offsetof(Shared, motionBlur) == 1672 &&
                  offsetof(Shared, tools) == 1680 && offsetof(Shared, effects) == 1712);
    // Game Language (version 19): HUD -> DLL request by number, DLL -> HUD current code and flags.
    static_assert(offsetof(Shared,langRequest)==1616 && offsetof(Shared,langRequestSeq)==1632 && offsetof(Shared,langCurrent)==1636);
    static_assert(offsetof(Shared,langDoneSeq)==1652 && offsetof(Shared,langFlags)==1656 && offsetof(Shared,langAppliedSeq)==1660);
    static_assert(offsetof(Shared,langWatch)==1664 && offsetof(Shared,langSpare)==1668);
    static_assert(LangSwitchable == 1u && LangFailed == 2u);
    static_assert(offsetof(Shared,combo)==1592 && offsetof(Shared,comboAt)==1600);
    Shared comboTest{}; comboTest.combo=3; comboTest.comboFlags=1; comboTest.comboAt=123;
    Shared comboCopy=comboTest;
    assert(comboCopy.combo==3 && comboCopy.comboFlags==1 && comboCopy.comboAt==123);
    // Block Animation: on / off and the amount in one field; the amount is kept in 0..2.
    static_assert(offsetof(Shared,blockAnimation)==1608 && offsetof(Shared,blockAnimationFlags)==1612);
    assert(EncodeBlockAnimation(false, 1) == 0 && !BlockAnimationWanted(EncodeBlockAnimation(false, 2)));
    for (int amount = 0; amount <= 2; amount++) {
        const uint32_t field = EncodeBlockAnimation(true, amount);
        assert(BlockAnimationWanted(field) && BlockAnimationAmountOf(field) == amount);
    }
    assert(BlockAnimationAmountOf(EncodeBlockAnimation(true, 7)) == 2 && BlockAnimationAmountOf(EncodeBlockAnimation(true, -3)) == 0);
    assert(BlockAnimationAmountOf(BlockAnimationOn | 0x55u) == 2);
    assert(BlockAnimationBursts(0) == 1);
    assert(BlockAnimationBursts(1) == 3);
    assert(BlockAnimationBursts(2) == 6);
    {
        const int expected[6][3] = {{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
        for (int face = 0; face < 6; face++) {
            int x = 10, y = 64, z = -5;
            FaceNeighbour(face, x, y, z);
            assert(x == 10 + expected[face][0] && y == 64 + expected[face][1] && z == -5 + expected[face][2]);
        }
        int x = 1, y = 2, z = 3;
        FaceNeighbour(6, x, y, z);
        assert(x == 1 && y == 2 && z == 3);   // an unknown face changes nothing
    }

    assert(MyClientFeatures::JavaChatJsonSupportOf(MyClientFeatures::FlagJavaChatChecked | MyClientFeatures::FlagJavaChatAvailable, true) == 0); // native-only old DLL
    assert(MyClientFeatures::JavaChatJsonSupportOf(MyClientFeatures::FlagJavaChatChecked | MyClientFeatures::FlagJavaChatAvailable | MyClientFeatures::FlagJavaChatJson, true) == 1);
    assert(MyClientFeatures::JavaChatJsonSupportOf(MyClientFeatures::FlagJavaChatChecked | MyClientFeatures::FlagJavaChatJson, true) == 0);
    assert(MyClientFeatures::JavaChatJsonSupportOf(0, true) == -1);
    assert(MyClientFeatures::JavaChatJsonSupportOf(MyClientFeatures::FlagJavaChatChecked | MyClientFeatures::FlagJavaChatAvailable | MyClientFeatures::FlagJavaChatJson, false) == -1);

    assert(MyClientFeatures::JavaChatAvailabilityOf(0, true) == -1); // old DLL / not checked
    assert(MyClientFeatures::JavaChatAvailabilityOf(MyClientFeatures::FlagJavaChatChecked, true) == 0);
    assert(MyClientFeatures::JavaChatAvailabilityOf(MyClientFeatures::FlagJavaChatAvailable, true) == -1);
    assert(MyClientFeatures::JavaChatAvailabilityOf(MyClientFeatures::FlagJavaChatChecked | MyClientFeatures::FlagJavaChatAvailable, true) == 1);
    assert(MyClientFeatures::JavaChatAvailabilityOf(MyClientFeatures::FlagJavaChatChecked | MyClientFeatures::FlagJavaChatAvailable, false) == -1);

    {
        using namespace MyClientJavaChat;
        assert(MyClientJavaChat::Fresh(1000, 1499) && !MyClientJavaChat::Fresh(1000, 1500) && !MyClientJavaChat::Fresh(1000, 999));
        const std::string unicode = std::string(MaxBytes - 2, 'a') + "\xe3\x81\x82";
        assert(BoundedUtf8(unicode).size() == MaxBytes - 2);
#ifdef _WIN32
        Channel producer, consumer;
        const DWORD pid = GetCurrentProcessId();
        assert(producer.Open(pid, true) && consumer.Open(pid, false));
        Snapshot data{};
        assert(consumer.ReadAndRequest(pid, true, data) && producer.Wanted(pid));
        assert(data.ready == 0); // No acknowledgment: the HUD must keep the native chat.
        data.at = GetTickCount64(); data.ready = 1; data.count = 1;
        std::memcpy(data.lines[0], "hello", 6);
        producer.Publish(pid, data);
        Snapshot answer{};
        assert(consumer.ReadAndRequest(pid, false, answer));
        assert(answer.ready == 1 && answer.count == 1 && std::strcmp(answer.lines[0], "hello") == 0);
        assert(!producer.Wanted(pid)); // OFF or expired lease must restore native controls.
#endif
    }
    {   // Health Warning: health rides in clockReserved; 0 (older DLLs) is "unknown", 0 health is known
        int points = -1;
        assert(!MyClientFeatures::DecodeHealth(0, points));
        assert(MyClientFeatures::DecodeHealth(MyClientFeatures::EncodeHealth(0), points) && points == 0);
        assert(MyClientFeatures::DecodeHealth(MyClientFeatures::EncodeHealth(7), points) && points == 7);
        assert(MyClientFeatures::DecodeHealth(MyClientFeatures::EncodeHealth(-3), points) && points == 0);
    }
    Command request{1000, 1, 'C', 0, 0};
    assert(WantsZoom(request, 1100, true, true, true));
    assert(!WantsZoom(request, 1251, true, true, true));
    assert(!WantsZoom(request, 999, true, true, true));
    assert(!WantsZoom(request, 1100, false, true, true));
    assert(!WantsZoom(request, 1100, true, false, true));
    assert(!WantsZoom(request, 1100, true, true, false));
    request.zoom = 0; assert(!WantsZoom(request, 1100, true, true, true));
    request.zoom = 2; assert(!WantsZoom(request, 1100, true, true, true));
    request.zoom = 1;
    for (uint32_t key : {0u, 255u, 0xffffffffu, 27u, unsigned('G')}) {
        request.key = key; assert(!WantsZoom(request, 1100, true, true, true));
    }
    assert(ZoomFov(90, false) == 90);
    assert(std::abs(ZoomFov(90, true) - 36.8699f) < .001f);
    assert(ZoomFov(70, true) < 70);
    assert(ZoomFactor(0) == 3.f && ZoomFactor(500) == 5.f && ZoomFactor(99999) == 3.f);
    // Entity render distance lives in bits 23..28 and leaves the zoom/hitbox/nick/replay bits alone.
    assert(EncodeEntityDistance(0, true) == 0 && EntityDistanceBlocks(0) == 0 && !EntityDistancePlayers(0));
    assert(EntityDistanceBlocks(EncodeEntityDistance(64, false)) == 64 && !EntityDistancePlayers(EncodeEntityDistance(64, false)));
    assert(EntityDistanceBlocks(EncodeEntityDistance(128, true)) == 128 && EntityDistancePlayers(EncodeEntityDistance(128, true)));
    assert(EntityDistanceBlocks(EncodeEntityDistance(500, false)) == 128 && EntityDistanceBlocks(EncodeEntityDistance(13, false)) == 8);
    assert((EncodeEntityDistance(128, true) & 0x7FFFFFu) == 0 && EntityDistanceBlocks(0x7FFFFFu) == 0);
    assert(ZoomFactor((EncodeEntityDistance(64, true) | 500u) & 0xFFFFu) == 5.f);
    // Render Distance rides in the upper bytes of the Auto RQ field; the low byte stays the mode.
    assert(AutoRqModeOf(EncodeAutoRqField(6, 12, 3)) == 6 && RenderChunksOf(EncodeAutoRqField(6, 12, 3)) == 12);
    assert(RenderCounterOf(EncodeAutoRqField(6, 12, 3)) == 3 && RenderCounterOf(EncodeAutoRqField(0, 12, 256)) == 0);
    assert(RenderChunksOf(EncodeAutoRqField(1, 0, 9)) == 0 && RenderChunksOf(EncodeAutoRqField(1, 2, 9)) == 4);
    assert(RenderChunksOf(EncodeAutoRqField(1, 200, 9)) == 48 && EncodeAutoRqField(3, 0, 0) == 3u);
    assert(RenderDistanceOption(12) == "gfx_viewdistance:192");
    // FPS limit bits 22..24 do not touch the Optimization extras (bits 10..21).
    assert(FpsLimitCodeOf(EncodeFpsLimit(6) | EncodeOptimizeExtras({8, 128, true, true, true})) == 6);
    assert((EncodeFpsLimit(6) & EncodeOptimizeExtras({8, 128, true, true, true})) == 0);
    assert(FpsLimitOf(6, 144) == 144 && FpsLimitOf(3, 0) == 144 && FpsLimitOf(0, 144) == 0 && FpsLimitOf(1, 0) == 60);
    assert(ZoomFov(90, true, 6.f) < ZoomFov(90, true, 3.f));
    assert(ZoomFov(0, true) == 0 && ZoomFov(200, true) == 200);
    assert(std::isnan(ZoomFov(std::numeric_limits<float>::quiet_NaN(), true)));
    Command bright{1000, 0, 'C', 1, 0};
    assert(WantsFullbright(bright, 1100));
    assert(!WantsFullbright(bright, 1251) && !WantsFullbright(bright, 999));  // lease expiry / future stamp
    bright.fullbright = 0; assert(!WantsFullbright(bright, 1100));
    bright.fullbright = 2; assert(!WantsFullbright(bright, 1100));
    assert(FullbrightScale(0.f, false) == 0.f && FullbrightScale(0.f, true) == 1.f);
    assert(FullbrightScale(0.4f, true) == 1.f && FullbrightScale(1.5f, true) == 1.5f);  // never lowers
    assert(FullbrightScale(0.4f, false) == 0.4f);
    assert(FullbrightScale(std::numeric_limits<float>::quiet_NaN(), true) == 1.f);
    Command tag{1000, 0, 0, 0, 1};
    assert(WantsNametag(tag, 1100) && !WantsNametag(tag, 1251) && !WantsNametag(tag, 999));  // lease expiry / future stamp
    tag.nametag = 0; assert(!WantsNametag(tag, 1100));
    tag.nametag = 2; assert(!WantsNametag(tag, 1100));
    assert(sizeof(Command) == 48 && offsetof(Command, autoRq) == 40 && offsetof(Command, nametag) == 20 && offsetof(Command, outline) == 24 &&
           offsetof(Command, outlineRgb) == 28 && offsetof(Command, texReload) == 32 && offsetof(Command, texturesOn) == 36);
    {   // texture reload requests: edge-triggered, primed by the first live command, ignore stale / switched-off commands
        Command c{5000, 0, 0, 0, 0, 0, 0, 7, 1};
        uint32_t seen = 0; bool primed = false;
        assert(!TextureReloadRequested(c, 5100, seen, primed) && primed && seen == 7);   // first sight: no reload
        assert(!TextureReloadRequested(c, 5100, seen, primed));                           // unchanged
        c.texReload = 8;
        assert(TextureReloadRequested(c, 5100, seen, primed) && seen == 8);               // one change = one request
        assert(!TextureReloadRequested(c, 5100, seen, primed));                           // not repeated
        c.texReload = 9; assert(!TextureReloadRequested(c, 5400, seen, primed) && seen == 8);   // stale lease: ignored, not consumed
        assert(TextureReloadRequested(c, 5100, seen, primed) && seen == 9);
        c.texReload = 10; c.texturesOn = 0; assert(!TextureReloadRequested(c, 5100, seen, primed));   // feature off: ignored
        c.texturesOn = 1; assert(TextureReloadRequested(c, 5100, seen, primed));
        {   // bit 1 = the experimental in-world apply: still one request per counter change, and only with bit 0
            Command live = c; uint32_t liveSeen = 0; bool livePrimed = false;
            live.texturesOn = 3; live.texReload = 20;
            assert(!TextureReloadRequested(live, 5100, liveSeen, livePrimed));   // first sight only records
            live.texReload = 21; assert(TextureReloadRequested(live, 5100, liveSeen, livePrimed));
            assert(WantsLiveTextures(live, 5100) && !WantsLiveTextures(c, 5100));
            live.texturesOn = 2; live.texReload = 22; assert(!TextureReloadRequested(live, 5100, liveSeen, livePrimed) && !WantsLiveTextures(live, 5100));
            live.texturesOn = 7; assert(!TextureReloadRequested(live, 5100, liveSeen, livePrimed));   // unknown bits: ignored
            live.texturesOn = 3; assert(!WantsLiveTextures(live, live.at + CommandLeaseMs + 5000));  // lease
        }
        c.texReload = 0; assert(TextureReloadRequested(c, 5100, seen, primed));           // HUD restarted its counter: still a change
    }
    Command outline{2000, 0, 0, 0, 0, 1, 0x50B4FF};
    assert(WantsOutline(outline, 2100) && !WantsOutline(outline, 2251) && !WantsOutline(outline, 1999));
    outline.outline = 0; assert(!WantsOutline(outline, 2100));
    assert(FlagOutline == 4 && FlagOutlineColored == 8);
    uint32_t outlineBits = WithFlag(WithFlag(0u, FlagOutline, true), FlagOutlineColored, true);
    assert(outlineBits == 12 && HasFlag(outlineBits, FlagOutline) && !HasFlag(outlineBits, FlagFullbright));
    uint32_t bits = 0;
    bits = WithFlag(bits, FlagNametag, true);
    assert(HasFlag(bits, FlagNametag) && !HasFlag(bits, FlagFullbright));
    bits = WithFlag(bits, FlagFullbright, true);
    assert(bits == 3 && HasFlag(bits, FlagFullbright) && HasFlag(bits, FlagNametag));
    bits = WithFlag(bits, FlagNametag, false);
    assert(bits == FlagFullbright);                       // an older DLL only ever sets bit 0
    assert(HasFlag(1u, FlagFullbright) && !HasFlag(1u, FlagNametag));
    assert(MakeArmor(false, 0, 0).state == Empty);
    assert(MakeArmor(true, 0, 0).state == NoDurability);
    auto armor = MakeArmor(true, 363, 120);
    assert(armor.state == Durable && armor.remaining == 243 && ValidArmor(armor));
    assert(MakeArmor(true, 363, 363).remaining == 0);
    assert(MakeArmor(true, 363, 364).state == Unknown);
    assert(MakeArmor(true, 363, -1).state == Unknown);
    assert(!ValidArmor({Durable, 500, 100}) && !ValidArmor({Empty, 1, 0}));
    assert(!Fresh(0, 100) && !Fresh(101, 100) && !Fresh(100, 2101) && Fresh(100, 2100));
    FrameRate fps; float value = 0; uint64_t at = 0;
    assert(!fps.Read(1000, value, at));
    for (uint64_t i = 0; i <= 60; ++i) fps.Frame(1000 + i * 1000 / 60);
    assert(fps.Read(2000, value, at) && std::abs(value - 60) < .01 && at == 2000);
    assert(!fps.Read(4001, value, at));
    fps.Frame(5000); assert(!fps.Read(5000, value, at));
    for (uint64_t i = 1; i <= 30; ++i) fps.Frame(5000 + i * 1000 / 30);
    assert(fps.Read(6000, value, at) && std::abs(value - 30) < .01);
    fps.Frame(100); assert(!fps.Read(100, value, at));
    fps.Reset(); assert(!fps.Read(100, value, at));
    Shared shared{}; shared.magic=Magic; shared.version=Version; shared.size=sizeof shared; shared.pid=123;
    assert(Valid(shared, 123) && !Valid(shared, 124));
    shared.version++; assert(!Valid(shared, 123));
    // Another DLL's channel: same magic, another version or size (the game started before an update).
    assert(!OtherVersion(Magic, Version, sizeof(Shared)));
    assert(OtherVersion(Magic, Version - 1, 1616) && OtherVersion(Magic, Version + 1, sizeof(Shared)));
    assert(OtherVersion(Magic, Version, sizeof(Shared) - 8));
    assert(!OtherVersion(0, 0, 0) && !OtherVersion(Magic + 1, Version - 1, 1616));   // not ours, or nothing yet
    // HUD menu flag: its own bit of the autoRq field, untouched by Auto RQ / Render Distance / Left Hand.
    const uint32_t field = EncodeAutoRqField(10, 48, 255) | LeftHandBit;
    assert(!HudMenuOf(field) && HudMenuOf(field | HudMenuBit) && LeftHandOf(field | HudMenuBit));
    assert(!ShulkerHoverOf(field | HudMenuBit) && ShulkerHoverOf(field | ShulkerHoverBit) && !HudMenuOf(field | ShulkerHoverBit) && AutoRqModeOf(field | ShulkerHoverBit) == 10 && RenderCounterOf(field | ShulkerHoverBit) == 255);
    assert(AutoRqModeOf(field | HudMenuBit) == 10 && RenderChunksOf(field | HudMenuBit) == 48 && RenderCounterOf(field | HudMenuBit) == 255);
    // Optimization extras: kinds of actor, name tags and the players' own distance, each in its own bits.
    const uint32_t opt = EncodeOptimize(true, false, true, true, 64);
    assert((opt & CullMobsBit) && !(opt & CullItemsBit) && (opt & CullMiscBit) && (opt & HideNameTagsBit) && PlayerDistanceBlocks(opt) == 64);
    assert(PlayerDistanceBlocks(EncodeOptimize(false, false, false, false, 0)) == 0 && EncodeOptimize(false, false, false, false, 0) == 0);
    assert(PlayerDistanceBlocks(EncodeOptimize(false, false, false, false, 1000)) == EntityDistanceMax);
    // FPS cap: its own bit, never touching the player distance (bits 4..8 at their largest).
    assert(!(opt & UncapFpsBit) && (EncodeOptimize(false, false, false, false, 0, true) == UncapFpsBit));
    assert(PlayerDistanceBlocks(EncodeOptimize(false, false, false, false, 1000, true)) == EntityDistanceMax && (EncodeOptimize(false, false, false, false, 1000, true) & UncapFpsBit));
    // Optimization extras: their own bits above the FPS cap, never touching the older ones.
    {
        OptimizeExtras e; e.verticalRows = 3; e.blockEntityBlocks = 40; e.noSky = true; e.cullBehind = true; e.noClouds = true;
        const uint32_t bits = EncodeOptimizeExtras(e);
        const uint32_t older = EncodeOptimize(true, true, true, true, 1000, true);
        assert((bits & older) == 0);
        const OptimizeExtras back = DecodeOptimizeExtras(bits | older);
        assert(back.verticalRows == 3 && back.blockEntityBlocks == 40 && back.noSky && back.cullBehind && back.noClouds);
        assert(!DecodeOptimizeExtras(older).noClouds && !DecodeOptimizeExtras(0).noClouds);
        assert(EncodeOptimizeExtras(OptimizeExtras{0, 0, false, false, true}) == NoCloudsBit);
        // WallBitsIndependent: the wall culling switches (bits 25, 26) touch nothing else; older values decode both off.
        {
            OptimizeExtras w; w.cullWalls = true; w.cullWallPlayers = true;
            const OptimizeExtras wb = DecodeOptimizeExtras(EncodeOptimizeExtras(w));
            assert(wb.cullWalls && wb.cullWallPlayers && !wb.noClouds && !wb.cullBehind);
            assert(EncodeOptimizeExtras(OptimizeExtras{0, 0, false, false, false, true, false}) == CullWallsBit);
            assert(EncodeOptimizeExtras(OptimizeExtras{0, 0, false, false, false, false, true}) == CullWallPlayersBit);
            assert(((CullWallsBit | CullWallPlayersBit) & (FpsLimitMask | bits | older)) == 0);
            OptimizeExtras fast; fast.fastScreens = true;   // Fast Inventory (test334)
            assert(EncodeOptimizeExtras(fast) == FastScreensBit && DecodeOptimizeExtras(FastScreensBit).fastScreens && !DecodeOptimizeExtras(~FastScreensBit).fastScreens);
            assert((FastScreensBit & (CullWallsBit | CullWallPlayersBit | FpsLimitMask | bits | older)) == 0);
            assert(!DecodeOptimizeExtras(0).cullWalls && !DecodeOptimizeExtras(0).cullWallPlayers);
            assert(!DecodeOptimizeExtras(bits | older | FpsLimitMask).cullWalls);
        }
        assert(PlayerDistanceBlocks(bits | older) == EntityDistanceMax && (DecodeOptimizeExtras(older).verticalRows == 0));
        OptimizeExtras big; big.verticalRows = 99; big.blockEntityBlocks = 9999;
        const OptimizeExtras clamped = DecodeOptimizeExtras(EncodeOptimizeExtras(big));
        assert(clamped.verticalRows == VerticalRowsMax && clamped.blockEntityBlocks == EntityDistanceMax && !clamped.noSky);
        assert(DecodeOptimizeExtras(0).verticalRows == 0 && DecodeOptimizeExtras(0).blockEntityBlocks == 0);
        assert(!OutsideVerticalRows(10, 4, 0) && !OutsideVerticalRows(6, 4, 2) && OutsideVerticalRows(7, 4, 2) && OutsideVerticalRows(1, 4, 2));
        const float cam[3] = {0, 64, 0}, fwd[3] = {0, 0, 1};
        const float ahead[3] = {0, 64, 20}, behind[3] = {0, 64, -20}, close[3] = {0, 64, -3}, side[3] = {20, 64, -1};
        assert(!BehindCamera(cam, fwd, ahead) && BehindCamera(cam, fwd, behind) && !BehindCamera(cam, fwd, close) && !BehindCamera(cam, fwd, side));
    }
    assert((GameScreenKnown & GameMenuOpen) == 0 && (GameMenuOpen & GamePaused) == 0 && (GameScreenKnown & GamePaused) == 0);
    assert(((GameScreenKnown | GameMenuOpen | GamePaused) & (GameWorldKnown | GameInWorld)) == 0 && (GameWorldKnown & GameInWorld) == 0);
    assert(((GameScreenKnown | GameMenuOpen | GamePaused | GameWorldKnown | GameInWorld) & (GameTitleKnown | GameOnTitle)) == 0 && (GameTitleKnown & GameOnTitle) == 0);
    // The game's GUI scale rides in the upper bits of the same word; an older DLL sends none.
    for (const uint32_t bits : {uint32_t(GameScreenKnown), uint32_t(GameMenuOpen), uint32_t(GamePaused), uint32_t(GameWorldKnown), uint32_t(GameInWorld),
                                uint32_t(GameTitleKnown), uint32_t(GameOnTitle), uint32_t(GameChatKnown), uint32_t(GameChatOpen)})
        assert((GuiScaleBits(1000) & bits) == 0 && GuiScale100Of(bits) == 0 && GuiScale100Of(bits | GuiScaleBits(400)) == 400);
    assert(GuiScale100Of(GuiScaleBits(100)) == 100 && GuiScale100Of(GuiScaleBits(1000)) == 1000 && GuiScale100Of(GuiScaleBits(250)) == 250);
    assert(GuiScaleBits(99) == 0 && GuiScaleBits(1001) == 0 && GuiScaleBits(0) == 0 && GuiScaleBits(0xFFFFFFFFu) == 0);
    // Day Timer: night at 13000, morning at 24000 = 0; rounded up to whole seconds, any day number.
    assert(SecondsUntilNight(0) == 650 && SecondsUntilMorning(0) == 1200 && !IsNight(0));
    assert(SecondsUntilNight(12999) == 1 && IsNight(13000) && SecondsUntilMorning(13000) == 550);
    assert(SecondsUntilNight(13000) == 1200 && SecondsUntilMorning(23999) == 1 && SecondsUntilMorning(24000 * 5 + 1) == 1200);
    assert(TimeOfDay(-1) == 23999 && SecondsUntilMorning(-20) == 1);
    std::cout << "PASS: zoom lease/key/focus/menu release, fullbright lease/scale, FOV scaling, armor durability states, render FPS timing and staleness, extension ABI identity.\n";
}
