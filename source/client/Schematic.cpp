// See Schematic.h.
//
// How a block gets its real look: the schematic is given to the game as if it stood in the world. The game's own
// BlockTessellator (one of ours, never the game's) asks a BlockSource for the blocks around it; ours answers from the
// file and says "air" everywhere else, so stairs turn, fences join and hidden faces are left out as in a real build.
// The vertices go through the screen's Tessellator, in slices of about a millisecond a frame, into one mesh for each
// 16 x 16 x 16 blocks, which the game's ItemInHandRenderer::renderObject draws half see-through (SchemGhostUniform.h).
// The real world is only read (whether its chunks are there, their biomes for the colour of grass, and the blocks that
// stand where the schematic has some: SchemCompare.h. A right one takes its sample away, a turned one gets a yellow
// cube round it, another one a red cube).
#include "Schematic.h"

#include "../HookRest.h"
#include "../SchematicChannel.h"
#include "../SchematicFile.h"
#include "ClientSlots.h"
#include "GameRva.h"
#include "GameState.h"
#include "GameSymbols.h"
#include "Log.h"
#include "OwnHook.h"
#include "SchemCompare.h"
#include "SchemGhostUniform.h"
#include "SchemPlan.h"
#include "game/DrawView.h"
#include "game/GameCalls.h"
#include "game/NbtRead.h"
#include "game/SchemView.h"
#include "game/WorldMap.h"
#include "game/WorldTypes.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace MyClientSchematicView {
namespace {
namespace Files = MyClientSchematic;
namespace Plan = MyClientSchematic::Plan;
namespace Compare = MyClientSchematic::Compare;
namespace Calls = MyClientGame::Calls;
namespace Draw = MyClientGame::Draw;
namespace Nbt = MyClientGame::Nbt;
namespace Schem = MyClientGame::Schem;
namespace Ghost = MyClientGame::SchemGhost;
namespace World = MyClientGame::World;

struct LevelRendererCameraGate {};   // the hook's `this` is only passed on

constexpr float kCompareNear = 48.f;      // blocks: parts nearer than this are compared with the world in every round
constexpr double kCompareMs = 0.1;        // a frame
constexpr float kWarnOpacity = 0.45f;
constexpr float kArrowOpacity = 0.9f;
constexpr float kReach = 128.f;            // blocks: farther parts are not built or drawn
constexpr float kForget = 160.f;           // blocks: farther parts give their memory back
constexpr std::size_t kMostVertices = 1'500'000;
constexpr double kBuildMs = 1.0;           // building work in one frame
constexpr int kMostFaults = 3;
constexpr float kFrameThick = 0.04f, kFrameOpacity = 0.9f;   // the thin box round it

// ---- The game's functions ----
using TryGetBlockFn = void* (*)(void* result, const void* tag, void* cache);
using ItemBlockFn = void (*)(ItemInHandRenderer* self, void* tessellator, void* builder, const void* block, const void* lights);
using MakeBuilderFn = void (*)(void* builder, void* region);
using SetRegionFn = void (*)(void* builder, void* region);
using TessellateFn = bool (*)(void* builder, void* tessellator, const void* block, const World::BlockPos* pos, bool cached);
using BeginFn = void (*)(void* tessellator);
using EndFn = void* (*)(void* tessellator, void* mesh, int uploadMode, const std::string_view* name, int fieldMode);
using MeshEndFn = void (*)(void* mesh);
using RenderLayerFn = int (*)(const void* block);
using BiomeAreaFn = void* (*)(void* region, void* out, const World::BlockPos* corner, int width, int step);
using TintTakeFn = void (*)(void* tint, void* area);
using TintFillFn = void (*)(void* tint, const World::BlockPos* corner, void* function);
using ChunkAtFn = void* (*)(void* region, const World::BlockPos* pos);
struct Game {
    TryGetBlockFn tryGetBlock = nullptr;
    ItemBlockFn itemBlock = nullptr;
    MakeBuilderFn makeBuilder = nullptr;
    SetRegionFn setRegion = nullptr;
    TessellateFn tessellate = nullptr;
    BeginFn begin = nullptr;
    EndFn end = nullptr;
    MeshEndFn meshEnd = nullptr;
    RenderLayerFn renderLayer = nullptr;
    BiomeAreaFn biomeArea = nullptr;
    TintTakeFn tintTake = nullptr;
    TintFillFn tintFill = nullptr;
    bool All() const
    {
        return tryGetBlock && itemBlock && makeBuilder && setRegion && tessellate && begin && end && meshEnd && renderLayer &&
               biomeArea && tintTake && tintFill;
    }
} game;
constexpr const char* BlockEntitiesSymbol = "?renderBlockEntities@LevelRendererCamera@@UEAAXAEAVBaseActorRenderContext@@_N@Z";
constexpr const char* UniformSetSymbol = "MyClient::SetUniformVec4(dragon material instance)";

DrawObject drawObject = nullptr;
bool (*sceneHook)() = nullptr;

// ---- Shared between the thread of the HUD's commands and the render thread ----
std::mutex shareMutex;
Files::Request request{};
Files::Status status{};
std::vector<std::uint32_t> placedShare;   // of the schematic in `status`; new since it was last handed over:
bool placedNew = false;
std::map<std::string, std::uint32_t> carriedShare;   // what the player carries
bool carriedNew = false;
std::atomic<bool> wanted{false}, leftWorld{false}, newTextures{false};
std::atomic<Files::Phase> cannot{Files::Phase::Off};   // Unsupported or Stopped: nothing more happens in this run
std::atomic<ItemInHandRenderer*> itemRenderer{nullptr};
std::atomic<std::uint64_t> frames{0};

// ---- Faults ----
// A fault inside the game's functions is caught: that block becomes a stand-in, and after a few the feature stops for
// this run. The last one is noted by the filter so that the log can say what and where.
struct Fault {
    DWORD code = 0;
    std::uint64_t rva = 0;
    bool inGame = false, nearNull = false;
} lastFault;
int NoteFault(EXCEPTION_POINTERS* info)
{
    Fault f;
    if (info && info->ExceptionRecord) {
        const EXCEPTION_RECORD& r = *info->ExceptionRecord;
        f.code = r.ExceptionCode;
        const auto at = reinterpret_cast<std::uint64_t>(r.ExceptionAddress);
        const auto base = reinterpret_cast<std::uint64_t>(GetModuleHandleW(nullptr));
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        f.inGame = at >= base && at < base + nt->OptionalHeader.SizeOfImage;
        f.rva = f.inGame ? at - base : 0;
        f.nearNull = r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2 && r.ExceptionInformation[1] < 0x10000;
    }
    lastFault = f;
    return EXCEPTION_EXECUTE_HANDLER;
}
// No object with a destructor lives in this frame. The call stays a call (volatile): only calls are sure to be guarded.
__declspec(noinline) bool Guarded(void (*fn)(void*), void* arg)
{
    void (*volatile call)(void*) = fn;
    __try {
        call(arg);
        return true;
    } __except (NoteFault(GetExceptionInformation())) {
        return false;
    }
}
template <class Fn>
bool Try(Fn&& fn)
{
    return Guarded([](void* p) { (*static_cast<std::remove_reference_t<Fn>*>(p))(); }, &fn);
}
int faults = 0;
void Stop(const char* why)
{
    cannot.store(Files::Phase::Stopped);
    MyClientLog::Get().warn("Schematic: stopped for this run ({})", why);
}
void Faulted(const char* where)
{
    MyClientLog::Get().warn("Schematic: fault 0x{:08X} at {}0x{:X}{} while {}", static_cast<unsigned>(lastFault.code),
                            lastFault.inGame ? "game+" : "outside the game ", lastFault.rva, lastFault.nearNull ? " (near null)" : "",
                            where);
    if (++faults >= kMostFaults) Stop("too many faults");
}

class Budget {
    LARGE_INTEGER end_{}, rate_{};
public:
    explicit Budget(double ms)
    {
        QueryPerformanceFrequency(&rate_);
        QueryPerformanceCounter(&end_);
        end_.QuadPart += static_cast<LONGLONG>(ms * double(rate_.QuadPart) / 1000.0);
    }
    double LeftMs() const
    {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        return double(end_.QuadPart - now.QuadPart) * 1000.0 / double(rate_.QuadPart);
    }
    bool Over() const { return LeftMs() <= 0; }
};

// ---- Reading the file, on a thread of its own ----
struct Loaded {
    std::uint32_t load = 0;
    Files::Error error = Files::Error::None;
    Files::Structure_ data;
    std::vector<char> used;   // palette numbers that stand somewhere
};
std::mutex readMutex;
std::unique_ptr<Loaded> readDone;
std::atomic<bool> reading{false};
void ReadFile(std::wstring path, std::uint32_t load)
{
    auto out = std::make_unique<Loaded>();
    out->load = load;
    try {
        std::error_code failed;
        const std::filesystem::path file(path);
        const auto size = std::filesystem::file_size(file, failed);
        if (failed || _wcsicmp(file.extension().c_str(), L".mcstructure") != 0) out->error = Files::Error::NoFile;
        else if (size > Files::MaxFile) out->error = Files::Error::TooBig;
        else {
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
            std::ifstream in(file, std::ios::binary);
            if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) out->error = Files::Error::NoFile;
            else out->error = Files::Parse(bytes.data(), bytes.size(), out->data);
        }
        if (out->error == Files::Error::None) {
            out->used.assign(out->data.palette.size(), 0);
            for (const std::int16_t cell : out->data.cells)
                if (cell >= 0) out->used[static_cast<std::size_t>(cell)] = 1;
        }
    } catch (...) {
        out->error = Files::Error::Broken;
    }
    {
        std::lock_guard guard(readMutex);
        readDone = std::move(out);
    }
    reading.store(false);
}

// ---- What is shown (render thread) ----
// The game's ItemRenderCall (Schem::kCall*; first read from 26.51.1's renderObject 0x47B4A90, test183 and test188). The
// draw command keeps a pointer to the mesh, so a buffer stays where it is and is freed a while after its last draw (Bury).
using Shared = std::shared_ptr<const void>;

