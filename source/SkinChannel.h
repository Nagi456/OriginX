#pragma once
// The local player's skin picture, shared from the game DLL to the HUD (the head in the middle of the
// menu's home screen, the Closet page). Its own mapping: an older DLL simply leaves the default head.
// The DLL writes only when the skin changes (`serial` goes up); the HUD copies the pixels only then.
// A second mapping (Request) goes the other way: the Closet asks the DLL to wear a skin.
// Pure helpers (format conversion, face extraction) are unit-tested: tests/skin.cpp.
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#include <string>
#include <algorithm>
#endif

namespace MyClientSkin {
constexpr uint32_t Magic = 0x4d43534b, Version = 1;   // "MCSK"
constexpr uint32_t MaxSide = 256;                     // 64x64 classic, 128x128 HD; bigger skins are skipped
struct Shared {
    uint32_t magic, version, size, pid;
    uint64_t at;              // when the DLL last confirmed the skin (0 = no player)
    uint32_t serial;          // goes up whenever the pixels change
    uint32_t width, height;   // 0 = no classic skin picture (e.g. a persona skin the game builds itself)
    uint32_t flags;           // NoClassicPicture: the player is in a world but wears a skin the head can't be read from
    uint8_t rgba[MaxSide * MaxSide * 4];   // straight (not premultiplied) RGBA, rows top to bottom
};
static_assert(sizeof(Shared) == 40 + MaxSide * MaxSide * 4);
static_assert(std::is_trivially_copyable<Shared>::value);

constexpr uint32_t NoClassicPicture = 1;   // Shared.flags (older DLLs leave 0)

// Is the skin's head where a classic skin has it (8,8 face, 40,8 hat)? Persona (character creator) skins and
// skins with their own model (geometry.<pack>.<name>) lay their picture out in their own way.
inline bool ClassicLayout(bool persona, const std::string& geometry, const std::string& resourcePatch) {
    if (persona) return false;
    if (!geometry.empty()) return geometry.find("geometry.humanoid") == 0;
    return resourcePatch.empty() || resourcePatch.find("\"geometry.humanoid") != std::string::npos;
}

// Thin arms? The model a classic skin is worn with says so. Its arm size field belongs to the character creator and
// counts only when no model is named.
inline bool ThinArms(const std::string& geometry, const std::string& resourcePatch, bool armSizeSlim) {
    for (const auto* name : {&geometry, &resourcePatch})
        if (name->find("customSlim") != std::string::npos || name->find("customslim") != std::string::npos) return true;
    return geometry.empty() && resourcePatch.find("geometry.humanoid.custom") == std::string::npos && armSizeSlim;
}

inline bool Valid(const Shared& data, uint32_t pid) {
    return data.magic == Magic && data.version == Version && data.size == sizeof(Shared) && data.pid == pid;
}
inline bool ReadablePicture(const Shared& data, uint32_t pid) {
    return Valid(data, pid) && data.width <= MaxSide && data.height <= MaxSide;
}
inline void CopyRequestName(char (&out)[64], std::string_view name) {
    size_t n = std::min(name.size(), sizeof(out) - 1);
    if (n < name.size())
        while (n && (static_cast<unsigned char>(name[n]) & 0xC0) == 0x80) --n;
    std::memset(out, 0, sizeof(out));
    std::memcpy(out, name.data(), n);
}

// Skin bytes from the game (mce::ImageFormat: 3 = RGB8, 4 = RGBA8) -> RGBA. False when the picture is
// not a usable skin: unknown format, too few bytes, not square-ish (64x32 legacy, 64x64, 128x128 ...).
inline bool ToRgba(uint32_t format, const uint8_t* bytes, size_t size, uint32_t w, uint32_t h, std::vector<uint8_t>& out) {
    out.clear();
    if (!bytes || w < 64 || w > MaxSide || w % 64 || (h != w && h != w / 2)) return false;
    const size_t pixels = static_cast<size_t>(w) * h;
    if (format == 4) {
        if (size < pixels * 4) return false;
        out.assign(bytes, bytes + pixels * 4);
        return true;
    }
    if (format == 3) {
        if (size < pixels * 3) return false;
        out.resize(pixels * 4);
        for (size_t i = 0; i < pixels; i++) {
            out[i * 4] = bytes[i * 3]; out[i * 4 + 1] = bytes[i * 3 + 1]; out[i * 4 + 2] = bytes[i * 3 + 2]; out[i * 4 + 3] = 255;
        }
        return true;
    }
    return false;
}

// The resource-patch spelling is customSlim, but the native resolved model cache uses lowercase names.
// Player::updateSkin normalizes it; a private menu skin goes straight to the model builder instead.
inline const char* NativeGeometryName(bool slim) {
    return slim ? "geometry.humanoid.customslim" : "geometry.humanoid.custom";
}

inline uint32_t Hash(const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h) {
    uint32_t x = 2166136261u ^ w ^ (h << 16);
    for (uint8_t b : rgba) { x ^= b; x *= 16777619u; }
    return x;
}

// A saved choice has a stable pixel hash, but each separately owned native model must have a distinct key.
// Reusing a title doll's key for a later world lets the old doll's removal callback evict the world's texture.
inline std::string InstanceId(const std::string& selection, uint64_t serial) {
    return selection + "_OX" + std::to_string(serial);
}
inline bool MatchesSelection(const std::string& instance, const std::string& selection) {
    if (selection.empty()) return false;
    if (instance == selection) return true; // saved skins from older clients
    const std::string prefix = selection + "_OX";
    return instance.size() > prefix.size() && instance.compare(0, prefix.size(), prefix) == 0 &&
           std::all_of(instance.begin() + prefix.size(), instance.end(), [](char c) { return c >= '0' && c <= '9'; });
}
// The selection an instance id was made from ("<selection>_OX<digits>" -> "<selection>"; anything else unchanged).
inline std::string SelectionOf(const std::string& instance) {
    const size_t at = instance.rfind("_OX");
    if (at == std::string::npos || at + 3 >= instance.size()) return instance;
    for (size_t i = at + 3; i < instance.size(); ++i)
        if (instance[i] < '0' || instance[i] > '9') return instance;
    return instance.substr(0, at);
}
// The skin picture part of a Closet id: the instance number and a "_c<cape>" end taken off.
inline std::string SkinPictureOf(const std::string& instance) {
    std::string s = SelectionOf(instance);
    const size_t at = s.rfind("_c");
    if (at == std::string::npos || at + 2 >= s.size()) return s;
    for (size_t i = at + 2; i < s.size(); ++i)
        if (s[i] < '0' || s[i] > '9') return s;
    return s.substr(0, at);
}
// Two skin objects made from one Closet skin picture. Every fill gets its own instance number, and the copy sent to
// the server carries no OriginX cape (so no "_c<cape>"), while the local copy does: r58-test77 log, the server's
// echo was never matched by the instance number alone.
inline bool SameSkinPicture(const std::string& a, const std::string& b) {
    return !a.empty() && SkinPictureOf(a) == SkinPictureOf(b);
}
// The server's copy of the Closet skin this player already wears, sent back to us (never with a cape: OriginX capes
// are not sent). `incomingHasCape`: the copy carries a cape, so it is not that one.
inline bool IsOwnEcho(const std::string& incoming, bool incomingHasCape, const std::string& worn) {
    return !incomingHasCape && incoming.rfind("MyClient_", 0) == 0 && SameSkinPicture(incoming, worn);
}

// One budget per world/selected appearance, not per native notification. This is not shared-memory data.
struct ReapplyBudget {
    uint64_t last = 0;
    unsigned attempts = 0;
    bool CanTry(uint64_t now) const {
        return attempts < 5 && (!attempts || (now >= last && now - last >= 1000));
    }
    void Tried(uint64_t now) { last = now; ++attempts; }
    void Reset() { last = 0; attempts = 0; }
};

// test341: your player changes into a new skin or cape only once the game can draw it. The game makes a player's look in
// the background and draws nothing until it is done. For other players it waits before the change, for your own it did
// not, so you were gone for a moment at every change. Asked on every world tick (20 a second).
struct LookWait {
    static constexpr uint64_t GiveUpMs = 1000;   // not finished by then: change anyway, as before
    uint64_t asked = 0;
    unsigned readyLooks = 0;
    void Start(uint64_t now) { asked = now; readyLooks = 0; }
    // True = change now. Finished has to hold twice in a row, so the new pictures have had a frame to arrive.
    bool Change(uint64_t now, bool ready) {
        readyLooks = ready ? readyLooks + 1 : 0;
        return Ready() || now - asked >= GiveUpMs;
    }
    bool Ready() const { return readyLooks >= 2; }
};

// The looks MyClient asked the game to make, by the game's name for them. The game counts who uses a look and throws it
// away at none, so each one asked for is given back once: the one on your player when the next is on.
class LookUses {
    std::string worn_, coming_;
    template <class Give> static void GiveBack(std::string& name, Give&& give) {
        if (name.empty()) return;
        const std::string gone = std::move(name);
        name.clear();
        give(gone);
    }
public:
    const std::string& Coming() const { return coming_; }
    void Ask(std::string name) { coming_ = std::move(name); }
    // Your player changed into the coming look, or into one that was not asked for here (coming empty).
    template <class Give> void Changed(Give&& give) { GiveBack(worn_, give); worn_ = std::move(coming_); coming_.clear(); }
    template <class Give> void Dropped(Give&& give) { GiveBack(coming_, give); }
    template <class Give> void Left(Give&& give) { GiveBack(coming_, give); GiveBack(worn_, give); }
};

// Bounded recovery for a menu texture load that never completes. Normal asynchronous loads keep their key.
struct AvatarLoadRetry {
    uint64_t since = 0;
    unsigned attempts = 0;
    bool Retry(uint64_t now, bool ready) {
        if (ready) { since = 0; return false; }
        if (!since) { since = now; return false; }
        if (now < since || now - since < 3000 || attempts >= 2) return false;
        since = now;
        ++attempts;
        return true;
    }
};

struct AvatarResources {
    uint64_t epoch = 0;
    bool observed = false;
    bool Changed(uint64_t next) {
        const bool changed = observed && epoch != next;
        epoch = next;
        observed = true;
        return changed;
    }
};

struct AvatarLifecycle {
    uint32_t generation = 0;
    bool nativeReady = false, overriding = false, initialized = false;
    struct Change { bool changed, rebuild; };
    Change Select(uint32_t nextGeneration, bool selected, bool retainedNative = false, bool resourcesReloaded = false) {
        // A completed reload invalidates the account avatar too, even with no Closet selection.
        // Animation ownership/initialization survives; texture readiness must be observed again.
        if (resourcesReloaded) nativeReady = false;
        // A loaded animation can rebuild from an owned skin even if the account pack
        // is temporarily unavailable after reload. This is NOT texture readiness.
        const bool want = selected && (nativeReady || (initialized && retainedNative));
        const bool changed = resourcesReloaded || generation != nextGeneration || overriding != want;
        const bool rebuild = resourcesReloaded || (changed && (overriding || want));
        generation = nextGeneration;
        overriding = want;
        return {changed, rebuild};
    }
    void ObserveNative(bool ready) { if (!overriding && ready) nativeReady = initialized = true; }
};

// One square part of the skin picture (face, hat ...), given in 64-wide skin units and scaled to the
// picture's real width. Out: side*side RGBA (side = w / 8 for the face).
inline bool Region(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t ux, uint32_t uy, uint32_t uside, std::vector<uint8_t>& out) {
    out.clear();
    if (!rgba || w < 64 || w % 64) return false;
    const uint32_t k = w / 64, x0 = ux * k, y0 = uy * k, side = uside * k;
    if (x0 + side > w || y0 + side > h) return false;
    out.resize(static_cast<size_t>(side) * side * 4);
    for (uint32_t y = 0; y < side; y++)
        std::memcpy(&out[static_cast<size_t>(y) * side * 4], rgba + (static_cast<size_t>(y0 + y) * w + x0) * 4, static_cast<size_t>(side) * 4);
    return true;
}

// The head as seen from the front: the face (8,8) with the hat layer (40,8) over it (alpha-blended;
// fully transparent hat pixels leave the face). Out: opaque RGBA, side = w / 8.
inline bool Head(const uint8_t* rgba, uint32_t w, uint32_t h, std::vector<uint8_t>& out) {
    std::vector<uint8_t> hat;
    if (!Region(rgba, w, h, 8, 8, 8, out)) return false;
    if (Region(rgba, w, h, 40, 8, 8, hat))
        for (size_t i = 0; i + 3 < out.size(); i += 4) {
            const uint32_t a = hat[i + 3];
            for (int c = 0; c < 3; c++) out[i + c] = static_cast<uint8_t>((hat[i + c] * a + out[i + c] * (255 - a)) / 255);
        }
    for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;
    return true;
}

// Thin (3 px) arms? A 64x64 skin made for the slim model leaves the 4th column of each arm's front
// and back unused: x 54..55, y 20..31 (right arm) stays fully transparent. 64x32 skins are always wide.
inline bool LooksSlim(const uint8_t* rgba, uint32_t w, uint32_t h) {
    if (!rgba || w < 64 || w % 64 || h != w) return false;
    const uint32_t k = w / 64;
    for (uint32_t y = 20 * k; y < 32 * k; y++)
        for (uint32_t x = 54 * k; x < 56 * k; x++)
            if (rgba[(static_cast<size_t>(y) * w + x) * 4 + 3] != 0) return false;
    return true;
}

// The resource patch a classic skin is worn with (the game's built-in humanoid models).
inline const char* ResourcePatch(bool slim) {
    return slim ? "{\"geometry\":{\"default\":\"geometry.humanoid.customSlim\"}}"
                : "{\"geometry\":{\"default\":\"geometry.humanoid.custom\"}}";
}

// HUD -> DLL: "wear this skin" (the Closet). Like Shared, the DLL owns the mapping; the HUD writes a
// request (serial goes up). The DLL applies it on a world tick (Sent), or saves it from the title avatar
// callback without a server/player (Saved), then answers in handled/result. Saved is not proof of rendering.
constexpr uint32_t RequestMagic = 0x4d435352, RequestVersion = 4;   // "MCSR"; v2 adds independent capes; v3 HD capes; v4 1024x512 capes
// v3 (r57-test14): capes are 512x256, eight times the classic 64x32. On 64x32 the back of a cape is only 10x16
// pixels and the 2048x1024 artwork was squeezed into that. Whether the game draws a cape this size is being tried.
// v4 (r58-test77): 1024x512, sixteen times 64x32. r58-test76 showed the game draws a 512x256 cape once its 64x32-only
// check is opened (client/CapeSizeGate.h); the author asked for one size more.
constexpr uint32_t CapeWidth = 1024, CapeHeight = 512, CapeBytes = CapeWidth * CapeHeight * 4;
constexpr uint32_t ClassicCapeWidth = 64, ClassicCapeHeight = 32, ClassicCapeBytes = ClassicCapeWidth * ClassicCapeHeight * 4;
constexpr uint32_t V3CapeWidth = 512, V3CapeHeight = 256, V3CapeBytes = V3CapeWidth * V3CapeHeight * 4;
// A smaller saved cape (v2 64x32, v3 512x256; width a divisor of CapeWidth, half as tall) made CapeWidth wide by
// repeating each pixel.
inline void UpscaleCape(const uint8_t* small, uint32_t smallWidth, uint8_t* out) {
    const uint32_t f = CapeWidth / smallWidth;
    for (uint32_t y = 0; y < CapeHeight; ++y)
        for (uint32_t x = 0; x < CapeWidth; ++x)
            for (int c = 0; c < 4; ++c) out[(y * CapeWidth + x) * 4 + c] = small[((y / f) * smallWidth + x / f) * 4 + c];
}
inline void UpscaleClassicCape(const uint8_t* classic, uint8_t* out) { UpscaleCape(classic, ClassicCapeWidth, out); }
enum class Cape : uint32_t { Account = 0, Founding = 1, Supporter = 2 /* shown as Standard */, Silver = 3, Creator = 4, Moderator = 5, Nebula = 6, Partner = 7, Developer = 8,
    Eclipse = 9, Aurora = 10, Royal = 11, Crimson = 12 /* 9..12: every member, like 2 */, Last = Crimson };
enum class Operation : uint32_t { Skin = 0, Cape = 1 };
enum class Result : uint32_t { None = 0, Sent = 1, NoPlayer = 2, Failed = 3, Saved = 4, Unsupported = 5 };
struct Request {
    uint32_t magic, version, size, pid;
    uint32_t serial;          // HUD: goes up with every new request
    uint32_t handled;         // DLL: the serial it last answered
    uint32_t result;          // DLL: Result for `handled`
    uint32_t width, height;
    uint32_t slim;            // 1 = thin arms (geometry.humanoid.customSlim)
    char name[64];            // UTF-8 skin name, NUL-terminated
    uint8_t rgba[MaxSide * MaxSide * 4];   // straight RGBA, rows top to bottom
    uint32_t operation, skinOverride, capeId, equippedCapeId;
    uint8_t capeRgba[CapeBytes];
};
static_assert(sizeof(Request) == 104 + MaxSide * MaxSide * 4 + 16 + CapeBytes);
static_assert(std::is_trivially_copyable<Request>::value);

inline bool Valid(const Request& data, uint32_t pid) {
    return data.magic == RequestMagic && data.version == RequestVersion && data.size == sizeof(Request) && data.pid == pid;
}

// A cape id this build knows (0 = your own, 1..8 OriginX capes).
inline bool KnownCape(uint32_t id) { return id <= static_cast<uint32_t>(Cape::Last); }

// The skin of a request, checked: the size must be a classic skin shape and the bytes must fit.
inline bool UsableRequest(const Request& r) {
    return r.width >= 64 && r.width <= MaxSide && r.width % 64 == 0 && (r.height == r.width || r.height == r.width / 2) &&
        KnownCape(r.capeId);
}


#ifdef _WIN32
struct MutexRelease {
    HANDLE handle;
    explicit MutexRelease(HANDLE h) : handle(h) {}
    MutexRelease(const MutexRelease&) = delete;
    ~MutexRelease() { ReleaseMutex(handle); }
};
class Channel {
    HANDLE mapping_ = nullptr, mutex_ = nullptr;
    Shared* data_ = nullptr;
public:
    Channel() = default;
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel() { Close(); }
    Shared* Data() { return data_; }
    void Close() {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        if (mutex_) CloseHandle(mutex_);
        data_ = nullptr; mapping_ = mutex_ = nullptr;
    }
    bool Open(DWORD pid, bool producer) {
        Close();
        const auto name = L"Local\\MyClient.Skin.v1." + std::to_wstring(pid);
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
            Reset(pid); ReleaseMutex(mutex_);
        }
        return true;
    }
    void Reset(DWORD pid) {
        std::memset(data_, 0, sizeof(Shared));
        data_->magic = Magic; data_->version = Version; data_->size = sizeof(Shared); data_->pid = pid;
    }
    bool Lock() {
        const DWORD result = WaitForSingleObject(mutex_, 0);
        if (result == WAIT_ABANDONED) { Reset(data_->pid); ReleaseMutex(mutex_); return false; }
        return result == WAIT_OBJECT_0;
    }
    void Unlock() { ReleaseMutex(mutex_); }
    // Producer side: a new picture (w == 0: none). The serial only moves when the pixels or flags changed.
    bool Publish(DWORD pid, const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, uint64_t at, uint32_t flags = 0) {
        if (!data_ || !Lock()) return false;
        MutexRelease release(mutex_);
        if (!Valid(*data_, pid)) Reset(pid);
        const size_t bytes = static_cast<size_t>(w) * h * 4;
        if (w > MaxSide || h > MaxSide || rgba.size() < bytes) { w = h = 0; }
        if (data_->width != w || data_->height != h || data_->flags != flags ||
            (w && std::memcmp(data_->rgba, rgba.data(), static_cast<size_t>(w) * h * 4) != 0)) {
            data_->width = w; data_->height = h; data_->flags = flags;
            if (w) std::memcpy(data_->rgba, rgba.data(), static_cast<size_t>(w) * h * 4);
            data_->serial++;
        }
        data_->at = at;
        return true;
    }
    // Consumer side: copies the picture only when its serial differs from `serial` (updated). True = copied.
    bool TakeIfNew(DWORD pid, uint32_t& serial, std::vector<uint8_t>& rgba, uint32_t& w, uint32_t& h, uint32_t& flags) {
        if (!data_ || !Lock()) return false;
        MutexRelease release(mutex_);
        bool taken = false;
        if (ReadablePicture(*data_, pid) && data_->serial != serial) {
            w = data_->width; h = data_->height; flags = data_->flags;
            rgba.assign(data_->rgba, data_->rgba + static_cast<size_t>(w) * h * 4);
            serial = data_->serial;
            taken = true;
        }
        return taken;
    }
};

