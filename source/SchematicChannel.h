#pragma once
// Schematic: the HUD says which file to show and where, the DLL says how far it is (design 2026-11-17 §5; the DLL reads
// the file itself, so only its path goes over).
// Own mapping (MyClient.Schematic.v3.<pid>, the DLL creates it), so an older DLL or HUD only loses this feature.
//   HUD -> DLL: wantedAt (the module is on; refreshed every HUD tick, stale after WantedMs) and `want`.
//   DLL -> HUD: `now` and `placed`, a few times a second.
// v2 (test347): what stands in the world, compared with the schematic; what the player carries (`held`).
// v3 (test357): the turn, one layer or all under it, hidden; how big it is and which layer shows.
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

namespace MyClientSchematic {
constexpr std::uint32_t Magic = 0x4d435343, Version = 3;   // "MCSC"
constexpr std::uint64_t WantedMs = 1000, StaleMs = 2000;
constexpr int MaxPathChars = 520, MaxKinds = 4096, MaxHeld = 256;   // MaxKinds: as many as SchematicFile.h reads (MaxPalette)

struct Request {
    std::uint32_t load;            // goes up for each Load (0 = nothing to show): the file is read again
    std::int32_t x, y, z;          // where its lowest corner stands
    std::uint32_t mirror;          // 0 none, 1 X, 2 Z
    std::uint32_t rotation;        // quarters, clockwise seen from above, after the mirror
    std::int32_t layer;            // 0 all, -1 the one at the player's feet, 1.. counted from the lowest
    std::uint32_t below;           // with a layer: what is under it too
    std::uint32_t hidden;          // read and compared, but not drawn
    std::uint32_t opacity;         // percent
    char16_t path[MaxPathChars];   // the file, whole path
};
enum class Phase : std::uint32_t { Off, Reading, Building, Shown, Failed, Unsupported, Stopped };
struct Status {
    std::uint64_t at;              // when the DLL wrote this (0 = never)
    std::uint32_t phase, load;     // Phase; the load it is about
    std::uint32_t error;           // MyClientSchematic::Error when Failed
    std::uint32_t built, sections; // how much of what is near enough is built
    std::uint32_t unknown;         // kinds of block this game does not know
    std::uint32_t standIns;        // kinds of block shown as a glass cube (chests, signs, ...)
    std::uint32_t full;            // the vertex limit is reached: only the nearest part is shown
    std::int32_t feetX, feetY, feetZ;   // the block the player stands in
    std::uint32_t inWorld;         // the feet are known
    std::uint32_t compared;        // cells of the schematic whose place in the world was looked at; of those:
    std::uint32_t right, turned, wrong;
    std::int32_t sizeX, sizeY, sizeZ;   // of the file, as it was saved; 0 = not read yet
    std::int32_t feetLayer;        // the layer the feet are in, from 1; 0 = above or below the schematic
};
struct Held {                      // an item the player carries, shulker boxes included
    char name[44];                 // without "minecraft:"
    std::uint32_t count;
};
struct Shared {
    std::uint32_t magic, version, size, pid;
    std::uint64_t wantedAt;
    Request want;
    Status now;
    std::uint32_t placedLoad, pad; // the load `placed` is about
    std::uint32_t placed[MaxKinds];   // right blocks in the world, by the file's palette number
    std::uint32_t heldCount, pad2;
    Held held[MaxHeld];
};
static_assert(sizeof(Request) == 1080 && sizeof(Status) == 88 && sizeof(Held) == 48 && sizeof(Shared) == 1208 + 4 * MaxKinds + 48 * MaxHeld);
static_assert(offsetof(Shared, want) == 24 && offsetof(Shared, now) == 1104 && offsetof(Shared, placedLoad) == 1192 && offsetof(Shared, placed) == 1200 &&
              offsetof(Shared, heldCount) == 17584 && offsetof(Shared, held) == 17592);
static_assert(std::is_trivially_copyable<Shared>::value);

inline bool Valid(const Shared& data, std::uint32_t pid)
{
    return data.magic == Magic && data.version == Version && data.size == sizeof(Shared) && data.pid == pid;
}
inline void Reset(Shared& data, std::uint32_t pid)
{
    std::memset(&data, 0, sizeof data);
    data.magic = Magic; data.version = Version; data.size = sizeof(Shared); data.pid = pid;
}
inline bool Fresh(std::uint64_t at, std::uint64_t now, std::uint64_t limit) { return at != 0 && at <= now && now - at <= limit; }

inline void SetPlaced(Shared& data, std::uint32_t load, const std::vector<std::uint32_t>& placed)
{
    const std::size_t n = std::min<std::size_t>(placed.size(), MaxKinds);
    std::copy_n(placed.begin(), n, data.placed);
    std::fill(data.placed + n, data.placed + MaxKinds, 0u);
    data.placedLoad = load;
}
inline std::vector<std::uint32_t> PlacedOf(const Shared& data, std::uint32_t load)
{
    return load && data.placedLoad == load ? std::vector<std::uint32_t>(data.placed, data.placed + MaxKinds) : std::vector<std::uint32_t>{};
}
inline void SetHeld(Shared& data, const std::map<std::string, std::uint32_t>& held)
{
    std::uint32_t n = 0;
    for (const auto& [name, count] : held) {
        if (n == MaxHeld) break;
        if (name.empty() || name.size() >= sizeof(Held::name) || !count) continue;
        Held& h = data.held[n++];
        std::memset(&h, 0, sizeof h);
        std::memcpy(h.name, name.data(), name.size());
        h.count = count;
    }
    data.heldCount = n;
}
inline std::map<std::string, std::uint32_t> HeldOf(const Shared& data)
{
    std::map<std::string, std::uint32_t> out;
    if (data.heldCount > MaxHeld) return out;
    for (std::uint32_t i = 0; i < data.heldCount; ++i) {
        const Held& h = data.held[i];
        const void* end = std::memchr(h.name, 0, sizeof h.name);
        if (end && end != h.name) out[std::string(h.name, static_cast<const char*>(end))] += h.count;
    }
    return out;
}

inline bool SetPath(Request& r, const std::wstring& path)
{
    std::memset(r.path, 0, sizeof r.path);
    if (path.size() >= MaxPathChars) return false;
    for (std::size_t i = 0; i < path.size(); ++i) r.path[i] = static_cast<char16_t>(path[i]);
    return true;
}
// What the HUD sent, brought into range.
inline Request Clean(Request r)
{
    r.path[MaxPathChars - 1] = 0;
    r.x = std::clamp(r.x, -30000000, 30000000);
    r.z = std::clamp(r.z, -30000000, 30000000);
    r.y = std::clamp(r.y, -4096, 4096);
    if (r.mirror > 2) r.mirror = 0;
    r.rotation &= 3;
    if (r.layer < -1) r.layer = 0;
    r.opacity = std::clamp<std::uint32_t>(r.opacity, 10, 100);
    return r;
}

#ifdef _WIN32
class Channel {
    HANDLE mapping_ = nullptr, mutex_ = nullptr;
    Shared* data_ = nullptr;
    bool Lock(DWORD timeout = 0)
    {
        if (!data_ || !mutex_) return false;
        const DWORD result = WaitForSingleObject(mutex_, timeout);
        if (result == WAIT_ABANDONED) { Reset(*data_, data_->pid); ReleaseMutex(mutex_); return false; }
        return result == WAIT_OBJECT_0;
    }
    void Unlock() { ReleaseMutex(mutex_); }
public:
    Channel() = default;
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel() { Close(); }
    bool IsOpen() const { return data_ != nullptr; }
    void Close()
    {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        if (mutex_) CloseHandle(mutex_);
        data_ = nullptr; mapping_ = mutex_ = nullptr;
    }
    bool Open(DWORD pid, bool producer)
    {
        Close();
        const auto name = L"Local\\MyClient.Schematic.v3." + std::to_wstring(pid);
        mutex_ = producer ? CreateMutexW(nullptr, FALSE, (name + L".Lock").c_str())
                          : OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, (name + L".Lock").c_str());
        if (!mutex_) return false;
        mapping_ = producer ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), name.c_str())
                            : OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
        if (mapping_) data_ = static_cast<Shared*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
        if (!data_) { Close(); return false; }
        if (producer) {
            const DWORD result = WaitForSingleObject(mutex_, 20);
            if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) { Close(); return false; }
            Reset(*data_, pid);
            ReleaseMutex(mutex_);
        }
        return true;
    }
    // HUD: the module is on, and what it shows.
    void Want(DWORD pid, const Request& request, std::uint64_t now)
    {
        if (!Lock()) return;
        if (Valid(*data_, pid)) { data_->want = request; data_->wantedAt = now; }
        Unlock();
    }
    // DLL: what is wanted. False = could not look (keep what is known); `on` = the module is on.
    bool Read(DWORD pid, std::uint64_t now, Request& out, bool& on)
    {
        if (!Lock()) return false;
        on = Valid(*data_, pid) && Fresh(data_->wantedAt, now, WantedMs);
        if (on) out = Clean(data_->want);
        Unlock();
        return true;
    }
    // `placed` / `held` null: as they were. False: not written.
    bool Publish(DWORD pid, const Status& status, const std::vector<std::uint32_t>* placed, const std::map<std::string, std::uint32_t>* held)
    {
        if (!Lock()) return false;
        const bool ok = Valid(*data_, pid);
        if (ok) data_->now = status;
        if (ok && placed) SetPlaced(*data_, status.load, *placed);
        if (ok && held) SetHeld(*data_, *held);
        Unlock();
        return ok;
    }
    // HUD: how far the DLL is.
    bool Now(DWORD pid, std::uint64_t now, Status& out)
    {
        if (!Lock()) return false;
        const bool ok = Valid(*data_, pid) && Fresh(data_->now.at, now, StaleMs);
        if (ok) out = data_->now;
        Unlock();
        return ok;
    }
    // HUD: the right blocks by palette number and what is carried; false = could not look (keep what is known).
    bool Counts(DWORD pid, std::uint32_t load, std::vector<std::uint32_t>& placed, std::map<std::string, std::uint32_t>& held)
    {
        if (!Lock()) return false;
        const bool ok = Valid(*data_, pid);
        if (ok) { placed = PlacedOf(*data_, load); held = HeldOf(*data_); }
        Unlock();
        return ok;
    }
};
#endif
}  // namespace MyClientSchematic
