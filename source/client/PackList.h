#pragma once
// The game this DLL is in reads a list of global packs of its own (GameList.h). Everything the game does with that list starts
// with asking for its place: one function with the same five callers in all six versions (2026-12-28).
#include <cstdint>
#include <filesystem>
#include <string>

namespace MyClientPackList {
bool Install();                    // at load, before the game reads its packs. false = it uses the list all clients share
bool Installed();
void Make();                       // for a game that runs already: the own list now, not when the game asks next
std::string Players();             // the list all clients share, as the game names it (UTF-8); empty = not known
std::filesystem::path InUse();     // the file the game reads
bool HasOwn();
void Follow();                     // what the player chose in the game goes to their list too; once a second
bool ProcessRuns(uint32_t pid);
} // namespace MyClientPackList
