#pragma once
// The client pack in place before the game reads its packs. The HUD only starts once the game is up, and takes the pack out
// of the game's folders and list when the game closes (so that other launches do not get it). Home Screen has to be there
// for the very first title screen: the DLL, which is in the game before its own code runs, puts back the copy the HUD left in
// %LOCALAPPDATA%\MyClient\generated-packs. Only while Home Screen is on: that copy holds ui/start_screen.json only then.
#include "GameList.h"
#include "LitePack.h"
#include "MarksPack.h"
#include "TexturePacks.h"
#include <array>
#include <sstream>

namespace EarlyPack {
namespace fs = std::filesystem;

// What was put in place. While it is still what the HUD wants, and the game has these packs, there is nothing for the game to
// read again: that reload at every start took the player's doll off the title screen for seconds (test374).
struct Held {
    fs::path file;                    // the game's list
    std::string list, lite;           // its text, and the client pack's manifest (its version follows its content)
    std::vector<std::string> uuids;   // OriginX's packs in it
    bool Still(const fs::path& local) const
    {
        return !file.empty() && TexturePacks::SameList(TexturePacks::ReadFile(file), list) &&
               TexturePacks::ReadFile(LitePack::GeneratedPackRoot(local) / "OriginX_Lite" / "manifest.json") == lite;
    }
};

// Whether Home Screen is on, as the HUD last wrote it: it takes the title screen out of the made pack when it goes off.
inline fs::path MadePack(const fs::path& local) { const fs::path g = LitePack::GeneratedPackRoot(local); return g.empty() ? g : g / "OriginX_Lite"; }
inline bool Wanted(const fs::path& local)
{
    std::error_code ec;
    const fs::path made = MadePack(local);
    return !made.empty() && fs::is_regular_file(made / "ui" / "start_screen.json", ec);
}

// What the HUD made the pack from (not in generated-packs, which the game reads). After an update the DLL makes the pack again from this, with the new version's
// screens and pictures, before the game reads it: the HUD then finds it as it wants it and changes nothing under the game.
inline fs::path OptionsFile(const fs::path& local) { const fs::path g = LitePack::GeneratedPackRoot(local); return g.empty() ? g : g.parent_path() / "pack-options.txt"; }

template <class O> auto Switches(O& o)   // the order is the file's
{
    return std::array{&o.clouds, &o.sky, &o.fog, &o.weather, &o.fastUi, &o.leftHand, &o.slotHighlight, &o.inventory, &o.homeScreen, &o.pauseScreen,
                      &o.noCrit, &o.noPotion, &o.noParticles, &o.noShadows};
}

inline std::string Stamp(const std::string& manifest)   // which made pack the settings belong to
{
    return std::to_string(LitePack::Crc32(reinterpret_cast<const uint8_t*>(manifest.data()), manifest.size()));
}

inline std::string Text(const LitePack::Options& o, const std::string& manifest)
{
    std::string t = "OriginX pack options 1\nof=" + Stamp(manifest) + "\non=";
    for (const bool* b : Switches(o)) t += *b ? '1' : '0';
    const auto line = [&](const char* key, const std::string& value) {
        t += std::string("\n") + key + "=";
        for (const char c : value) { if (c == '\\') t += "\\\\"; else if (c == '\n') t += "\\n"; else if (c == '\r') t += "\\r"; else t += c; }
    };
    line("sky", o.homeSkyId);
    for (const auto& id : o.critParticles) line("crit", id);
    for (const auto& id : o.potionParticles) line("potion", id);
    for (const auto& id : o.allParticles) line("any", id);
    line("hit", o.enchantedHit);
    return t + "\nend\n";
}

// False = not the settings of the pack with this manifest, or not readable.
inline bool ReadOptions(const std::string& text, const std::string& manifest, LitePack::Options& o)
{
    std::istringstream in(text);
    std::string row;
    if (!std::getline(in, row) || row != "OriginX pack options 1") return false;
    bool mine = false, switches = false;
    while (std::getline(in, row)) {
        if (row == "end") return mine && switches;
        const size_t at = row.find('=');
        if (at == std::string::npos) return false;
        const std::string key = row.substr(0, at);
        std::string value;
        for (size_t i = at + 1; i < row.size(); ++i) {
            if (row[i] != '\\') { value += row[i]; continue; }
            if (++i == row.size()) return false;
            value += row[i] == 'n' ? '\n' : row[i] == 'r' ? '\r' : row[i];
        }
        if (key == "of") mine = value == Stamp(manifest);
        else if (key == "on") {
            const auto all = Switches(o);
            if (value.size() != all.size() || value.find_first_not_of("01") != std::string::npos) return false;
            for (size_t i = 0; i < all.size(); ++i) *all[i] = value[i] == '1';
            switches = true;
        }
        else if (key == "sky") o.homeSkyId = value;
        else if (key == "crit") o.critParticles.push_back(value);
        else if (key == "potion") o.potionParticles.push_back(value);
        else if (key == "any") o.allParticles.push_back(value);
        else if (key == "hit") o.enchantedHit = value;
        else return false;
    }
    return false;   // cut short
}

// The HUD, after it wrote the made pack.
inline bool Remember(const fs::path& local, const LitePack::Options& o)
{
    const std::string manifest = TexturePacks::ReadFile(MadePack(local) / "manifest.json");
    return !manifest.empty() && LitePack::WriteFile(OptionsFile(local), Text(o, manifest));
}

// Makes the pack again when this version of OriginX has other content for the same settings. The logo and the background,
// which only the HUD can make, are the ones already in it.
inline bool Renew(const fs::path& local)
{
    const fs::path made = MadePack(local), textures = made / "textures" / "ui";
    const std::string manifest = TexturePacks::ReadFile(made / "manifest.json");
    LitePack::Options o;
    if (manifest.empty() || !ReadOptions(TexturePacks::ReadFile(OptionsFile(local)), manifest, o)) return false;
    if (!o.homeScreen || manifest == LitePack::Manifest(LitePack::ContentVersion(o))) return false;
    o.homeMark = TexturePacks::ReadFile(textures / (std::string(HomeLook::kMark) + ".png"));
    if (o.homeMark.empty()) o.homeMark = TexturePacks::ReadFile(textures / "greenCorner.png");             // test383 to test387
    if (o.homeMark.empty()) o.homeMark = TexturePacks::ReadFile(textures / "originx_home" / "mark.png");   // up to test382
    if (o.homeMark.empty()) return false;
    if (!o.homeSkyId.empty())
        for (size_t i = 0; i < o.homeSky.size(); ++i)
            if ((o.homeSky[i] = TexturePacks::ReadFile(textures / ("panorama_" + std::to_string(i) + ".png"))).empty()) return false;
    return LitePack::Write(made, o) && Remember(local, o);
}

struct Result {
    bool wanted = false, placed = false, renewed = false;
    std::string error;
    Held held;
};

// roots: the data folders to look in (TexturePacks::CandidateRootsFromEnvironment). pid: the game, when it reads a list of its
// own (GameList.h; alive: whether a process runs); 0 = the list all clients share.
inline Result Place(const fs::path& local, const std::vector<fs::path>& roots, uint32_t pid = 0, const std::function<bool(uint32_t)>& alive = {})
{
    Result r;
    std::error_code ec;
    const fs::path made = MadePack(local);
    if (!Wanted(local)) return r;
    r.wanted = true;
    r.renewed = Renew(local);
    TexturePacks::Pack ref;
    if (!TexturePacks::ParseManifest(TexturePacks::ReadFile(made / "manifest.json"), ref) || ref.uuid != LitePack::kPackUuid) { r.error = "the made pack has no manifest"; return r; }
    // Only the folder the game itself named the last time: guessing here could change another account's packs.
    const auto game = MyClientGameFolder::Read(MyClientGameFolder::NoteFile(local));
    if (game.root.empty()) { r.error = "the game's data folder is not known yet"; return r; }
    TexturePacks::State state = TexturePacks::Scan(roots, game);
    if (!state.found || !MyClientGameFolder::Same(state.root, game.root)) { r.error = "the game's data folder was not found"; return r; }
    if (pid && (!GameList::Begin(state.globalFile, pid, alive) || !GameList::Use(state, pid))) { r.error = "could not make the game's own pack list"; return r; }
    const bool marks = MarksPack::Requested(local);   // as the HUD left it
    for (const auto& root : TexturePacks::PackRoots(state)) {
        const fs::path copy = root / "resource_packs" / "OriginX_Lite";
        fs::remove_all(copy, ec);
        fs::create_directories(copy, ec);
        fs::copy(made, copy, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) { r.error = "could not copy the pack: " + ec.message(); return r; }
        if (marks && !MarksPack::WriteFolder(root / "resource_packs" / "OriginX_Marks")) { r.error = "could not write the marks"; return r; }
    }
    std::vector<TexturePacks::Entry> stack;
    for (const auto& entry : state.stack) if (entry.uuid != LitePack::kPackUuid) stack.push_back(entry);
    r.placed = TexturePacks::WriteStack(state, MarksPack::WithEntry(stack, marks), r.error, &ref);
    if (!r.placed) return r;
    r.held = {state.globalFile, TexturePacks::ReadFile(state.globalFile), TexturePacks::ReadFile(made / "manifest.json"), {LitePack::kPackUuid}};
    if (marks) r.held.uuids.push_back(MarksPack::Uuid);
    return r;
}

}  // namespace EarlyPack
