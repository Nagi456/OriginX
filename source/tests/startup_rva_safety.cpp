// Tests production GameRva.cpp against a synthetic, inert PE image. No game process or hooks.
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <future>
#include <mutex>
#include <thread>
#define GameRva ProductionGameRva
#include "../client/GameRva.h"
#undef GameRva
// Test-owned table: intentionally synthetic addresses/bytes; production sigs and tables stay untouched.
namespace GameRva {
using ProductionGameRva::Row; using ProductionGameRva::Exe;
using ProductionGameRva::kCheckBytes; using ProductionGameRva::BytesMatch; using ProductionGameRva::FindRow;
constexpr Exe kExes[] = {{1234, 0x4000, 0x4000}};
constexpr size_t kExeCount = 1;
constexpr Row kRows[] = {{0, "Fixture", {"fixtureSymbol", nullptr}, 0x2000,
    "\x55\x41\x57\x41\x56\x41\x55\x41\x54\x56\x57\x53\x48\x81\xec\xf8",
    "\x00\x00\x00\x00\x00\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01"}};
constexpr size_t kRowCount = 1;
inline int FindExe(uint32_t stamp, uint32_t size) { return stamp == 1234 && size == 0x4000 ? 0 : -1; }
}
#include "../client/GameRva.cpp"

static uint8_t* image = nullptr;
static size_t imageSize = 0;
static IMAGE_SECTION_HEADER section{{512}, 0x1000, IMAGE_SCN_MEM_EXECUTE};
static std::mutex gateMutex;
static std::condition_variable gate;
static bool searchEntered = false, releaseSearch = false;
void* GetModuleHandleW(const wchar_t*) { return image; }
size_t VirtualQuery(const void* address, MEMORY_BASIC_INFORMATION* info, size_t) {
    const auto at = reinterpret_cast<uintptr_t>(address), base = reinterpret_cast<uintptr_t>(image);
    if (at < base || at >= base + imageSize) return 0;
    *info = {image, imageSize, MEM_COMMIT, PAGE_EXECUTE_READ}; return sizeof(*info);
}
const IMAGE_SECTION_HEADER* TestFirstSection(const IMAGE_NT_HEADERS64*) {
    std::unique_lock lock(gateMutex); searchEntered = true; gate.notify_all();
    gate.wait(lock, [] { return releaseSearch; }); return &section;
}
int main(int argc, char**) {
    imageSize = GameRva::kExes[0].imageSize;
    image = static_cast<uint8_t*>(std::calloc(imageSize, 1)); assert(image);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image); dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 64;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + 64);
    nt->Signature = IMAGE_NT_SIGNATURE; nt->FileHeader = {GameRva::kExes[0].timestamp, 1};
    nt->OptionalHeader.SizeOfImage = static_cast<DWORD>(imageSize);
    size_t index = 0;
    for (; index < GameRva::kRowCount; ++index) {
        const auto& r = GameRva::kRows[index];
        bool leading = r.exe == 0;
        for (size_t b = 0; b < 5; ++b) leading = leading && !r.mask[b];
        if (leading) break;
    }
    assert(index < GameRva::kRowCount);
    const auto& row = GameRva::kRows[index];
    if (argc == 1) {
        image[row.rva] = 0xE9; // emulate bytes already patched by another component
        MyClientGame::RefuseRvaLabel(row.label);
        assert(MyClientGame::RvaFallback(row.names[0]) == 0); // self-check refusal must win
    } else {
        const uintptr_t relocated = reinterpret_cast<uintptr_t>(image + 0x1010);
        image[0x100f] = 0xCC;
        std::memcpy(image + 0x1010, row.code, GameRva::kCheckBytes);
        auto first = std::async(std::launch::async, [&] { return MyClientGame::RvaFallback(row.names[0]); });
        { std::unique_lock lock(gateMutex); gate.wait(lock, [] { return searchEntered; }); }
        auto second = std::async(std::launch::async, [&] { return MyClientGame::RvaFallback(row.names[0]); });
        const bool waited = second.wait_for(std::chrono::milliseconds(40)) == std::future_status::timeout;
        { std::lock_guard lock(gateMutex); releaseSearch = true; } gate.notify_all();
        assert(first.get() == relocated);
        assert(second.get() == relocated && waited); // every caller receives the completed first search
    }
    std::free(image);
}