enum class Kind : char { Unknown, Normal, StandIn, Broken };   // Unknown: not tried alone yet; Broken: the game faulted on it
struct Section {
    std::byte* call = nullptr;   // null: nothing to draw in it
    std::uint32_t vertices = 0;
};
struct Job {   // the section being built
    int section = -1;
    int next = 0;                // its next cell
    bool pointAgain = false;     // a fault put the builder back to how it was made
    std::vector<World::Vec3> at;
    std::vector<Schem::Vec4> normal;
    std::vector<std::uint32_t> colour;
    std::vector<World::Vec2> uv;
    double ms = 0;
};
struct View {
    std::uint32_t load = 0;       // the load shown, or being read
    Files::Phase phase = Files::Phase::Off;
    Files::Error error = Files::Error::None;
    Files::Structure_ data;
    std::vector<char> used;
    std::vector<const void*> blocks;   // by palette number; null = this game does not know it
    std::vector<Kind> kinds;
    std::vector<std::uint8_t> renderLayers;   // of each
    std::vector<char> grass, snow;
    std::vector<std::optional<Compare::Way>> ways;   // the way each faces, in the file's directions
    std::vector<char> waysKnown;
    std::size_t made = 0, probed = 0;  // palette entries with a block / tried alone
    std::uint32_t unknown = 0;
    Plan::Grid grid;
    std::vector<Section> sections;
    std::vector<Section> warnings;     // the yellow and red cubes of each section
    std::vector<Section> arrows;       // on the yellow ones that face the wrong way
    std::vector<char> stale, warnStale;   // what stands in the world changed: its mesh / its cubes are made again
    std::vector<Compare::Mark> marks;  // of each cell, as last seen
    std::vector<std::uint32_t> placed; // right blocks by palette number
    bool placedChanged = false;        // not handed over yet
    std::uint32_t right = 0, turned = 0, wrong = 0, compared = 0;   // cells
    Plan::Cell comparedAt{0, 0, 0};
    Section frame;                // the thin light blue box round all of it
    bool frameMade = false;
    std::vector<char> built;
    std::vector<std::uint64_t> notBefore;   // not 0: a section whose chunks are not there yet, asked again then
    Job job;
    Plan::LayerFollow follow;
    Plan::Layers layers;          // what is shown
    Plan::Turn turn;
    std::size_t vertices = 0;
    bool full = false, shownLogged = false;
    std::uint64_t restUntil = 0;  // nothing is left to build: the sections are looked over again then
    std::uint32_t reached = 0, reachedBuilt = 0, standIns = 0;   // of the last look
    std::uint64_t startedAt = 0;
    double buildMs = 0;
    std::uint32_t builds = 0;
} view;

// The objects that live as long as the game: our BlockTessellator, our BlockSource and its vtable.
std::byte* builder = nullptr;
struct Kept { std::size_t from, to; };
// What a fault in the middle of a block may leave half changed (its owning members are not in here).
constexpr Kept kKept[] = {{0x10, 0x18}, {0x70, 0x5E8}, {0x5F8, 0x630}};
std::vector<std::byte> keptBytes;
alignas(16) std::byte region[Schem::kRegionSize]{};
void* regionTable[1 + Schem::kRegionSlots]{};
bool regionTableMade = false;
BlockSource* realRegion = nullptr;
const void* realLevel = nullptr;
const void* realDimension = nullptr;
const void* atlas = nullptr;
struct Tags { const void *compound = nullptr, *string = nullptr, *integer = nullptr, *byte = nullptr; } tags;
const void* air = nullptr;
const void* standInBlock = nullptr;
const void* grassBlock = nullptr;
const void* plainBlock = nullptr;    // one colour all over: what the thin box is cut from
Plan::Shape standIn, heldGrass, plain;
bool shapesMade = false;

// ---- What stands in the world ----
struct Comparing {               // one round over the sections, the nearest first
    std::vector<int> order;
    std::size_t at = 0;
    int cell = 0;                // the next one of the section in work
    std::uint64_t restUntil = 0;
    std::uint32_t round = 0;
} comparing;
struct Pair {
    std::int32_t palette;
    const void* there;
    bool operator==(const Pair& o) const { return palette == o.palette && there == o.there; }
};
struct PairHash {
    std::size_t operator()(const Pair& p) const { return std::hash<const void*>()(p.there) * 31 + static_cast<std::size_t>(p.palette); }
};
std::unordered_map<Pair, Compare::Mark, PairHash> judged;   // the game has one object for each block and its states

// ---- Our BlockSource ----
struct Answers {
    World::BlockPos corner{};       // where the schematic's lowest corner stands
    Plan::Layers layers;            // what is there
    const void* alone = nullptr;    // not null: this block at `corner` and nothing else
} answers;
const void* BlockAt(const void*, const World::BlockPos* pos)
{
    const int x = pos->x - answers.corner.x, y = pos->y - answers.corner.y, z = pos->z - answers.corner.z;
    if (answers.alone) return x == 0 && y == 0 && z == 0 ? answers.alone : air;
    if (!answers.layers.Has(y)) return air;
    const int p = view.data.At(x, y, z);
    const void* block = p >= 0 && static_cast<std::size_t>(p) < view.blocks.size() ? view.blocks[static_cast<std::size_t>(p)] : nullptr;
    return block ? block : air;
}
const void* NoBlockEntity(const void*, const World::BlockPos*) { return nullptr; }
const void* NoExtraBlock(const void*, const World::BlockPos*) { return air; }

std::weak_ptr<void>& LastChunk() { return Schem::At<std::weak_ptr<void>>(region, Schem::kRegionLastChunk); }
void DropRegion()
{
    LastChunk().reset();
    realRegion = nullptr;
    realLevel = realDimension = nullptr;
}
// Ours gets the first members of the client's own region (level, chunk source, dimension, heights) and nothing that owns
// memory. False: the client's region is not the class this was read from.
bool TakeRegion(BlockSource& real)
{
    const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    void* const* table = Schem::At<void* const*>(&real, 0);
    if (reinterpret_cast<std::uintptr_t>(table) != base + Schem::kRegionTableRva) return false;
    if (!regionTableMade) {
        std::copy_n(table - 1, std::size(regionTable), regionTable);
        regionTable[1 + Schem::kSlotGetBlock] = reinterpret_cast<void*>(&BlockAt);
        regionTable[1 + Schem::kSlotGetBlockEntity] = reinterpret_cast<void*>(&NoBlockEntity);
        regionTable[1 + Schem::kSlotGetExtraBlock] = reinterpret_cast<void*>(&NoExtraBlock);
        regionTableMade = true;
    }
    DropRegion();
    std::memset(region, 0, sizeof region);
    std::memcpy(region, &real, Schem::kRegionCopied);
    Schem::At<void**>(region, 0) = regionTable + 1;
    Schem::At<std::uint16_t>(region, Schem::kRegionBrightness) = Schem::At<std::uint16_t>(&real, Schem::kRegionBrightness);
    Schem::At<std::int32_t>(region, Schem::kRegionLastChunkPos) = std::numeric_limits<std::int32_t>::max();
    Schem::At<std::int32_t>(region, Schem::kRegionLastChunkPos + 4) = std::numeric_limits<std::int32_t>::max();
    realRegion = &real;
    realLevel = Schem::At<const void*>(&real, Schem::kRegionLevel);
    realDimension = Schem::At<const void*>(&real, Schem::kRegionDimension);
    return true;
}

// ---- Our BlockTessellator ----
bool MakeBuilder()
{
    if (builder) return true;
    auto* made = static_cast<std::byte*>(::operator new(Schem::kBuilderSize, std::align_val_t{16}, std::nothrow));
    if (!made) return false;
    std::memset(made, 0, Schem::kBuilderSize);
    if (!Try([&] { game.makeBuilder(made, nullptr); })) {   // kept, never destroyed: the game lists it
        Faulted("making the block builder");
        return false;
    }
    builder = made;
    for (const auto& k : kKept) keptBytes.insert(keptBytes.end(), builder + k.from, builder + k.to);
    return true;
}
void RestoreBuilder()
{
    std::size_t at = 0;
    for (const auto& k : kKept) {
        std::memcpy(builder + k.from, keptBytes.data() + at, k.to - k.from);
        at += k.to - k.from;
    }
}
struct BiomeArea {
    int radius = 0, step = 0;
    std::vector<std::uint32_t> biomes;
};
// Ready for the 16 x 16 x 16 blocks from `corner`, as the game's own section builder does it (26.51.1 0x1C943F3..).
bool PointBuilder(const World::BlockPos& corner, bool biomes)
{
    const bool ok = Try([&] {
        game.setRegion(builder, region);
        Schem::At<World::BlockPos>(builder, Schem::kBuilderCachePos) = {corner.x - 2, corner.y - 2, corner.z - 2};
        Schem::At<bool>(builder, Schem::kBuilderNormals) = true;
        Schem::At<bool>(builder, Schem::kBuilderOccluder) = true;
        Schem::At<bool>(builder, Schem::kBuilderUseRegion) = true;
        Schem::At<bool>(builder, Schem::kBuilderOcclusion) = false;
        Schem::At<int>(builder, Schem::kBuilderBakedLight) = 0;
        Schem::At<bool>(builder, Schem::kBuilderForceOpaque) = false;
        Schem::At<bool>(builder, Schem::kBuilderTintFilled) = false;   // setRegion leaves the last section's colours
        if (!biomes) return;
        BiomeArea area;
        game.biomeArea(realRegion, &area, &corner, Plan::kSide, 4);
        if (area.biomes.empty() || area.step <= 0) return;   // no colours known: the plain ones
        game.tintTake(builder + Schem::kBuilderTint, &area);
        alignas(16) std::byte none[64]{};   // an empty std::function
        game.tintFill(builder + Schem::kBuilderTint, &corner, none);
    });
    if (!ok) Faulted("preparing a section");
    return ok;
}

