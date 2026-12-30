// See PackFiles.h. The game reads a file of a pack through its PackAccessStrategy::getAsset(path, result, trusted only): one function
// for packs that are a plain folder, one for those that may hold encrypted files too (its own packs). Both are the same in all
// six versions but for the path: a std::string up to 26.51, a view (address, length) from 26.60 on.
#include "PackFiles.h"

#include "../HomePictures.h"
#include "ClientSlots.h"
#include "GameRva.h"
#include "GameSymbols.h"
#include "Log.h"
#include "OwnHook.h"

#include <atomic>
#include <string>
#include <string_view>
#include <type_traits>

namespace MyClientPackFiles {
namespace {
constexpr const char* FolderSymbol = "MyClient::DirectoryPack::getAsset(path, result, trustedOnly)";
constexpr const char* OwnPackSymbol = "MyClient::DirectoryPackWithEncryption::getAsset(path, result, trustedOnly)";
constexpr bool PathIsView = MyClientGame::ClientLayout::VersionIndex >= 2;   // 26.60 and later
struct View { const char* text; size_t size; };
std::atomic<int> told{0};

std::string_view TextOf(const void* path)
{
    if constexpr (PathIsView) {
        const auto& view = *static_cast<const View*>(path);
        return view.text ? std::string_view(view.text, view.size) : std::string_view();
    } else return *static_cast<const std::string*>(path);
}

bool Ours(const void* path, std::string& result, bool read)
{
    try {
        if (!path) return read;
        const std::string_view text = TextOf(path);
        if (HomePictures::File(text).empty()) return read;
        static const std::filesystem::path local = TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA");
        const std::string ours = HomePictures::Give(local, text, read ? std::string_view(result) : std::string_view());
        if (ours.empty()) return read;
        result = ours;
        if (told.fetch_add(1) < 12) MyClientLog::Get().info("Home Screen (test388): the game read {} without OriginX's pack; it was given ours.", text);
        return true;
    } catch (...) { return read; }
}

MYCLIENT_INSTANCE_HOOK(PackFolderHook, MyClientHook::Priority::Normal, MyClientGame::Target(FolderSymbol), bool,
                       void const* path, std::string& result, bool trustedOnly)
{
    return Ours(path, result, origin(path, result, trustedOnly));
}

MYCLIENT_INSTANCE_HOOK(PackOwnHook, MyClientHook::Priority::Normal, MyClientGame::Target(OwnPackSymbol), bool,
                       void const* path, std::string& result, bool trustedOnly)
{
    return Ours(path, result, origin(path, result, trustedOnly));
}
} // namespace

void Install()
{
    const int folder = PackFolderHook::hook(), own = PackOwnHook::hook();
    if (folder != 0 || own != 0)
        MyClientLog::Get().warn("Home Screen: its pictures may show the game's own for a moment (hooks failed: {}, {}).", folder, own);
}
} // namespace MyClientPackFiles
