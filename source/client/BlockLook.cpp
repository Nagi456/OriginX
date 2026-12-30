// See BlockLook.h.
#include "BlockLook.h"

#include "../BlockLook.h"
#include "../InventoryHud.h"
#include "../ItemCountChannel.h"
#include "GameAccess.h"
#include "GameSymbols.h"
#include "Log.h"
#include "Schematic.h"
#include "game/ActorRead.h"
#include "game/GameModeView.h"
#include "game/HitResultView.h"
#include "game/Inventory.h"
#include "game/LevelRead.h"
#include "game/WorldMap.h"
#include "game/WorldTypes.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace MyClientBlockLook {
namespace {
namespace Map = MyClientGame::WorldMap;
namespace World = MyClientGame::World;
namespace Hit = MyClientGame::HitResultView;
namespace Own = MyClientGame::Own;
using BlockLook::ChestMemory;

template <std::size_t N>
void Copy(char (&out)[N], std::string_view text)
{
    const std::size_t n = std::min(text.size(), N - 1);
    std::memcpy(out, text.data(), n);
    out[n] = 0;
}

template <class T>
T Field(const std::byte* object, std::size_t at)
{
    T value;
    std::memcpy(&value, object + at, sizeof value);
    return value;
}

const BlockSource* RegionOf(ClientInstance& client, Player& player)
{
    using RegionFn = BlockSource* (*)(const Actor*);   // returns a reference: the same as a pointer here
    static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
    return getRegion ? getRegion(&World::AsActor(player)) : Map::ClientRegion(client);
}

// ---- Mobs ----
int HealthOf(Actor& actor)
{
    using HealthFn = int (*)(EntityContext const&);
    static const auto getHealth = MyClientGame::ResolveFunction<HealthFn>(MyClientGame::Symbols::Health);
    return getHealth ? getHealth(World::ContextOf(actor)) : 0;
}

// The game's Attribute for health: the one its getHealth looks up (lea r8, [rip + ...], once in the function).
const std::byte* HealthAttribute()
{
    static const std::byte* const found = [] {
        const auto* code = MyClientGame::ResolveFunction<const std::byte*>(MyClientGame::Symbols::Health);
        const std::byte* attribute = nullptr;
        for (int i = 0; code && i < 0x140; ++i) {
            if (code[i] != std::byte{0x4C} || code[i + 1] != std::byte{0x8D} || code[i + 2] != std::byte{0x05}) continue;
            std::int32_t away;
            std::memcpy(&away, code + i + 3, sizeof away);
            attribute = code + i + 7 + away;
            break;
        }
        MyClientLog::Get().info("Block Details: mob health={}", attribute != nullptr);
        return attribute;
    }();
    return found;
}

int MostHealthOf(const Actor& actor)
{
    namespace Layout = MyClientGame::ActorLayout;
    const std::byte* attribute = HealthAttribute();
    const auto* component = attribute ? Own::ComponentOf<Layout::AttributesComponent>(actor) : nullptr;
    if (!component) return 0;
    const auto id = Field<std::uint32_t>(attribute, Layout::AttributeId);
    const auto* ids = component->idsBegin;
    const auto count = static_cast<std::size_t>(component->idsEnd - ids);
    const std::size_t size = Layout::AttributeInstanceSize[MyClientGame::ClientLayout::VersionIndex];
    if (count > 256 || static_cast<std::size_t>(component->end - component->begin) != count * size) return 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (ids[i] != id) continue;
        const std::byte* instance = component->begin + i * size;
        if (Field<const std::byte*>(instance, Layout::InstanceAttribute) != attribute) return 0;
        const float most = Field<float>(instance, Layout::InstanceMost);
        return std::isfinite(most) && most >= 1.f && most < 60000.f ? static_cast<int>(std::ceil(most)) : 0;
    }
    return 0;
}

void LookAtMob(const Level& level, const HitResult& hit, MyClientFeatures::LookMore& out)
{
    using TypeFn = int (*)(const Actor*);   // ActorType, an int-sized enum
    using NameFn = const std::string& (*)(const Actor*);
    static const auto getType = MyClientGame::ResolveFunction<TypeFn>(MyClientGame::Symbols::EntityTypeId);
    static const auto getName = MyClientGame::ResolveFunction<NameFn>(MyClientGame::Symbols::NameTag);
    if (!getType) return;
    const std::uint32_t entity = Hit::Entity(hit);
    for (Actor* actor : MyClientGame::LevelRead::RuntimeActors(level)) {
        if (!actor || Own::EntityOf(*actor) != entity) continue;
        if (Map::Invisible(*actor)) return;
        const auto type = static_cast<unsigned>(getType(actor)) & 255u;
        if (!BlockLook::EntityId(type)) return;
        out.entity = static_cast<std::uint16_t>(type);
        if (getName) Copy(out.mob, getName(actor));
        // Not the health of other players, and an armor stand has no hearts to show.
        if (MyClientGame::IsPlayer(*actor) || !(Map::Categories(*actor) & Map::MobCategory) || type == 61) return;
        out.maxHealth = static_cast<std::uint16_t>(MostHealthOf(*actor));
        if (out.maxHealth) out.health = static_cast<std::uint16_t>(std::clamp(HealthOf(*actor), 0, 60000));
        return;
    }
}