// ---- The screen's Tessellator, borrowed for a moment ----
class Pen {
    void* t_;
    bool saved_ = false, transform_ = false;
    World::Vec3 offset_{}, scale_{};
public:
    explicit Pen(ScreenContext& screen) : t_(Schem::TessellatorOf(screen)) {}
    Pen(const Pen&) = delete;
    Pen& operator=(const Pen&) = delete;
    ~Pen() { Leave(); }
    void* Get() const { return t_; }
    // False: the game is in the middle of something with it.
    bool Take()
    {
        if (!t_ || Schem::Tessellating(t_) || Schem::VoidBeginEnd(t_)) return false;
        transform_ = Schem::ApplyTransform(t_);
        offset_ = Schem::Offset(t_);
        scale_ = Schem::Scale(t_);
        Schem::ApplyTransform(t_) = false;
        Schem::Scale(t_) = {1.f, 1.f, 1.f};
        saved_ = true;
        return true;
    }
    // Quads with a position, a colour, a normal and a place in the atlas each. Set before the first vertex, so that
    // every vertex has all four; begin and end inside the game's block code do nothing while +0x255 is set.
    bool Begin(const World::Vec3& offset)
    {
        Schem::Offset(t_) = offset;
        if (!Try([&] { game.begin(t_); })) { Faulted("beginning a mesh"); return false; }
        Schem::At<std::optional<Schem::Vec4>>(t_, Schem::kTessNextNormal) = Schem::Vec4{0.f, 1.f, 0.f, 0.f};
        Schem::At<std::optional<World::Vec2>>(t_, Schem::kTessNextUv) = World::Vec2{0.f, 0.f};
        Schem::At<std::optional<std::uint32_t>>(t_, Schem::kTessNextColor) = 0xFFFFFFFFu;
        auto& fields = Schem::FieldEnabled(t_);
        fields[0] = fields[1] = fields[2] = fields[4] = true;
        return true;
    }
    std::size_t Size() const { return Schem::Positions(t_).size(); }
    bool Even() const
    {
        const std::size_t n = Size();
        return Schem::Normals(t_).size() == n && Schem::Colors(t_).size() == n && Schem::Uvs(t_).size() == n;
    }
    void Cut(std::size_t n)
    {
        auto cut = [n](auto& v) { if (v.size() > n) v.erase(v.begin() + static_cast<std::ptrdiff_t>(n), v.end()); };
        cut(Schem::Positions(t_)); cut(Schem::Normals(t_)); cut(Schem::Colors(t_)); cut(Schem::Uvs(t_));
        Schem::Count(t_) = static_cast<std::uint32_t>(n);
    }
    void Abandon()
    {
        Schem::Tessellating(t_) = 0;
        Schem::VoidBeginEnd(t_) = 0;
    }
    void Leave()
    {
        if (!saved_) return;
        saved_ = false;
        Abandon();
        Schem::ApplyTransform(t_) = transform_;
        Schem::Offset(t_) = offset_;
        Schem::Scale(t_) = scale_;
    }
};

// ---- Meshes ----
struct Buried {
    std::byte* call;
    std::uint64_t frame, at;
};
std::vector<Buried> grave;
void Bury(Section& section)
{
    if (section.call) grave.push_back({section.call, frames.load(std::memory_order_relaxed), GetTickCount64()});
    view.vertices -= std::min<std::size_t>(view.vertices, section.vertices);
    section = {};
}
void Sweep()
{
    const std::uint64_t now = GetTickCount64(), frame = frames.load(std::memory_order_relaxed);
    std::size_t kept = 0;
    for (auto& g : grave) {
        if (frame - g.frame < 8 || now - g.at < 1000) { grave[kept++] = g; continue; }
        if (!Try([&] {
                game.meshEnd(g.call + Schem::kCallMesh);
                std::destroy_at(reinterpret_cast<Shared*>(g.call + Schem::kCallTexture + Schem::kTextureClient));
                std::destroy_at(reinterpret_cast<Shared*>(g.call + Schem::kCallTexture + Schem::kTextureLocation));
            })) {
            Faulted("freeing a mesh");
            continue;   // its memory is left alone
        }
        ::operator delete(g.call, std::align_val_t{16});
    }
    grave.resize(kept);
}
void DropMeshes()
{
    for (auto& s : view.sections) Bury(s);
    for (auto& s : view.warnings) Bury(s);
    for (auto& s : view.arrows) Bury(s);
    std::fill(view.stale.begin(), view.stale.end(), char{0});
    std::fill(view.warnStale.begin(), view.warnStale.end(), char{1});
    Bury(view.frame);
    view.frameMade = false;
    std::fill(view.built.begin(), view.built.end(), char{0});
    std::fill(view.notBefore.begin(), view.notBefore.end(), std::uint64_t{0});
    view.job = {};
    view.full = false;
    view.restUntil = 0;
}
// Other layers: only the sections that look another way now are made again, and the old ones stay until then.
void ShowLayers(const Plan::Layers& now)
{
    if (now == view.layers) return;
    const Plan::Layers was = std::exchange(view.layers, now);
    for (int i = 0; i < view.grid.Count(); ++i) {
        if (!Plan::Touched(view.grid.BoxOf(i), was, now)) continue;
        view.stale[static_cast<std::size_t>(i)] = view.warnStale[static_cast<std::size_t>(i)] = 1;
        if (view.job.section == i) view.job = {};
    }
    view.full = false;
    view.restUntil = 0;
}
// Nothing is known of the world any more (another place, another world).
void DropMarks()
{
    comparing = {};
    judged.clear();
    if (!view.right && !view.turned && !view.wrong && !view.compared) return;
    for (int i = 0; i < view.grid.Count(); ++i) {   // where a sample was taken away, or a cube put
        const Plan::Box3 b = view.grid.BoxOf(i);
        for (int x = b.x0; x < b.x1; ++x)
            for (int y = b.y0; y < b.y1; ++y)
                for (int z = b.z0; z < b.z1; ++z) {
                    const auto m = view.marks[view.data.IndexOf(x, y, z)];
                    if (m == Compare::Mark::Right) view.stale[static_cast<std::size_t>(i)] = 1;
                    if (m == Compare::Mark::Turned || m == Compare::Mark::Wrong) view.warnStale[static_cast<std::size_t>(i)] = 1;
                }
    }
    std::fill(view.marks.begin(), view.marks.end(), Compare::Mark::Unseen);
    std::fill(view.placed.begin(), view.placed.end(), 0u);
    view.placedChanged = true;
    view.right = view.turned = view.wrong = view.compared = 0;
    view.restUntil = 0;
}
// The blocks belong to the world they were asked from.
void DropBlocks()
{
    DropMarks();
    std::fill(view.blocks.begin(), view.blocks.end(), nullptr);
    std::fill(view.kinds.begin(), view.kinds.end(), Kind::Unknown);
    view.made = view.probed = 0;
    view.unknown = 0;
    air = standInBlock = grassBlock = plainBlock = nullptr;
    shapesMade = false;
}
void Forget()   // another world, another dimension, or none
{
    DropMeshes();
    DropBlocks();
    DropRegion();
}
void Unload()
{
    Forget();
    view = {};
}

// ---- Blocks from the file's names and states ----
bool FindTags()
{
    if (tags.compound) return true;
    // One family of tag classes, which share print() at slot 8 and have their own hash() at slot 10.
    static constexpr std::uint8_t kIds[4] = {10, 8, 3, 1};
    const auto* image = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    void* const* tables[4]{};
    for (int i = 0; i < 4; ++i) {
        tables[i] = reinterpret_cast<void* const*>(image + Schem::kTagTables[i]);
        const auto* id = static_cast<const std::uint8_t*>(tables[i][5]);   // Tag::getId: mov al, <id>; ret
        if (id[0] != 0xB0 || id[1] != kIds[i] || id[2] != 0xC3 || tables[i][8] != tables[0][8]) return false;
        for (int k = 0; k < i; ++k)
            if (tables[i][10] == tables[k][10]) return false;
    }
    tags = {tables[0], tables[1], tables[2], tables[3]};
    return true;
}
Nbt::CompoundTag Compound() { return {tags.compound, {}}; }
void PutInt(Nbt::CompoundTag& tag, const std::string& name, std::int32_t number)
{
    auto& made = tag.tags[name].storage.emplace<Nbt::Opaque<Nbt::Type::Int, Schem::kIntTagSize>>();
    std::memcpy(made.raw, &tags.integer, sizeof tags.integer);
    std::memcpy(made.raw + Schem::kIntTagValue, &number, sizeof number);
}
const void* MakeBlock(const Files::PaletteBlock& from)
{
    Nbt::CompoundTag states = Compound();
    for (const auto& s : from.states) {
        if (s.kind == Files::State::String)
            states.tags[s.name].storage.emplace<Nbt::StringTag>(Nbt::StringTag{tags.string, s.text});
        else if (s.kind == Files::State::Int) PutInt(states, s.name, s.number);
        else states.tags[s.name].storage.emplace<Nbt::ByteTag>(Nbt::ByteTag{tags.byte, static_cast<std::int8_t>(s.number)});
    }
    Nbt::CompoundTag tag = Compound();
    tag.tags["name"].storage.emplace<Nbt::StringTag>(Nbt::StringTag{tags.string, from.name});
    tag.tags["states"].storage.emplace<Nbt::CompoundTag>(std::move(states));
    PutInt(tag, "version", from.version);
    struct { int state; const void* block; } result{-1, nullptr};
    if (!Try([&] { game.tryGetBlock(&result, &tag, nullptr); })) {
        Faulted("asking for a block");
        return nullptr;
    }
    return result.state == 2 ? result.block : nullptr;   // NBTState::Success
}
const void* PlainBlock(const char* name)
{
    Files::PaletteBlock plain;
    plain.name = name;
    plain.version = 18168865;   // 1.21.60.33, a palette version of current exports
    return MakeBlock(plain);
}
// True: every block of the palette is known or known to be unknown.
bool MakeBlocks(const Budget& budget)
{
    if (!air) {
        air = PlainBlock("minecraft:air");
        standInBlock = PlainBlock("minecraft:light_blue_stained_glass");
        grassBlock = PlainBlock("minecraft:grass_block");
        plainBlock = PlainBlock("minecraft:white_concrete");
        if (!air || !standInBlock) { Stop("the game did not give the plain blocks"); return false; }
    }
    const auto& palette = view.data.palette;
    for (; view.made < palette.size(); ++view.made) {
        if (budget.Over() || cannot.load() != Files::Phase::Off) return false;
        const std::size_t i = view.made;
        if (!view.used[i] || palette[i].Nothing()) continue;
        const void* block = MakeBlock(palette[i]);
        view.blocks[i] = block;
        if (!block) { ++view.unknown; view.kinds[i] = Kind::StandIn; continue; }
        int layer = 0;
        if (!Try([&] { layer = game.renderLayer(block); })) { Faulted("asking for a render layer"); view.kinds[i] = Kind::Broken; continue; }
        view.renderLayers[i] = static_cast<std::uint8_t>(layer);
    }
    return true;
}

