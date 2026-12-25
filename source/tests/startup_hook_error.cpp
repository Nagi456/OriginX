#include <cassert>
#include <cstring>
#include <string>
#include <thread>
#include "../client/OwnHook.cpp"
void* GetModuleHandleW(const wchar_t*) { return nullptr; }
DWORD GetEnvironmentVariableW(const wchar_t*, wchar_t*, DWORD) { return 0; }
static MH_STATUS failure = MH_ERROR_MEMORY_ALLOC;
extern "C" {
MH_STATUS MH_Initialize() { return MH_OK; }
MH_STATUS MH_CreateHook(LPVOID, LPVOID, LPVOID*) { return failure; }
MH_STATUS MH_EnableHook(LPVOID) { return MH_OK; }
MH_STATUS MH_RemoveHook(LPVOID) { return MH_OK; }
MH_STATUS MH_DisableHook(LPVOID) { return MH_OK; }
const char* MH_StatusToString(MH_STATUS status) { return status == MH_ERROR_MEMORY_ALLOC ? "memory allocation" : "memory protection"; }
}
int main() {
    int target = 0, detour = 0; void* original = nullptr;
    assert(MyClientHook::Install(&target, &detour, &original) != 0);
    const char* snapshot = MyClientHook::LastError();
    const std::string saved(snapshot);
    std::thread writer([&] { failure = MH_ERROR_MEMORY_PROTECT; MyClientHook::Install(&target, &detour, &original); });
    writer.join();
    assert(saved == snapshot); // another thread cannot mutate a previously returned diagnostic
    assert(std::string(MyClientHook::LastError()).find("memory protection") != std::string::npos);
}
