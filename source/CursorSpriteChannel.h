#pragma once
// A small picture that follows the mouse (Shulker Preview's popup), handed from MyClient.exe to the game DLL.
// The HUD draws the popup's picture; the DLL puts it next to the cursor on every game frame (client/Compositor.cpp),
// so it follows the mouse at the game's frame rate instead of the HUD's ~60 pictures a second
// (2026-12-12 author report: Odersō's preview follows smoothly, ours lagged behind).
//
// One mapping per game process: a Header followed by width*height pixels (premultiplied BGRA, as
// OverlayAlpha::Convert makes them). No mutex: the HUD (only writer) makes `seq` odd while it writes the
// picture and even when done; the DLL copies only between two equal, even reads of `seq`.
// Pure logic, unit-tested on the host (tests/cursor_sprite.cpp).
#include "ShulkerChannel.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <type_traits>
#ifdef _WIN32
#include <windows.h>
#include <string>
#endif

namespace MyClientCursorSprite {
constexpr uint32_t Magic = 0x4d434353, Version = 1;   // "MCCS"
constexpr uint32_t MaxWidth = 2048, MaxHeight = 1024;
constexpr uint64_t StaleMs = 250;   // the HUD touches `hudAt` on every pass while the popup is up

struct Header {
    uint32_t magic, version, size, pid;   // pid of the game
    uint64_t hudAt;               // HUD: last time it said "still shown" (GetTickCount64); 0 = hidden
    uint64_t key;                 // HUD: Key() of the shulker box the picture shows
    std::atomic<uint32_t> seq;    // odd while the HUD writes the picture
    uint32_t width, height;       // picture size in HUD picture pixels
    uint32_t guiPixel;            // one GUI pixel in HUD picture pixels (the gap to the cursor is 12 of them)
    uint32_t reserved[4];
};
static_assert(sizeof(Header) == 64 && sizeof(std::atomic<uint32_t>) == 4);
static_assert(offsetof(Header, hudAt) == 16 && offsetof(Header, key) == 24 && offsetof(Header, seq) == 32 &&
              offsetof(Header, width) == 36 && offsetof(Header, guiPixel) == 44);   // the same in the HUD (MinGW) and the DLL (clang-cl)
// Key() is taken over a HoverBox in both processes: no padding bytes, or the two keys could differ.
static_assert(std::has_unique_object_representations_v<MyClientShulker::HoverBox>);
constexpr size_t MappingBytes = sizeof(Header) + size_t(MaxWidth) * MaxHeight * 4;

inline uint32_t* Pixels(Header* h) { return reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(h) + sizeof(Header)); }
inline const uint32_t* Pixels(const Header* h) { return reinterpret_cast<const uint32_t*>(reinterpret_cast<const char*>(h) + sizeof(Header)); }
inline bool Fresh(uint64_t at, uint64_t now) { return at != 0 && at <= now && now - at <= StaleMs; }

// FNV-1a over the bytes of what the picture shows (the HoverBox), never 0 so 0 can mean "none".
inline uint64_t Key(const void* bytes, size_t size) {
    uint64_t k = 1469598103934665603ull;
    const auto* b = static_cast<const unsigned char*>(bytes);
    for (size_t i = 0; i < size; i++) { k ^= b[i]; k *= 1099511628211ull; }
    return k ? k : 1;
}

// HUD side: a new picture (whole), for the box `key`.
inline bool Write(Header* h, const uint32_t* picture, uint32_t width, uint32_t height, uint32_t guiPixel, uint64_t key, uint64_t now) {
    if (!h || !picture || width == 0 || height == 0 || width > MaxWidth || height > MaxHeight) return false;
    h->seq.fetch_add(1, std::memory_order_acq_rel);   // odd: writing
    h->width = width; h->height = height; h->guiPixel = guiPixel ? guiPixel : 1; h->key = key;
    std::memcpy(Pixels(h), picture, size_t(width) * height * 4);
    h->hudAt = now;
    h->seq.fetch_add(1, std::memory_order_acq_rel);   // even: done
    return true;
}
// HUD side: the same picture is still shown.
inline void Touch(Header* h, uint64_t now) { if (h) h->hudAt = now; }
inline void Hide(Header* h) { if (h) h->hudAt = 0; }