// The Request mapping. Producer = the DLL (creates it), consumer = the HUD (opens it, writes requests).
class RequestChannel {
    HANDLE mapping_ = nullptr, mutex_ = nullptr;
    Request* data_ = nullptr;
public:
    RequestChannel() = default;
    RequestChannel(const RequestChannel&) = delete;
    RequestChannel& operator=(const RequestChannel&) = delete;
    ~RequestChannel() { Close(); }
    Request* Data() { return data_; }
    void Close() {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        if (mutex_) CloseHandle(mutex_);
        data_ = nullptr; mapping_ = mutex_ = nullptr;
    }
    bool Open(DWORD pid, bool producer) {
        Close();
        const auto name = L"Local\\MyClient.SkinRequest.v2." + std::to_wstring(pid);
        mutex_ = producer ? CreateMutexW(nullptr, FALSE, (name + L".Lock").c_str())
            : OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, (name + L".Lock").c_str());
        if (!mutex_) return false;
        mapping_ = producer ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Request), name.c_str())
            : OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
        if (mapping_) data_ = static_cast<Request*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Request)));
        if (!data_) { Close(); return false; }
        if (producer) {
            const DWORD result = WaitForSingleObject(mutex_, 20);
            if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) { Close(); return false; }
            Reset(pid); ReleaseMutex(mutex_);
        }
        return true;
    }
    void Reset(DWORD pid) {
        std::memset(data_, 0, sizeof(Request));
        data_->magic = RequestMagic; data_->version = RequestVersion; data_->size = sizeof(Request); data_->pid = pid;
    }
    bool Lock(DWORD timeout = 0) {
        const DWORD result = WaitForSingleObject(mutex_, timeout);
        if (result == WAIT_ABANDONED) { Reset(data_->pid); ReleaseMutex(mutex_); return false; }
        return result == WAIT_OBJECT_0;
    }
    void Unlock() { ReleaseMutex(mutex_); }
    // HUD: a new request. Out: its serial (to match the DLL's answer). False = not written (try again).
    bool Send(DWORD pid, const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, bool slim, const std::string& name, uint32_t& serial) {
        if (!data_ || w > MaxSide || h > MaxSide || rgba.size() < static_cast<size_t>(w) * h * 4 || !Lock(20)) return false;
        MutexRelease release(mutex_);
        bool sent = false;
        if (Valid(*data_, pid) && data_->serial == data_->handled) {
            data_->width = w; data_->height = h; data_->slim = slim ? 1 : 0;
            data_->operation = static_cast<uint32_t>(Operation::Skin);
            data_->skinOverride = w && h ? 1 : 0;
            data_->capeId = 0;
            CopyRequestName(data_->name, name);
            if (w && h) std::memcpy(data_->rgba, rgba.data(), static_cast<size_t>(w) * h * 4);
            serial = ++data_->serial;
            sent = true;
        }
        return sent;
    }
    bool SendCape(DWORD pid, uint32_t cape, const std::vector<uint8_t>& rgba, uint32_t& serial) {
        if (!data_ || !KnownCape(cape) || (cape && rgba.size() != CapeBytes) || !Lock(20)) return false;
        MutexRelease release(mutex_);
        bool sent = false;
        if (Valid(*data_, pid) && data_->serial == data_->handled) {
            data_->operation = static_cast<uint32_t>(Operation::Cape);
            data_->capeId = cape;
            data_->width = data_->height = 0;
            if (cape) std::memcpy(data_->capeRgba, rgba.data(), CapeBytes);
            serial = ++data_->serial;
            sent = true;
        }
        return sent;
    }
    void PublishCapeChoice(DWORD pid, uint32_t cape) {
        if (!data_ || !KnownCape(cape) || !Lock(20)) return;
        MutexRelease release(mutex_);
        if (Valid(*data_, pid)) data_->equippedCapeId = cape;
    }
    uint32_t CapeChoice(DWORD pid) {
        if (!data_ || !Lock()) return 0;
        MutexRelease release(mutex_);
        const uint32_t choice = Valid(*data_, pid) ? data_->equippedCapeId : 0;
        return KnownCape(choice) ? choice : 0;
    }
    // HUD: the DLL's answer to `serial` (Result::None while it has not answered yet).
    Result Answer(DWORD pid, uint32_t serial) {
        if (!data_ || !Lock()) return Result::None;
        MutexRelease release(mutex_);
        const Result r = Valid(*data_, pid) && data_->handled == serial ? static_cast<Result>(data_->result) : Result::None;
        return r;
    }
    // DLL: copies a request it has not answered yet. True = `out` holds one; answer it with Finish.
    bool TakePending(DWORD pid, Request& out) {
        if (!data_ || !Lock()) return false;
        MutexRelease release(mutex_);
        const bool pending = Valid(*data_, pid) && data_->serial != data_->handled;
        if (pending) std::memcpy(&out, data_, sizeof(Request));
        return pending;
    }
    void Finish(DWORD pid, uint32_t serial, Result result) {
        if (!data_ || !Lock(20)) return;
        MutexRelease release(mutex_);
        if (Valid(*data_, pid)) { data_->handled = serial; data_->result = static_cast<uint32_t>(result); }
    }
};
#endif
}