// ---- The two cubes taken from the held-item path ----
// The stand-in for what the game's block code draws nothing of (a chest, a sign, a banner: they are block entities), and
// the grass block as it is held (Plan::Redress).
bool MakeShape(Pen& pen, ItemInHandRenderer& items, const void* block, Plan::Shape& out)
{
    out = {};
    alignas(16) std::byte lights[64]{};
    if (!Try([&] { game.itemBlock(&items, pen.Get(), Schem::BlockTessellatorOf(items), block, lights); })) {
        Faulted("making a cube");
        pen.Abandon();
        return false;
    }
    const auto& at = Schem::Positions(pen.Get());
    const auto& uv = Schem::Uvs(pen.Get());
    const auto& colour = Schem::Colors(pen.Get());
    if (at.size() % 4 == 0 && uv.size() == at.size())
        for (std::size_t i = 0; i < at.size(); ++i) {   // the item path centres a block on its origin
            out.at.push_back({at[i].x + 0.5f, at[i].y + 0.5f, at[i].z + 0.5f});
            out.uv.push_back({uv[i].x, uv[i].y});
            out.colour.push_back(colour.size() == at.size() ? colour[i] : 0xFFFFFFFFu);
        }
    pen.Abandon();
    return out.Size() != 0;
}
bool MakeShapes(Pen& pen)
{
    if (shapesMade) return true;
    ItemInHandRenderer* items = itemRenderer.load(std::memory_order_relaxed);
    if (!items) return false;   // seen in the first frame that draws the world
    if (!MakeShape(pen, *items, standInBlock, standIn)) { Stop("the stand-in cube could not be made"); return false; }
    if (grassBlock && MakeShape(pen, *items, grassBlock, heldGrass)) {   // its sides only: the top takes the biome's green
        Plan::Shape sides;
        for (std::size_t q = 0; q + 4 <= heldGrass.Size(); q += 4) {
            const int facing = Plan::FacingOf(heldGrass.at.data() + q, Plan::Cell{0, 0, 0});
            if (facing < 0 || facing / 2 == 1) continue;
            for (std::size_t i = q; i < q + 4; ++i) {
                sides.at.push_back(heldGrass.at[i]);
                sides.uv.push_back(heldGrass.uv[i]);
                sides.colour.push_back(heldGrass.colour[i]);
            }
        }
        heldGrass = std::move(sides);
    }
    if (plainBlock) (void)MakeShape(pen, *items, plainBlock, plain);
    MyClientLog::Get().info("Schematic: cubes made (stand-in {} vertices, grass sides {}, box {})", standIn.Size(), heldGrass.Size(), plain.Size());
    shapesMade = true;
    return true;
}

// One block's vertices: added to the pen, or nothing (a fault, or a count that is not whole quads).
bool Tessellate(Pen& pen, std::size_t palette, const World::BlockPos& pos)
{
    const std::size_t before = pen.Size();
    Schem::At<int>(builder, Schem::kBuilderLayer) = view.renderLayers[palette];
    const void* block = view.blocks[palette];
    if (!Try([&] { game.tessellate(builder, pen.Get(), block, &pos, true); })) {
        pen.Cut(before);
        RestoreBuilder();
        view.job.pointAgain = true;
        view.kinds[palette] = Kind::Broken;
        Faulted("building a block");
        MyClientLog::Get().warn("Schematic: that block was {}", view.data.palette[palette].name);
        return false;
    }
    if (!pen.Even() || (pen.Size() - before) % 4 != 0) {
        pen.Cut(before);
        view.kinds[palette] = Kind::Broken;
        MyClientLog::Get().warn("Schematic: {} gave no whole faces; shown as a cube", view.data.palette[palette].name);
        return false;
    }
    return pen.Size() > before;
}
// Which kinds of block the game's block code draws nothing of: each is tried once on its own.
bool ProbeBlocks(Pen& pen, const World::BlockPos& corner, const Budget& budget)
{
    for (; view.probed < view.blocks.size(); ++view.probed) {
        const std::size_t i = view.probed;
        if (!view.blocks[i] || view.kinds[i] != Kind::Unknown) continue;
        if (budget.Over() || cannot.load() != Files::Phase::Off) return false;
        answers = {corner, {}, view.blocks[i]};
        const World::Vec3 offset{-float(corner.x), -float(corner.y), -float(corner.z)};
        if (!PointBuilder(corner, false) || !pen.Begin(offset)) return false;
        const bool drawn = Tessellate(pen, i, corner);
        if (view.kinds[i] == Kind::Unknown) view.kinds[i] = drawn ? Kind::Normal : Kind::StandIn;
        pen.Abandon();
    }
    return true;
}

// ---- Building a section ----
bool Stands(int palette)
{
    if (palette < 0) return false;
    const auto i = static_cast<std::size_t>(palette);
    return !view.data.palette[i].Nothing() && (view.kinds[i] == Kind::StandIn || view.kinds[i] == Kind::Broken);
}
int Shown(int x, int y, int z) { return answers.layers.Has(y) ? view.data.At(x, y, z) : -1; }

World::Vec3 ToVec3(const Plan::Vertex& v) { return {v.x, v.y, v.z}; }

void BuildCell(Pen& pen, const Plan::Box3& box, int x, int y, int z)
{
    const int palette = Shown(x, y, z);
    if (palette < 0) return;
    const auto i = static_cast<std::size_t>(palette);
    if (view.data.palette[i].Nothing() || view.marks[view.data.IndexOf(x, y, z)] == Compare::Mark::Right) return;
    const Plan::Cell cell{x - box.x0, y - box.y0, z - box.z0};
    bool drawn = false;
    if (view.blocks[i] && view.kinds[i] != Kind::Broken) {
        const std::size_t before = pen.Size();
        drawn = Tessellate(pen, i, {answers.corner.x + x, answers.corner.y + y, answers.corner.z + z});
        if (drawn && view.grass[i] && heldGrass.Size()) {
            const int above = Shown(x, y + 1, z);
            if (above < 0 || !view.snow[static_cast<std::size_t>(above)])   // under snow its sides have a picture of their own
                Plan::Redress(Schem::Positions(pen.Get()).data() + before, Schem::Uvs(pen.Get()).data() + before,
                              Schem::Colors(pen.Get()).data() + before, pen.Size() - before, cell, heldGrass);
        }
    }
    if (drawn || !Stands(palette)) return;
    Job& job = view.job;
    Plan::AddCube(standIn, cell,
                  [&](int facing) { const auto n = Plan::NextTo({x, y, z}, facing); return Stands(Shown(n.x, n.y, n.z)); },
                  [&](const Plan::Vertex& at, const Plan::Uv& uv, std::uint32_t colour, int facing) {
                      Schem::Vec4 normal{0.f, 0.f, 0.f, 0.f};
                      const float side = facing % 2 ? 1.f : -1.f;
                      (facing / 2 == 0 ? normal.x : facing / 2 == 1 ? normal.y : normal.z) = side;
                      job.at.push_back(ToVec3(at));
                      job.normal.push_back(normal);
                      job.colour.push_back(colour);
                      job.uv.push_back({uv.x, uv.y});
                  });
}

// The finished vertices as a mesh of the game, in a buffer laid out as its ItemRenderCall.
bool MakeMesh(Pen& pen, Section& out, Plan::Turn turn, bool blue = true)
{
    Job& job = view.job;
    const std::size_t n = job.at.size();
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, uvLo[2] = {1e9f, 1e9f}, uvHi[2] = {-1e9f, -1e9f};
    for (std::size_t i = 0; i < n; ++i) {
        auto& p = job.at[i];
        Plan::TurnVertex(p.x, p.z, turn);
        Plan::TurnVertex(job.normal[i].x, job.normal[i].z, turn);
        const std::uint32_t c = job.colour[i];   // 0xAABBGGRR: a little light blue
        if (blue) job.colour[i] = 0x80000000u | (c & 0xFF0000u) | ((((c >> 8) & 0xFF) * 9 / 10) << 8) | ((c & 0xFF) * 3 / 4);
        const float at[3] = {p.x, p.y, p.z}, uv[2] = {job.uv[i].x, job.uv[i].y};
        for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], at[a]); hi[a] = std::max(hi[a], at[a]); }
        for (int a = 0; a < 2; ++a) { uvLo[a] = std::min(uvLo[a], uv[a]); uvHi[a] = std::max(uvHi[a], uv[a]); }
    }
    if (turn.mirror != Plan::Mirror::None) {
        Plan::TurnQuads(job.at.data(), n);
        Plan::TurnQuads(job.normal.data(), n);
        Plan::TurnQuads(job.colour.data(), n);
        Plan::TurnQuads(job.uv.data(), n);
    }
    void* t = pen.Get();
    if (!pen.Begin({0.f, 0.f, 0.f})) return false;
    Schem::Positions(t).assign(job.at.begin(), job.at.end());
    Schem::Normals(t).assign(job.normal.begin(), job.normal.end());
    Schem::Colors(t).assign(job.colour.begin(), job.colour.end());
    Schem::Uvs(t).assign(job.uv.begin(), job.uv.end());
    Schem::Count(t) = static_cast<std::uint32_t>(n);
    Schem::At<bool>(t, Schem::kTessFormatFixed) = true;
    std::memcpy(&Schem::At<float>(t, Schem::kTessMeshData + Schem::kDataBox), lo, sizeof lo);
    std::memcpy(&Schem::At<float>(t, Schem::kTessMeshData + Schem::kDataBox + sizeof lo), hi, sizeof hi);
    if constexpr (Schem::kUvBoxSize != 0) {
        std::memcpy(&Schem::At<float>(t, Schem::kTessMeshData + Schem::kDataUvBox), uvLo, sizeof uvLo);
        std::memcpy(&Schem::At<float>(t, Schem::kTessMeshData + Schem::kDataUvBox + sizeof uvLo), uvHi, sizeof uvHi);
    }
    Schem::VoidBeginEnd(t) = 0;
    auto* call = static_cast<std::byte*>(::operator new(Schem::kCallSize, std::align_val_t{16}, std::nothrow));
    if (!call) { pen.Abandon(); return false; }
    std::memset(call, 0, Schem::kCallSize);
    const std::string_view name{"OriginX schematic"};
    const bool ok = Try([&] { game.end(t, call + Schem::kCallMesh, 0, &name, 2); });
    pen.Abandon();
    if (!ok) { Faulted("ending a mesh"); return false; }   // the buffer may be half made: left alone
    const auto client = MyClientGame::Client();
    LevelRenderer& renderer = *MyClientGame::getLevelRenderer(*client);   // Frame checked both
    Schem::At<float>(call, Schem::kCallScale) = 1.f;
    std::construct_at(reinterpret_cast<Shared*>(call + Schem::kCallTexture + Schem::kTextureClient), Schem::AtlasClientTexture(renderer));
    std::construct_at(reinterpret_cast<Shared*>(call + Schem::kCallTexture + Schem::kTextureLocation), Schem::AtlasLocation(renderer));
    call[Schem::kCallColour] = std::byte{1};
    call[Schem::kCallBlend] = std::byte{1};
    out = {call, static_cast<std::uint32_t>(n)};
    view.vertices += n;
    return true;
}

void MakeFrame(Pen& pen)
{
    view.frameMade = true;   // tried once: without it the schematic still shows
    if (plain.Size() < 4) return;
    const Plan::Uv middle{(plain.uv[0].x + plain.uv[2].x) / 2, (plain.uv[0].y + plain.uv[2].y) / 2};
    Job& job = view.job = {};
    const Plan::Cell size = Plan::SizeOf(view.turn, view.data.sx, view.data.sz);
    Plan::AddFrame(plain, size.x, view.data.sy, size.z, kFrameThick, [&](const Plan::Vertex& at, int facing) {
        Schem::Vec4 normal{0.f, 0.f, 0.f, 0.f};
        (facing / 2 == 0 ? normal.x : facing / 2 == 1 ? normal.y : normal.z) = facing % 2 ? 1.f : -1.f;
        job.at.push_back(ToVec3(at));
        job.normal.push_back(normal);
        job.colour.push_back(0xFFFFE0A0u);   // MakeMesh takes it a little further to blue
        job.uv.push_back({middle.x, middle.y});
    });
    MakeMesh(pen, view.frame, {});
    job = {};
}