// DLL side: copies a new picture into `out` (MaxWidth * MaxHeight pixels). False when nothing new could be read.
struct Reader {
    uint32_t seenSeq = 0;
    bool have = false;
    uint64_t key = 0;
    uint32_t guiPixel = 1;
    bool Take(const Header* h, uint32_t* out, uint32_t& width, uint32_t& height) {
        const uint32_t s1 = h->seq.load(std::memory_order_acquire);
        if (s1 & 1u) return false;
        if (have && s1 == seenSeq) return false;
        const uint32_t w = h->width, ht = h->height;
        if (w == 0 || ht == 0 || w > MaxWidth || ht > MaxHeight) return false;
        const uint64_t k = h->key;
        const uint32_t p = h->guiPixel;
        std::memcpy(out, Pixels(h), size_t(w) * ht * 4);
        std::atomic_thread_fence(std::memory_order_acquire);   // the reads above stay before the check below
        if (h->seq.load(std::memory_order_acquire) != s1) return false;   // torn: next frame
        seenSeq = s1; have = true; key = k; guiPixel = p ? p : 1;
        width = w; height = ht;
        return true;
    }
};

// DLL side: where the picture goes on the back buffer, in back-buffer pixels. The cursor is in the game window's
// client pixels (clientW x clientH); the HUD picture (pictureW x pictureH) covers that window and is stretched
// over the back buffer (backW x backH). The popup is placed in HUD picture pixels exactly as the HUD placed it
// (MyClientShulker::PopupOrigin), then stretched the same way as the HUD picture.
struct Rect { double x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool valid = false; };
inline Rect Place(int cursorX, int cursorY, int clientW, int clientH, int pictureW, int pictureH, int backW, int backH,
                  int spriteW, int spriteH, int guiPixel) {
    Rect r;
    if (clientW <= 0 || clientH <= 0 || pictureW <= 0 || pictureH <= 0 || backW <= 0 || backH <= 0 || spriteW <= 0 || spriteH <= 0)
        return r;
    const int cx = static_cast<int>(static_cast<long long>(cursorX) * pictureW / clientW);
    const int cy = static_cast<int>(static_cast<long long>(cursorY) * pictureH / clientH);
    const auto o = MyClientShulker::PopupOrigin(cx, cy, spriteW, spriteH, guiPixel < 1 ? 1 : guiPixel, pictureW, pictureH);
    const double sx = double(backW) / pictureW, sy = double(backH) / pictureH;
    r.x0 = o.x * sx; r.y0 = o.y * sy; r.x1 = (o.x + spriteW) * sx; r.y1 = (o.y + spriteH) * sy;
    r.valid = true;
    return r;
}

#ifdef _WIN32
// The game DLL creates the mapping (producer), the HUD opens it.
// An auto-reset event the DLL sets when a new box is hovered, so the HUD draws its picture at once instead of after
// its next 16 ms wait and full repaint (2026-12-12 author report: still not as quick as it could be).
inline std::wstring WakeEventName(DWORD pid) { return L"Local\\MyClient.ShulkerWake.v1." + std::to_wstring(pid); }

class Channel {
    HANDLE mapping_ = nullptr;
    Header* data_ = nullptr;
public:
    Channel() = default;
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel() { Close(); }
    Header* Data() { return data_; }
    void Close() {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        data_ = nullptr; mapping_ = nullptr;
    }
    bool Open(DWORD pid, bool producer) {
        Close();
        const auto name = L"Local\\MyClient.CursorSprite.v1." + std::to_wstring(pid);
        mapping_ = producer
            ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_COMMIT,
                                 static_cast<DWORD>(uint64_t(MappingBytes) >> 32), static_cast<DWORD>(MappingBytes), name.c_str())
            : OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
        if (mapping_) data_ = static_cast<Header*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, MappingBytes));
        if (!data_) { Close(); return false; }
        if (producer) {
            std::memset(static_cast<void*>(data_), 0, sizeof(Header));
            data_->magic = Magic; data_->version = Version; data_->size = sizeof(Header); data_->pid = pid;
        } else if (data_->magic != Magic || data_->version != Version || data_->size != sizeof(Header) || data_->pid != pid) {
            Close();
            return false;
        }
        return true;
    }
};
#endif
}  // namespace MyClientCursorSprite
