#pragma once
// Byte buffers of the replay server (ReplayServer.h, ReplayChunks.h).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace MyClientReplayServer {

// ---- Byte buffers ----
struct Out {
    std::string b;
    void U8(uint32_t v) { b.push_back(static_cast<char>(v & 0xFF)); }
    void U16be(uint32_t v) { U8(v >> 8); U8(v); }
    void U16le(uint32_t v) { U8(v); U8(v >> 8); }
    void U24le(uint32_t v) { U8(v); U8(v >> 8); U8(v >> 16); }
    void U32be(uint32_t v) { U8(v >> 24); U8(v >> 16); U8(v >> 8); U8(v); }
    void U32le(uint32_t v) { U8(v); U8(v >> 8); U8(v >> 16); U8(v >> 24); }
    void U64be(uint64_t v) { U32be(static_cast<uint32_t>(v >> 32)); U32be(static_cast<uint32_t>(v)); }
    void F32le(float f) { uint32_t v; std::memcpy(&v, &f, 4); U32le(v); }
    void VarU64(uint64_t v) { while (v >= 0x80) { U8(static_cast<uint32_t>(v) | 0x80); v >>= 7; } U8(static_cast<uint32_t>(v)); }
    void Raw(const std::string& s) { b += s; }
    void Raw(const char* p, size_t n) { b.append(p, n); }
};

struct In {
    const char* p; size_t n, at = 0; bool ok = true;
    In(const char* data, size_t size) : p(data), n(size) {}
    explicit In(const std::string& s) : p(s.data()), n(s.size()) {}
    size_t Left() const { return ok ? n - at : 0; }
    bool Need(size_t k) { if (!ok || n - at < k) ok = false; return ok; }
    uint32_t U8() { if (!Need(1)) return 0; return static_cast<uint8_t>(p[at++]); }
    uint32_t U16be() { uint32_t a = U8(); return (a << 8) | U8(); }
    uint32_t U16le() { uint32_t a = U8(); return a | (U8() << 8); }
    uint32_t U24le() { uint32_t a = U8(), b = U8(); return a | (b << 8) | (U8() << 16); }
    uint32_t U32be() { uint32_t a = U16be(); return (a << 16) | U16be(); }
    uint32_t U32le() { uint32_t a = U16le(); return a | (U16le() << 16); }
    uint64_t U64be() { uint64_t a = U32be(); return (a << 32) | U32be(); }
    float F32le() { const uint32_t v = U32le(); float f; std::memcpy(&f, &v, 4); return f; }
    uint64_t VarU64() {
        uint64_t v = 0;
        for (int shift = 0; shift < 70; shift += 7) {
            const uint32_t c = U8();
            if (!ok) return 0;
            v |= static_cast<uint64_t>(c & 0x7F) << shift;
            if (!(c & 0x80)) return v;
        }
        ok = false; return 0;
    }
    std::string Bytes(size_t k) { if (!Need(k)) return {}; std::string s(p + at, k); at += k; return s; }
    void Skip(size_t k) { if (Need(k)) at += k; }
};

}  // namespace MyClientReplayServer