// ---- Blocks ----
float MinedOf(const Player& player, const World::BlockPos& at)
{
    namespace Mode = MyClientGame::GameModeView;
    const auto* mode = Mode::Of(player);
    if (!mode) return 0.f;
    const auto& where = Mode::MiningAt(*mode);
    const float mined = Mode::Mined(*mode);
    return where.x == at.x && where.y == at.y && where.z == at.z && mined > 0.f && mined <= 2.f ? std::min(mined, 1.f) : 0.f;
}

struct Chests {
    ChestMemory memory;
    ChestMemory::Place place{};   // the last chest looked at with no screen open
    std::string block, states;
    ULONGLONG seenAt = 0;
    bool open = false, ours = false;   // ours: the open one is that chest
    int emptyTicks = 0;
    BlockLook::Stacks before;
} chests;

void RememberChest(const BlockSource& region, const BlockLook::Stacks& stacks, int slots)
{
    chests.memory.Put(chests.place, chests.block, stacks);
    if (slots != 54) return;
    // A double chest: the other half is the one beside it that faces the same way. Two of them: it cannot be told which.
    const auto half = [&](int step) {
        ChestMemory::Place place = chests.place;
        (BlockLook::HalvesAlongX(chests.states) ? place.x : place.z) += step;
        return place;
    };
    const auto same = [&](const ChestMemory::Place& place) {
        const World::BlockPos at{place.x, place.y, place.z};
        const Block* block = Map::BlockAt(region, World::GamePos(at));
        return block && MyClientGame::TypeNameOf(*block) == chests.block && MyClientSchematicView::StatesText(*block) == chests.states;
    };
    const auto one = half(-1), other = half(1);
    const bool a = same(one), b = same(other);
    if (a != b) chests.memory.Put(a ? one : other, chests.block, stacks);
}

// While a chest is open its things are the game's to read (as Item Counter does); kept for when it is only looked at.
void WatchOpenChest(const Player& player, const BlockSource& region)
{
    namespace Items = MyClientGame::InventoryLayout;
    BlockLook::Stacks stacks;
    int slots = 0;
    if (const auto& manager = Items::ManagerOf(player))
        for (const auto& [name, model] : Items::ModelsOf(*manager)) {
            if (!model || !MyClientItemCount::IsOpenContainerModel(name)) continue;
            const int size = Items::Size(*model);
            if (size <= 0 || size > 256) continue;
            slots += size;
            for (int i = 0; i < size; ++i) {
                const ItemStack& stack = Items::StackAt(*model, i);
                if (const std::uint32_t count = Items::Count(stack); count && Items::ItemOf(stack))
                    stacks.push_back({MyClientInventoryHud::IconId(MyClientGame::TypeNameOf(stack), Items::Aux(stack)), count});
            }
        }
    if (!slots) {
        chests.open = false;
        chests.before.clear();
        chests.emptyTicks = 0;
        return;
    }
    if (!chests.open) {
        chests.open = true;
        chests.ours = chests.seenAt && GetTickCount64() - chests.seenAt < 2000;   // a server's menu opens from nowhere
    }
    chests.emptyTicks = stacks.empty() ? chests.emptyTicks + 1 : 0;
    if (!chests.ours || !BlockLook::EmptyForReal(chests.before, stacks, chests.emptyTicks)) return;
    RememberChest(region, stacks, slots);
    chests.before = std::move(stacks);
}
}  // namespace

MyClientFeatures::LookMore Sample(ClientInstance& client, Player& player, const Level& level, const HitResult& hit)
{
    MyClientFeatures::LookMore out{};
    try {
        const BlockSource* region = RegionOf(client, player);
        if (!region) return out;
        WatchOpenChest(player, *region);
        if (Hit::IsEntity(hit)) {   // a chest boat, a donkey: what opens now is not the chest of before
            if (!chests.open) chests.seenAt = 0;
            LookAtMob(level, hit, out);
            return out;
        }
        if (!Hit::IsTile(hit)) return out;
        const Block* block = Map::BlockAt(*region, Hit::Block(hit));
        if (!block) return out;
        static const Block* last = nullptr;   // one Block is one kind with its states
        static std::string id, states;
        if (block != last) {
            id = MyClientGame::TypeNameOf(*block);
            states = MyClientSchematicView::StatesText(*block);
            last = block;
        }
        Copy(out.states, states);
        const World::BlockPos& at = World::PosOf(Hit::Block(hit));
        out.mining = MinedOf(player, at);
        ChestMemory::Place place{0, at.x, at.y, at.z};
        if (!BlockLook::IsContainer(id) || !Map::DimensionOf(*region, place.dimension)) {
            if (!chests.open) chests.seenAt = 0;
            return out;
        }
        if (!chests.open) {
            chests.place = place;
            chests.block = id;
            chests.states = states;
            chests.seenAt = GetTickCount64();
        }
        if (const auto* stacks = chests.memory.Find(place, id)) {
            unsigned left = 0;
            out.chest = 1;
            out.items = static_cast<std::uint8_t>(BlockLook::Merge(*stacks, out.item, left));
            out.kindsLeft = static_cast<std::uint8_t>(std::min(left, 255u));
        }
    } catch (...) { out = {}; }
    return out;
}

void LeftWorld() { chests = {}; }
}  // namespace MyClientBlockLook