// ---- The states of a block ----
const Nbt::CompoundTag* StatesOf(const void* block)
{
    const auto& id = *reinterpret_cast<const Nbt::CompoundTag*>(static_cast<const std::byte*>(block) + Schem::kBlockSerializationId);
    if (id.vtable != tags.compound) return nullptr;
    const auto found = id.tags.find("states");
    return found != id.tags.end() && found->second.Holds(Nbt::Type::Compound) ? &found->second.Get<Nbt::CompoundTag>() : nullptr;
}
std::optional<std::int32_t> NumberIn(const Nbt::Value& v)
{
    using IntTag = Nbt::Opaque<Nbt::Type::Int, Schem::kIntTagSize>;
    if (v.Holds(Nbt::Type::Byte)) return static_cast<std::int32_t>(v.Get<Nbt::ByteTag>().data);
    if (!v.Holds(Nbt::Type::Int)) return {};
    std::int32_t out = 0;
    std::memcpy(&out, v.Get<IntTag>().raw + Schem::kIntTagValue, sizeof out);
    return out;
}

// The way a block of the palette faces, in the file's directions; nothing when it has no one front.
std::optional<Compare::Way> WayOfPalette(std::size_t i)
{
    if (view.waysKnown[i]) return view.ways[i];
    view.waysKnown[i] = 1;
    if (!view.blocks[i]) return {};
    const auto* states = StatesOf(view.blocks[i]);
    if (!states) return {};
    const auto* type = MyClientGame::WorldMap::BlockTypeOf(static_cast<const Block*>(view.blocks[i]));
    const std::string& name = type ? MyClientGame::WorldMap::MapBlockName(*type) : view.data.palette[i].name;
    for (const auto& [state, value] : states->tags) {
        if (!Compare::Directional(state)) continue;
        const auto way = value.Holds(Nbt::Type::String) ? Compare::WayOf(name, state, std::string_view(value.Get<Nbt::StringTag>().data))
                                                        : Compare::WayOf(name, state, NumberIn(value).value_or(-1));
        if (way) return view.ways[i] = way;
    }
    return {};
}
// The yellow and red cubes of a section, just outside the blocks they are about; an arrow on those that face the wrong way.
void MakeWarnings(Pen& pen, std::size_t n)
{
    view.warnStale[n] = 0;
    Bury(view.warnings[n]);
    Bury(view.arrows[n]);
    if (plain.Size() < 4) return;
    using Compare::Mark;
    const Plan::Uv middle{(plain.uv[0].x + plain.uv[2].x) / 2, (plain.uv[0].y + plain.uv[2].y) / 2};
    const Plan::Box3 b = view.grid.BoxOf(static_cast<int>(n));
    const auto marked = [&](int x, int y, int z) { return view.data.At(x, y, z) < 0 || !view.layers.Has(y) ? Mark::Unseen : view.marks[view.data.IndexOf(x, y, z)]; };
    const auto shows = [&](int x, int y, int z) { return Compare::Warns(marked(x, y, z)); };
    Job& job = view.job = {};
    const auto add = [&](const World::Vec3& at, int facing, std::uint32_t colour) {
        Schem::Vec4 normal{0.f, 0.f, 0.f, 0.f};
        (facing / 2 == 0 ? normal.x : facing / 2 == 1 ? normal.y : normal.z) = facing % 2 ? 1.f : -1.f;
        job.at.push_back(at);
        job.normal.push_back(normal);
        job.colour.push_back(colour);
        job.uv.push_back({middle.x, middle.y});
    };
    const auto each = [&](auto&& draw) {
        for (int x = b.x0; x < b.x1; ++x)
            for (int y = b.y0; y < b.y1; ++y)
                for (int z = b.z0; z < b.z1; ++z) {
                    if (!shows(x, y, z)) continue;
                    const Plan::Cell cell{x - b.x0, y - b.y0, z - b.z0};
                    const auto out = [cell](const Plan::Vertex& v) {   // a little outside the block
                        const auto away = [](float at, int from) { const float centre = float(from) + 0.5f; return centre + (at - centre) * 1.004f; };
                        return World::Vec3{away(v.x, cell.x), away(v.y, cell.y), away(v.z, cell.z)};
                    };
                    draw(x, y, z, cell, [&](int facing) { const auto next = Plan::NextTo({x, y, z}, facing); return shows(next.x, next.y, next.z); }, out);
                }
    };
    each([&](int x, int y, int z, const Plan::Cell& cell, auto&& hidden, auto&& out) {
        const std::uint32_t colour = marked(x, y, z) == Mark::Wrong ? 0x80202CFFu : 0x8018D8FFu;   // 0xAABBGGRR
        Plan::AddCube(plain, cell, hidden, [&](const Plan::Vertex& at, const Plan::Uv&, std::uint32_t, int facing) { if (facing >= 0) add(out(at), facing, colour); });
    });
    if (!job.at.empty()) MakeMesh(pen, view.warnings[n], view.turn, false);
    job = {};
    each([&](int x, int y, int z, const Plan::Cell& cell, auto&& hidden, auto&& out) {
        if (marked(x, y, z) != Mark::Facing) return;
        if (const auto way = WayOfPalette(static_cast<std::size_t>(view.data.At(x, y, z))))
            Plan::AddArrow(plain, cell, way->dir, way->both, hidden, [&](const Plan::Vertex& at, int facing) { add(out(at), facing, 0x80100C08u); });
    });
    if (!job.at.empty()) MakeMesh(pen, view.arrows[n], view.turn, false);
    job = {};
}

// The chunks under a section, so that its grass takes the right green.
bool ChunksThere(const Plan::Box3& b, const World::BlockPos& corner)
{
    const auto chunkAt = reinterpret_cast<ChunkAtFn>(Schem::At<void**>(realRegion, 0)[Schem::kSlotGetChunkAt]);
    bool there = true;
    const bool ok = Try([&] {
        for (const int x : {b.x0, b.x1 - 1})
            for (const int z : {b.z0, b.z1 - 1}) {
                const World::BlockPos at{corner.x + x, corner.y + b.y0, corner.z + z};
                there = there && chunkAt(realRegion, &at) != nullptr;
            }
    });
    if (!ok) Faulted("looking for a chunk");
    return ok && there;
}

// A slice of the section in work, or the next one. False: nothing to do now.
bool BuildSome(Pen& pen, const World::BlockPos& corner, const float eye[3], const Budget& budget)
{
    Job& job = view.job;
    const Plan::Cell origin{corner.x, corner.y, corner.z};
    if (job.section < 0) {
        if (!view.frameMade) { MakeFrame(pen); return true; }
        for (std::size_t i = 0; i < view.warnStale.size(); ++i)
            if (view.warnStale[i]) { MakeWarnings(pen, i); return true; }
        const std::uint64_t now = GetTickCount64();
        std::vector<char> skip = view.built;
        for (std::size_t i = 0; i < skip.size(); ++i) skip[i] = (skip[i] && !view.stale[i]) || now < view.notBefore[i];
        const int next = Plan::NextToBuild(view.grid, skip, origin, view.turn, eye, kReach);
        if (next < 0) return false;
        const auto n = static_cast<std::size_t>(next);
        const Plan::Box3 box = view.grid.BoxOf(next);
        bool any = false;
        for (int y = box.y0; y < box.y1; ++y) any = any || view.layers.Has(y);
        if (!any) { Bury(view.sections[n]); view.built[n] = 1; view.stale[n] = 0; return true; }
        if (view.vertices >= kMostVertices && !view.built[n]) {   // the farthest part gives way to a much nearer one
            const int last = Plan::FarthestBuilt(view.grid, view.built, origin, view.turn, eye);
            if (last < 0 || Plan::DistanceTo(Plan::BoundsOf(view.grid, last, origin, view.turn), eye) <=
                               Plan::DistanceTo(Plan::BoundsOf(view.grid, next, origin, view.turn), eye) + 16.f) {
                view.full = true;
                return false;
            }
            Bury(view.sections[static_cast<std::size_t>(last)]);
            view.built[static_cast<std::size_t>(last)] = 0;
            return true;
        }
        view.full = false;
        // The blocks are asked about as the file has them, only their finished vertices are turned round. So the whole
        // schematic counts as moved, for this section, to where the section itself stands: its chunks and biomes are there.
        const Plan::Cell low = Plan::LowOf(view.grid, next, view.turn);
        const World::BlockPos moved{corner.x + low.x - box.x0, corner.y, corner.z + low.z - box.z0};
        if (!ChunksThere(box, moved)) { view.notBefore[n] = now + 500; return true; }
        view.notBefore[n] = 0;
        view.stale[n] = 0;   // what changes from here on makes it stale again
        job = {};
        job.section = next;
        answers = {moved, view.layers, nullptr};
        if (!PointBuilder({moved.x + box.x0, moved.y + box.y0, moved.z + box.z0}, true)) { view.built[n] = 1; job = {}; return true; }
    }
    const Plan::Box3 box = view.grid.BoxOf(job.section);
    const int dx = box.x1 - box.x0, dy = box.y1 - box.y0, dz = box.z1 - box.z0, cells = dx * dy * dz;
    const Budget spent(0);
    if (job.next < cells) {
        const World::Vec3 offset{-float(answers.corner.x + box.x0), -float(answers.corner.y + box.y0), -float(answers.corner.z + box.z0)};
        if (!pen.Begin(offset)) return false;
        while (job.next < cells) {
            if (std::exchange(job.pointAgain, false) &&
                !PointBuilder({answers.corner.x + box.x0, answers.corner.y + box.y0, answers.corner.z + box.z0}, true)) {
                job.next = cells;   // what there is of it so far
                break;
            }
            BuildCell(pen, box, box.x0 + job.next / (dy * dz), box.y0 + job.next / dz % dy, box.z0 + job.next % dz);
            if (++job.next % 16 == 0 && (budget.Over() || cannot.load() != Files::Phase::Off)) break;
        }
        void* t = pen.Get();
        job.at.insert(job.at.end(), Schem::Positions(t).begin(), Schem::Positions(t).end());
        job.normal.insert(job.normal.end(), Schem::Normals(t).begin(), Schem::Normals(t).end());
        job.colour.insert(job.colour.end(), Schem::Colors(t).begin(), Schem::Colors(t).end());
        job.uv.insert(job.uv.end(), Schem::Uvs(t).begin(), Schem::Uvs(t).end());
        pen.Abandon();
    }
    if (job.next >= cells) {
        const auto n = static_cast<std::size_t>(job.section);
        Section made;   // the old one stays on the screen until this one is there
        if (!job.at.empty()) MakeMesh(pen, made, view.turn);
        Bury(view.sections[n]);
        view.sections[n] = made;
        view.built[n] = 1;
        view.buildMs += job.ms - spent.LeftMs();
        ++view.builds;
        job = {};
    } else {
        job.ms -= spent.LeftMs();
    }
    return true;
}

