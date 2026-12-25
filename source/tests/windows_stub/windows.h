#pragma once
// Minimal host-only Windows declarations for resolver/diagnostic unit tests.
#include <cstddef>
#include <cstdint>
#define WINAPI
using WORD = uint16_t;
using DWORD = uint32_t;
using VOID = void;
using LPVOID = void*;
using LPCWSTR = const wchar_t*;
using LPCSTR = const char*;
constexpr DWORD MAX_PATH = 260;
constexpr WORD IMAGE_DOS_SIGNATURE = 0x5a4d;
constexpr DWORD IMAGE_NT_SIGNATURE = 0x4550, IMAGE_SCN_MEM_EXECUTE = 0x20000000;
constexpr DWORD MEM_COMMIT = 0x1000, PAGE_EXECUTE = 0x10, PAGE_EXECUTE_READ = 0x20,
    PAGE_EXECUTE_READWRITE = 0x40, PAGE_EXECUTE_WRITECOPY = 0x80, PAGE_GUARD = 0x100;
struct IMAGE_DOS_HEADER { WORD e_magic; int32_t e_lfanew; };
struct IMAGE_FILE_HEADER { DWORD TimeDateStamp; WORD NumberOfSections; };
struct IMAGE_OPTIONAL_HEADER64 { DWORD SizeOfImage; };
struct IMAGE_NT_HEADERS64 { DWORD Signature; IMAGE_FILE_HEADER FileHeader; IMAGE_OPTIONAL_HEADER64 OptionalHeader; };
struct IMAGE_SECTION_HEADER { union { DWORD VirtualSize; } Misc; DWORD VirtualAddress, Characteristics; };
struct MEMORY_BASIC_INFORMATION { void* BaseAddress; size_t RegionSize; DWORD State, Protect; };
void* GetModuleHandleW(const wchar_t*);
size_t VirtualQuery(const void*, MEMORY_BASIC_INFORMATION*, size_t);
DWORD GetEnvironmentVariableW(const wchar_t*, wchar_t*, DWORD);
const IMAGE_SECTION_HEADER* TestFirstSection(const IMAGE_NT_HEADERS64*);
#define IMAGE_FIRST_SECTION(nt) TestFirstSection(nt)
