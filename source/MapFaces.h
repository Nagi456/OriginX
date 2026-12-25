#pragma once
// Minimap: other players' faces (author 2026-11-29: the white dots were hard to see). The DLL cuts each nearby
// player's face out of their skin (8x8 face, the hat layer over it) and publishes up to MaxFaces of them in its own
// mapping (MyClient.MapFaces.v1.<pid>, the DLL creates it). The Map channel's Mob.pad carries the face's slot + 1
// (0 = none, as every DLL before this wrote), so the Map channel's layout stays v1 and an older DLL or HUD only
// keeps the white dot. Spec: docs/superpowers/specs/2026-11-29-minimap-player-faces-design.md.
#ifdef _WIN32
#include <windows.h>
#endif
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

namespace MyClientMapFaces {
constexpr uint32_t Magic = 0x4d434d46, Version = 1;   // "MCMF"
constexpr int MaxFaces = 32, Side = 8;

struct Shared {
    uint32_t magic, version, size, pid;
    uint64_t at;                                  // when the faces were written (0 = none)
    uint32_t count, pad;                          // slots in use
    uint32_t pixels[MaxFaces][Side * Side];       // 0xAARRGGBB, straight alpha, top row first
};
static_assert(sizeof(Shared) == 32 + MaxFaces * Side * Side * 4);
static_assert(std::is_trivially_copyable<Shared>::value);

inline bool Valid(const Shared& s, uint32_t pid) {
    return s.magic == Magic && s.version == Version && s.size == sizeof(Shared) && s.pid == pid;
}

// The face of a classic skin (RGBA bytes, w x h: 64x64, 64x32 or an HD multiple): the face at (8,8)-(16,16) with the
// hat at (40,8)-(48,16) blended over it by its alpha. False for any other size or a face that is wholly see-through.
inline bool ExtractFace(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t out[Side * Side]) {
    if (!rgba || w < 64 || w % 64 || (h != w && h != w / 2) || w > 4096) return false;
    const uint32_t k = w / 64;
    bool any = false;
    for (int y = 0; y < Side; ++y)
        for (int x = 0; x < Side; ++x) {
            const uint8_t* f = rgba + ((size_t(8 + y) * k) * w + size_t(8 + x) * k) * 4;
            const uint8_t* t = rgba + ((size_t(8 + y) * k) * w + size_t(40 + x) * k) * 4;
            const uint32_t ha = t[3], fa = f[3];
            const uint32_t outA = ha + fa * (255 - ha) / 255;
            uint32_t c[3] = {0, 0, 0};
            if (outA)
                for (int i = 0; i < 3; ++i)
                    c[i] = (t[i] * ha + f[i] * fa * (255 - ha) / 255 + outA / 2) / outA;
            out[y * Side + x] = (outA << 24) | (c[0] << 16) | (c[1] << 8) | c[2];
            any = any || outA != 0;
        }
    return any;
}

// The face a Mob.pad names (slot + 1), or nullptr.
inline const uint32_t* FaceFor(const Shared& s, uint16_t mobPad) {
    if (mobPad == 0 || mobPad > MaxFaces || mobPad > s.count) return nullptr;
    return s.pixels[mobPad - 1];
}

#ifdef _WIN32
class Channel {
    HANDLE mapping_ = nullptr, mutex_ = nullptr;
    Shared* data_ = nullptr;
public:
    Channel() = default;
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel() { Close(); }
    Shared* Data() const { return data_; }
    void Close() {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        if (mutex_) CloseHandle(mutex_);
        data_ = nullptr; mapping_ = mutex_ = nullptr;
    }
    bool Open(DWORD pid, bool producer) {
        Close();
        const auto name = L"Local\\MyClient.MapFaces.v1." + std::to_wstring(pid);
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
    // A writer that died mid-write (WAIT_ABANDONED) leaves nothing to read: cleared, and this read is skipped.
    bool Lock(DWORD timeout = 0) {
        if (!data_ || !mutex_) return false;
        const DWORD result = WaitForSingleObject(mutex_, timeout);
        if (result == WAIT_ABANDONED) { Reset(data_->pid); ReleaseMutex(mutex_); return false; }
        return result == WAIT_OBJECT_0;
    }
    void Unlock() { ReleaseMutex(mutex_); }
};
#endif
} // namespace MyClientMapFaces