// ---- Comparing with the world ----
bool SameValue(const Nbt::Value& a, const Nbt::Value& b)
{
    if (a.storage.index() != b.storage.index()) return false;
    if (a.Holds(Nbt::Type::String)) return a.Get<Nbt::StringTag>().data == b.Get<Nbt::StringTag>().data;
    return NumberIn(a) == NumberIn(b);
}
// Is this direction what the schematic wants there, as it is mirrored and turned?
bool SameTurned(std::string_view block, std::string_view state, const Nbt::Value& wanted, const Nbt::Value& there, Plan::Turn turn)
{
    if (wanted.storage.index() != there.storage.index()) return false;
    if (wanted.Holds(Nbt::Type::String)) {
        const auto want = Compare::TurnedText(block, state, wanted.Get<Nbt::StringTag>().data, turn);
        return !want || *want == there.Get<Nbt::StringTag>().data;
    }
    const auto number = NumberIn(wanted);
    if (!number) return true;
    const auto want = Compare::TurnedNumber(block, state, *number, turn);
    return !want || want == NumberIn(there);
}
// Placed the same way? States of a block that cannot be read count as the same: no yellow without a reason.
Compare::Mark StatesMark(std::string_view block, const void* wanted, const void* there, Plan::Turn turn)
{
    using Compare::Mark;
    const auto *a = StatesOf(wanted), *b = StatesOf(there);
    if (!a || !b) return Mark::Right;
    Mark out = Mark::Right;
    for (const auto& [name, value] : a->tags) {
        if (Compare::OfTheWorld(name, block)) continue;
        const auto other = b->tags.find(name);
        if (other == b->tags.end()) continue;
        const bool way = Compare::Directional(name);
        if (way ? SameTurned(block, name, value, other->second, turn) : SameValue(value, other->second)) continue;
        if (way) return Mark::Facing;
        out = Mark::Turned;
    }
    return out;
}
Compare::Mark JudgeCell(int palette, const void* there, Plan::Turn turn)
{
    const auto i = static_cast<std::size_t>(palette);
    const void* wanted = view.blocks[i];
    if (there == wanted && turn.Plain()) return Compare::Mark::Right;   // in a turned one, the same block may face the wrong way
    if (there == air) return Compare::PistonArm(view.data.palette[i].name) ? Compare::Mark::Right : Compare::Mark::Missing;
    const auto known = judged.find({palette, there});
    if (known != judged.end()) return known->second;
    namespace Map = MyClientGame::WorldMap;
    const auto* type = Map::BlockTypeOf(static_cast<const Block*>(there));
    if (!type) return Compare::Mark::Unseen;
    const auto* wantedType = wanted ? Map::BlockTypeOf(static_cast<const Block*>(wanted)) : nullptr;
    const std::string& name = wantedType ? Map::MapBlockName(*wantedType) : view.data.palette[i].name;
    const auto mark = Compare::Judge(name, Map::MapBlockName(*type), false, [&] { return wanted ? StatesMark(name, wanted, there, turn) : Compare::Mark::Right; });
    if (judged.size() > 20000) judged.clear();
    judged.emplace(Pair{palette, there}, mark);
    return mark;
}
void SetMark(std::size_t section, std::size_t cell, int palette, Compare::Mark mark)
{
    using Compare::Mark;
    Mark& kept = view.marks[cell];
    if (kept == mark || mark == Mark::Unseen) return;
    const Mark old = std::exchange(kept, mark);
    const auto count = [&](Mark m, std::uint32_t by) {
        if (m == Mark::Right) { view.right += by; view.placed[static_cast<std::size_t>(palette)] += by; view.placedChanged = true; }
        if (m == Mark::Turned || m == Mark::Facing) view.turned += by;
        if (m == Mark::Wrong) view.wrong += by;
        if (m != Mark::Unseen) view.compared += by;
    };
    count(old, ~std::uint32_t{0});   // one less
    count(mark, 1);
    if ((old == Mark::Right) != (mark == Mark::Right)) { view.stale[section] = 1; view.restUntil = 0; }
    if (Compare::Warns(old) || Compare::Warns(mark)) { view.warnStale[section] = 1; view.restUntil = 0; }
}
// The game's chunks under a section, where it stands.
bool ChunksUnder(const Plan::Bounds& b)
{
    const auto chunkAt = reinterpret_cast<ChunkAtFn>(Schem::At<void**>(realRegion, 0)[Schem::kSlotGetChunkAt]);
    for (const int x : {static_cast<int>(b.lo[0]), static_cast<int>(b.hi[0]) - 1})
        for (const int z : {static_cast<int>(b.lo[2]), static_cast<int>(b.hi[2]) - 1}) {
            const World::BlockPos at{x, static_cast<int>(b.lo[1]), z};
            if (!chunkAt(realRegion, &at)) return false;
        }
    return true;
}
void CompareSome(const Plan::Cell& origin, const float eye[3], const Budget& budget)
{
    Comparing& c = comparing;
    if (c.at >= c.order.size()) {   // a new round: near parts always, the rest now and then
        const std::uint64_t now = GetTickCount64();
        if (now < c.restUntil) return;
        const float reach = c.round++ % 8 == 0 ? kReach : kCompareNear;
        c.order.clear();
        for (const int i : Plan::FarToNear(view.grid, origin, view.turn, eye))
            if (Plan::DistanceTo(Plan::BoundsOf(view.grid, i, origin, view.turn), eye) <= reach) c.order.push_back(i);
        std::reverse(c.order.begin(), c.order.end());
        c.at = 0;
        c.cell = 0;
        c.restUntil = now + 150;
        if (c.order.empty()) return;
    }
    const bool ok = Try([&] {
        while (c.at < c.order.size()) {
            const int section = c.order[c.at];
            const Plan::Box3 b = view.grid.BoxOf(section);
            const int dx = b.x1 - b.x0, dy = b.y1 - b.y0, dz = b.z1 - b.z0, cells = dx * dy * dz;
            if (c.cell < cells && ChunksUnder(Plan::BoundsOf(view.grid, section, origin, view.turn))) {
                for (; c.cell < cells; ++c.cell) {
                    if (c.cell % 64 == 63 && budget.Over()) { ++c.cell; return; }
                    const int x = b.x0 + c.cell / (dy * dz), y = b.y0 + c.cell / dz % dy, z = b.z0 + c.cell % dz;
                    const int palette = view.data.At(x, y, z);
                    if (palette < 0 || view.data.palette[static_cast<std::size_t>(palette)].Nothing()) continue;
                    const Plan::Cell at = Plan::TurnCell({x, y, z}, view.turn, view.data.sx, view.data.sz);
                    const World::BlockPos pos{origin.x + at.x, origin.y + at.y, origin.z + at.z};
                    const void* there = MyClientGame::WorldMap::BlockAt(*realRegion, World::GamePos(pos));
                    if (there) SetMark(static_cast<std::size_t>(section), view.data.IndexOf(x, y, z), palette, JudgeCell(palette, there, view.turn));
                }
            }
            ++c.at;
            c.cell = 0;
        }
    });
    if (!ok) { Faulted("comparing with the world"); c = {}; c.restUntil = GetTickCount64() + 5000; }
}

// ---- Every frame ----
void StartReading(const Files::Request& r)
{
    Unload();
    view.load = r.load;
    if (!r.load || !r.path[0]) return;
    view.phase = Files::Phase::Reading;
    view.startedAt = GetTickCount64();
    reading.store(true);
    try {
        std::thread(ReadFile, std::wstring(reinterpret_cast<const wchar_t*>(r.path)), r.load).detach();
    } catch (...) {
        reading.store(false);
        view.phase = Files::Phase::Failed;
        view.error = Files::Error::NoFile;
    }
}
void TakeRead()
{
    std::unique_ptr<Loaded> done;
    {
        std::lock_guard guard(readMutex);
        done = std::move(readDone);
    }
    if (!done || done->load != view.load || view.phase != Files::Phase::Reading) return;
    if (done->error != Files::Error::None) {
        view.phase = Files::Phase::Failed;
        view.error = done->error;
        MyClientLog::Get().warn("Schematic: not read ({})", Files::ErrorText(done->error));
        return;
    }
    view.data = std::move(done->data);
    view.used = std::move(done->used);
    const std::size_t palette = view.data.palette.size();
    view.blocks.assign(palette, nullptr);
    view.kinds.assign(palette, Kind::Unknown);
    view.renderLayers.assign(palette, 0);
    view.grass.assign(palette, 0);
    view.snow.assign(palette, 0);
    view.ways.assign(palette, {});
    view.waysKnown.assign(palette, 0);
    for (std::size_t i = 0; i < palette; ++i) {
        const std::string& name = view.data.palette[i].name;
        view.grass[i] = name == "minecraft:grass_block" || name == "minecraft:grass";
        view.snow[i] = name == "minecraft:snow" || name == "minecraft:snow_layer";
    }
    view.grid = Plan::Grid(view.data.sx, view.data.sy, view.data.sz);
    const auto count = static_cast<std::size_t>(view.grid.Count());
    view.sections.assign(count, {});
    view.warnings.assign(count, {});
    view.arrows.assign(count, {});
    view.stale.assign(count, 0);
    view.warnStale.assign(count, 0);
    view.marks.assign(view.data.cells.size(), Compare::Mark::Unseen);
    view.placed.assign(palette, 0);
    view.placedChanged = true;
    view.built.assign(count, 0);
    view.notBefore.assign(count, 0);
    view.phase = Files::Phase::Building;
    MyClientLog::Get().info("Schematic: read {}x{}x{}, {} kinds of block, {} sections, in {} ms", view.data.sx, view.data.sy, view.data.sz,
                            palette, count, GetTickCount64() - view.startedAt);
}
// How much of what is near enough, and in loaded chunks, is built. The far parts give their memory back.
void LookOver(const Plan::Cell& origin, const float eye[3])
{
    view.reached = view.reachedBuilt = view.standIns = 0;
    for (int i = 0; i < view.grid.Count(); ++i) {
        const auto n = static_cast<std::size_t>(i);
        const float d = Plan::DistanceTo(Plan::BoundsOf(view.grid, i, origin, view.turn), eye);
        if (d < kReach) { if (view.built[n] || !view.notBefore[n]) { ++view.reached; view.reachedBuilt += view.built[n] ? 1u : 0u; } }
        else if (d > kForget && view.built[n]) { Bury(view.sections[n]); view.built[n] = 0; }
    }
    for (std::size_t i = 0; i < view.kinds.size(); ++i)
        view.standIns += view.blocks[i] && (view.kinds[i] == Kind::StandIn || view.kinds[i] == Kind::Broken) ? 1u : 0u;
}

struct Seen {
    bool on = false;
    float eye[3]{};
    Files::Request want{};
} seen;   // what this frame draws

void Step(ScreenContext& screen, Files::Status& out)
{
    const std::uint64_t now = GetTickCount64();
    const auto client = MyClientGame::Client();
    LocalPlayer* player = client ? Calls::LocalPlayerOf(*client) : nullptr;
    LevelRenderer* renderer = client ? MyClientGame::getLevelRenderer(*client) : nullptr;
    BlockSource* real = player && renderer ? MyClientGame::WorldMap::ClientRegion(*client) : nullptr;
    World::Motion motion;
    if (!real || !World::MotionOf(World::AsActor(World::AsPlayer(*player)), motion)) {
        if (realRegion || view.made) Forget();
        return;
    }
    const World::Box& body = *motion.box;
    out.inWorld = 1;
    out.feetX = static_cast<std::int32_t>(std::floor((body.min.x + body.max.x) / 2));
    out.feetY = static_cast<std::int32_t>(std::floor(body.min.y + 0.01f));
    out.feetZ = static_cast<std::int32_t>(std::floor((body.min.z + body.max.z) / 2));

    Files::Request want;
    {
        std::lock_guard guard(shareMutex);
        want = request;
    }
    if (want.load != view.load && !reading.load()) StartReading(want);
    TakeRead();
    if (view.phase != Files::Phase::Building && view.phase != Files::Phase::Shown) return;

    // Another world or dimension: its blocks, chunks and biomes are other ones.
    if (real != realRegion || Schem::At<const void*>(real, Schem::kRegionLevel) != realLevel ||
        Schem::At<const void*>(real, Schem::kRegionDimension) != realDimension) {
        Forget();
        if (!TakeRegion(*real)) { Stop("the world is not the class this was made for"); return; }
    }
    const void* texture = Schem::AtlasClientTexture(*renderer).get();
    if (!texture) return;
    if (newTextures.exchange(false) || texture != atlas) {   // the block pictures moved
        atlas = texture;
        DropMeshes();
        shapesMade = false;
    }
    if (const Plan::Turn turn(static_cast<Plan::Mirror>(want.mirror), static_cast<int>(want.rotation)); !(turn == view.turn)) {
        view.turn = turn;
        DropMarks();
        DropMeshes();
    }
    const int feet = view.follow.Next(out.feetY, want.y, view.data.sy, now);
    ShowLayers(Plan::LayersOf(want.layer, want.below != 0, feet, view.data.sy));

    const World::BlockPos corner{want.x, want.y, want.z};
    const float eye[3] = {motion.position->x, motion.position->y, motion.position->z};
    const Plan::Cell origin{corner.x, corner.y, corner.z};
    if (origin.x != view.comparedAt.x || origin.y != view.comparedAt.y || origin.z != view.comparedAt.z) { view.comparedAt = origin; DropMarks(); }
    if (view.made == view.blocks.size() && air) CompareSome(origin, eye, Budget(kCompareMs));
    if (now >= view.restUntil) {
        const Budget budget(kBuildMs);
        bool more = true;
        if (MakeBuilder() && MakeBlocks(budget)) {
            Pen pen(screen);
            if (pen.Take() && MakeShapes(pen) && ProbeBlocks(pen, corner, budget))
                while (more && !budget.Over() && cannot.load() == Files::Phase::Off) more = BuildSome(pen, corner, eye, budget);
        }
        LookOver({corner.x, corner.y, corner.z}, eye);
        if (!more) view.restUntil = now + 100;
    }
    out.sizeX = view.data.sx;
    out.sizeY = view.data.sy;
    out.sizeZ = view.data.sz;
    out.feetLayer = feet + 1;
    out.sections = view.reached;
    out.built = view.reachedBuilt;
    out.standIns = view.standIns;
    out.right = view.right;
    out.turned = view.turned;
    out.wrong = view.wrong;
    out.compared = view.compared;
    const bool whole = view.probed == view.blocks.size() && shapesMade && (view.reachedBuilt == view.reached || view.full);
    view.phase = whole ? Files::Phase::Shown : Files::Phase::Building;
    if (whole && !view.shownLogged) {
        view.shownLogged = true;
        MyClientLog::Get().info("Schematic (test337): shown {} ms after Load; {} sections built, {} vertices, {:.2f} ms of work each; "
                                "unknown blocks {}, stand-ins {}, limit reached {}",
                                now - view.startedAt, view.builds, view.vertices, view.builds ? view.buildMs / view.builds : 0.0,
                                view.unknown, out.standIns, view.full);
    }
    seen.on = !want.hidden;
    seen.want = want;
}

// ---- Drawing ----
double drawMs = 0, drawMostMs = 0;
std::uint64_t drawn = 0, drawnCalls = 0, drawLoggedAt = 0, drawnFrame = 0;
alignas(16) std::byte noMetadata[Schem::kRenderMetadataSize]{};   // dragon::RenderMetadata: id 0, no offscreen capture

void DrawAll(BaseActorRenderContext& context, mce::MeshContext& mesh)
{
    const void* impl = Draw::ImplOf(context);
    if (!impl) return;
    const World::Vec3 camera = Draw::CameraPositionIn(impl);
    const float eye[3] = {camera.x, camera.y, camera.z};
    if (eye[0] == 0.f && eye[1] == 0.f && eye[2] == 0.f) return;
    mce::Camera& cam = Draw::CameraOf(mesh);
    MatrixStack& worldStack = Draw::WorldStack(cam);
    if (Draw::MatricesOf(worldStack).empty() || Draw::MatricesOf(Draw::ViewStack(cam)).empty()) return;
    const float* look = Draw::Top(Draw::ViewStack(cam)).m;   // column-major
    const float forward[3] = {-look[2], -look[6], -look[10]};

    const Plan::Cell origin{seen.want.x, seen.want.y, seen.want.z};
    // From the farthest to the nearest; sorted again when the eye has moved by a few blocks.
    static std::vector<int> order;
    static float orderEye[3]{};
    static Plan::Cell orderOrigin{};
    static std::uint32_t orderFor = 0;
    static Plan::Turn orderTurn;
    float moved = 0;
    for (int a = 0; a < 3; ++a) moved += std::fabs(eye[a] - orderEye[a]);
    if (orderFor != view.load || !(orderTurn == view.turn) || order.size() != view.sections.size() || moved > 4.f || orderOrigin.x != origin.x ||
        orderOrigin.y != origin.y || orderOrigin.z != origin.z) {
        order = Plan::FarToNear(view.grid, origin, view.turn, eye);
        std::copy_n(eye, 3, orderEye);
        orderOrigin = origin;
        orderFor = view.load;
        orderTurn = view.turn;
    }

    float* colour = Schem::ConstantValues(mesh, Schem::kActorChangeColor);
    float* overlay = Schem::ConstantValues(mesh, Schem::kActorOverlay);
    float* tileLight = Schem::ConstantValues(mesh, Schem::kActorTileLight);
    if (!colour || !overlay || !tileLight) return;
    float savedColour[4], savedOverlay[4], savedLight[4];
    std::copy_n(colour, 4, savedColour);
    std::copy_n(overlay, 4, savedOverlay);
    std::copy_n(tileLight, 4, savedLight);
    Ghost::NoOverlay(overlay);
    Ghost::SteadyTileLight(savedLight, tileLight);
    Draw::Matrix& world = Draw::Top(worldStack);
    const Draw::Matrix saved = world;
    ItemInHandRenderer& items = Schem::ItemsOf(context);
    const auto& metadata = *reinterpret_cast<const dragon::RenderMetadata*>(noMetadata);
    // The yellow and red cubes come first: after the samples, the depth of a block still to be placed would hide those behind it.
    const auto drawEach = [&](const std::vector<Section>& sections, float opacity, float nearer) {
        float marked[4];
        Ghost::MarkedChangeColor(opacity, marked);
        std::copy_n(marked, 4, colour);
        for (const int i : order) {
            const Section& s = sections[static_cast<std::size_t>(i)];
            if (!s.call || !Plan::InView(view.grid, i, origin, view.turn, eye, forward)) continue;
            if (Plan::DistanceTo(Plan::BoundsOf(view.grid, i, origin, view.turn), eye) > kReach) continue;
            const Plan::Cell at = Plan::DrawOffset(view.grid.BoxOf(i), view.turn, view.data.sx, view.data.sz);
            world = Schem::Moved(float(double(origin.x + at.x) - eye[0]), float(double(origin.y + at.y) - eye[1]), float(double(origin.z + at.z) - eye[2]), nearer);
            Draw::MarkDirty(worldStack);
            drawObject(items, context, *reinterpret_cast<const ItemRenderCall*>(s.call), metadata);
            ++drawnCalls;
        }
    };
    drawEach(view.warnings, kWarnOpacity, Plan::kBefore);
    drawEach(view.arrows, kArrowOpacity, Plan::kArrowBefore);
    // Twice: the first, with nothing to see, only leaves the nearest surface's depth; the second colours that surface
    // alone, so that a see-through wall does not show its own inside.
    drawEach(view.sections, 0.f, Plan::kBehindUnseen);
    drawEach(view.sections, float(seen.want.opacity) / 100.f, Plan::kBehind);
    const Plan::Cell size = Plan::SizeOf(view.turn, view.data.sx, view.data.sz);
    const Plan::Bounds all{{float(origin.x), float(origin.y), float(origin.z)},
                           {float(origin.x + size.x), float(origin.y + view.data.sy), float(origin.z + size.z)}};
    if (view.frame.call && Plan::DistanceTo(all, eye) <= kReach) {
        float marked[4];
        Ghost::MarkedChangeColor(kFrameOpacity, marked);
        std::copy_n(marked, 4, colour);
        world = Schem::Moved(float(double(origin.x) - eye[0]), float(double(origin.y) - eye[1]), float(double(origin.z) - eye[2]), Plan::kBehind);
        Draw::MarkDirty(worldStack);
        drawObject(items, context, *reinterpret_cast<const ItemRenderCall*>(view.frame.call), metadata);
        ++drawnCalls;
    }
    std::copy_n(savedColour, 4, colour);
    std::copy_n(savedOverlay, 4, overlay);
    std::copy_n(savedLight, 4, tileLight);
    world = saved;
    Draw::MarkDirty(worldStack);
}

// test193: the held-item path draws with ItemInHandTextured whatever material it is given: alpha = texture alpha x
// MatColor.w, and the game never sets MatColor there. Our draws mark CHANGE_COLOR; here ChangeColor becomes white and
// MatColor (1, 1, 1, alpha). Any other call goes straight through (one compare).
// The setter has another form from 26.70.3 on; only the hook of this game's form is ever installed (HookUniform).
MYCLIENT_STATIC_HOOK(SchemUniformByNameHook, MyClientHook::Priority::Normal, MyClientGame::Target(UniformSetSymbol), void*,
                     unsigned char* instance, void* placeOut, std::uint64_t const* name, Ghost::ValueByName const* value)
{
    return Ghost::SetByName([](auto... a) { return origin(a...); }, instance, placeOut, name, value);
}
MYCLIENT_STATIC_HOOK(SchemUniformHook, MyClientHook::Priority::Normal, MyClientGame::Target(UniformSetSymbol), void,
                     unsigned char* instance, std::uint16_t const* index, Ghost::ValueByPlace const* value)
{
    Ghost::SetByPlace([](auto... a) { origin(a...); }, instance, index, value);
}
MyClientHook::HookRest uniformRest;   // Poll's thread only
bool HookUniform()
{
    if (!MyClientGame::Target(UniformSetSymbol)) return false;
    if constexpr (Schem::kUniformByName) return SchemUniformByNameHook::hook() == 0;
    else return SchemUniformHook::hook() == 0;
}

// After the game's block entities, once a frame, outside the UI and the first-person pass.
MYCLIENT_TYPE_INSTANCE_HOOK(SchemBlockEntitiesHook, MyClientHook::Priority::Normal, LevelRendererCameraGate,
                            MyClientGame::Symbol{BlockEntitiesSymbol}, void, BaseActorRenderContext& context, bool alphaLayer)
{
    origin(context, alphaLayer);
    if (!wanted.load(std::memory_order_relaxed) || cannot.load(std::memory_order_relaxed) != Files::Phase::Off) return;
    itemRenderer.store(&Schem::ItemsOf(context), std::memory_order_relaxed);
    const std::uint64_t frame = frames.load(std::memory_order_relaxed);
    if (!seen.on || leftWorld.load() || frame == drawnFrame || !view.vertices) return;
    mce::MeshContext& mesh = Draw::MeshOf(Draw::ScreenOf(context));
    if (Draw::DrawingUI(mesh) || Draw::DrawingFirstPerson(mesh)) return;
    drawnFrame = frame;
    const Budget clock(0);
    if (!Try([&] { DrawAll(context, mesh); })) { Faulted("drawing"); Stop("a fault while drawing"); return; }
    const double ms = -clock.LeftMs();
    drawMs += ms;
    drawMostMs = std::max(drawMostMs, ms);
    ++drawn;
    const std::uint64_t now = GetTickCount64();
    if (now - drawLoggedAt >= 30000) {   // test337
        drawLoggedAt = now;
        MyClientLog::Get().info("Schematic (test337): drawing took {:.3f} ms a frame (most {:.3f}), {:.0f} calls, {} vertices", drawMs / double(drawn),
                                drawMostMs, double(drawnCalls) / double(drawn), view.vertices);
        drawMs = drawMostMs = 0;
        drawn = drawnCalls = 0;
    }
}

// The first time the module is on.
void Prepare()
{
    static bool tried = false;
    if (tried) return;
    tried = true;
    (void)SchemUniformHook::_AutoHookCount; (void)SchemUniformByNameHook::_AutoHookCount; (void)SchemBlockEntitiesHook::_AutoHookCount;
    const auto* image = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
    if (GameRva::FindExe(nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage) != Schem::kExe) {
        cannot.store(Files::Phase::Unsupported);
        return;
    }
    using MyClientGame::ResolveFunction;
    game.tryGetBlock = ResolveFunction<TryGetBlockFn>(
        "?tryGetBlockFromNBT@BlockSerializationUtils@@YA?AU?$pair@W4NBTState@BlockSerializationUtils@@PEBVBlock@@@std@@AEBVCompoundTag@@PEAUNbtToBlockCache@1@@Z");
    game.itemBlock = ResolveFunction<ItemBlockFn>(
        "?_tessellateBlockItem@ItemInHandRenderer@@QEAAXAEAVTessellator@@AEAVBlockTessellator@@AEBVBlock@@AEBUFrameLightingModelCapabilities@framebuilder@mce@@@Z");
    game.end = ResolveFunction<EndFn>(
        "?end@Tessellator@@QEAA?AVMesh@mce@@W4UploadMode@1@V?$basic_string_view@DU?$char_traits@D@std@@@std@@W4SupplementaryFieldAutoGenerationMode@@@Z");
    game.makeBuilder = ResolveFunction<MakeBuilderFn>("MyClient::BlockTessellator::BlockTessellator(region)");
    game.setRegion = ResolveFunction<SetRegionFn>("MyClient::BlockTessellator::setRegion(region)");
    game.tessellate = ResolveFunction<TessellateFn>("MyClient::BlockTessellator::tessellateInWorld(tessellator, block, position, cached)");
    game.begin = ResolveFunction<BeginFn>("MyClient::Tessellator::begin()");
    game.meshEnd = ResolveFunction<MeshEndFn>("MyClient::mce::Mesh::~Mesh()");
    game.renderLayer = ResolveFunction<RenderLayerFn>("MyClient::RenderLayerOf(block)");
    game.biomeArea = ResolveFunction<BiomeAreaFn>("MyClient::BlockSource::biomeArea(out, position, 16, 4)");
    game.tintTake = ResolveFunction<TintTakeFn>("MyClient::BiomeTintCache::take(area)");
    game.tintFill = ResolveFunction<TintFillFn>("MyClient::BiomeTintCache::fill(origin, function)");
    const bool tagsFound = FindTags();
    const bool scene = sceneHook && sceneHook();
    const bool draw = drawObject && MyClientGame::Target(BlockEntitiesSymbol) && SchemBlockEntitiesHook::hook() == 0;
    const bool uniform = HookUniform();
    if (uniform) uniformRest.Installed();
    MyClientLog::Get().info("Schematic: functions={} tags={} sceneHook={} drawHook={} ghostHook={}", game.All(), tagsFound, scene, draw, uniform);
    if (!game.All() || !tagsFound || !scene || !draw || !uniform) Stop("something it needs is missing in this game");
}

Files::Channel channel;
}  // namespace

void Install(DrawObject draw, bool (*scene)())
{
    drawObject = draw;
    sceneHook = scene;
}

void Poll(unsigned long long now)
{
    static unsigned long long polledAt = 0, openAgainAt = 0;
    if (now - polledAt < 50) return;
    polledAt = now;
    const DWORD pid = GetCurrentProcessId();
    if (!channel.IsOpen()) {
        if (now < openAgainAt) return;
        openAgainAt = now + 10000;
        if (!channel.Open(pid, true)) {
            static bool told = false;
            if (!std::exchange(told, true))
                MyClientLog::Get().warn("Schematic unavailable: shared memory could not be created (Windows error {}).", GetLastError());
            return;
        }
    }
    Files::Request wants{};
    bool on = false;
    if (!channel.Read(pid, now, wants, on)) return;
    if (on) {
        {
            std::lock_guard guard(shareMutex);
            request = wants;
        }
        Prepare();
    }
    using Rest = MyClientHook::HookRest::Do;
    if (const auto rest = uniformRest.Next(on, now); rest != Rest::Nothing) {
        if constexpr (Schem::kUniformByName) SchemUniformByNameHook::setJump(rest == Rest::Enable);
        else SchemUniformHook::setJump(rest == Rest::Enable);
    }
    wanted.store(on);
    if (!on) return;
    Files::Status now_{};
    static std::vector<std::uint32_t> counts;
    static std::map<std::string, std::uint32_t> carried;
    static bool countsWait = false, carriedWait = false;
    {
        std::lock_guard guard(shareMutex);
        now_ = status;
        if (std::exchange(placedNew, false)) { counts = placedShare; countsWait = true; }
        if (std::exchange(carriedNew, false)) { carried = carriedShare; carriedWait = true; }
    }
    const auto stopped = cannot.load();
    if (stopped != Files::Phase::Off) now_.phase = static_cast<std::uint32_t>(stopped);
    now_.at = now;
    if (channel.Publish(pid, now_, countsWait ? &counts : nullptr, carriedWait ? &carried : nullptr)) countsWait = carriedWait = false;
}

void Frame(ScreenContext& screen)
{
    frames.fetch_add(1, std::memory_order_relaxed);
    const bool left = leftWorld.exchange(false);
    seen.on = false;
    if (!game.meshEnd || cannot.load() == Files::Phase::Unsupported) return;
    if (!grave.empty() && cannot.load() == Files::Phase::Off) Sweep();
    if (left) { Forget(); return; }
    if (!wanted.load() || cannot.load() != Files::Phase::Off) {
        if (view.load && !reading.load()) Unload();
        return;
    }
    Files::Status out{};
    if (!Try([&] { Step(screen, out); })) { Faulted("working"); Stop("a fault outside the block code"); return; }
    out.phase = static_cast<std::uint32_t>(view.phase);
    out.load = view.load;
    out.error = static_cast<std::uint32_t>(view.error);
    out.unknown = view.unknown;
    out.full = view.full ? 1 : 0;
    std::lock_guard guard(shareMutex);
    status = out;
    if (std::exchange(view.placedChanged, false)) { placedShare = view.placed; placedNew = true; }
}

bool Wanted() { return wanted.load(std::memory_order_relaxed) && cannot.load() == Files::Phase::Off; }
void Carries(std::map<std::string, std::uint32_t> items)
{
    std::lock_guard guard(shareMutex);
    if (items == carriedShare) return;
    carriedShare = std::move(items);
    carriedNew = true;
}
void LeftWorld() { leftWorld.store(true); }
std::string StatesText(const Block& block)
{
    std::string out;
    const auto* states = FindTags() ? StatesOf(&block) : nullptr;
    if (!states) return out;
    for (const auto& [name, value] : states->tags) {
        const auto number = NumberIn(value);
        const std::string text = number ? std::to_string(*number) : value.Holds(Nbt::Type::String) ? value.Get<Nbt::StringTag>().data : std::string{};
        if (text.empty() || out.size() + name.size() + text.size() + 2 > 250) continue;
        if (!out.empty()) out += ',';
        out += name + "=" + text;
    }
    return out;
}
void TexturesChanged() { newTextures.store(true); }

}  // namespace MyClientSchematicView
