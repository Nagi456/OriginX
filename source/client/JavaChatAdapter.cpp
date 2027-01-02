#include "JavaChatAdapter.h"
#include "../JavaChatChannel.h"
#include "game/JavaChatGui.h"
#include "Log.h"
#include <atomic>
#include <cstring>
#include <vector>

namespace {
MyClientJavaChat::Channel chat;
std::atomic<bool> active{false}, jsonHidden{false};
// Retain this entry in the signature dump for comparisons with older builds.
// The JSON profile path does not install the old ScreenView render hook.
[[maybe_unused]] constexpr const char* RenderSymbol = "?render@ScreenView@@QEAAXAEAVUIRenderContext@@@Z";

void Publish(ClientInstance& client, bool ready) {
    MyClientJavaChat::Snapshot snapshot{};
    snapshot.at = GetTickCount64();
    snapshot.ready = ready ? 1 : 0;
    if (ready) {
        const auto gui = MyClientGame::JavaChatGui::Gui(client);
        if (gui.data) {
            const MyClientGame::JavaChatGui::History messages(*gui.data);
            // test406 (temporary): once per start, whether the game's own list of messages could be read.
            static bool noted = false;
            if (!noted && messages.size()) {
                noted = true;
                MyClientLog::Get().info("JAVA Chat (test406): the game's message list is read ({} messages)", messages.size());
            }
            const size_t end = messages.size(), begin = end > 128 ? end - 128 : 0;
            std::vector<std::string> lines;
            for (size_t i = end; i > begin && lines.size() < MyClientJavaChat::MaxLines;) {
                --i;
                // Use the native post-filter, localized full message, never raw TextPacket data.
                const auto& text = messages[i];
                if (!text.empty()) lines.push_back(MyClientJavaChat::BoundedUtf8(text));
            }
            for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
                const auto& line = *it;
                std::memcpy(snapshot.lines[snapshot.count++], line.data(), line.size());
            }
        }
    }
    chat.Publish(GetCurrentProcessId(), snapshot);
}
} // namespace

namespace MyClientJavaChat {
bool Enable() {
    // JSON profile owns native visibility. Do not install ScreenView::render or resolve markDirty.
    if (!chat.IsOpen() && !chat.Open(GetCurrentProcessId(), true)) return false;
    jsonHidden.store(false);
    active.store(true);
    MyClientLog::Get().info("JAVA Chat: JSON profile mode enabled; waiting for resource reload completion");
    return true;
}
void JsonProfileApplied(bool hidden) {
    jsonHidden.store(hidden);
    MyClientLog::Get().info("JAVA Chat: resource reload completed; applied JSON hidden={}", hidden);
}
void Tick(ClientInstance& client) {
    if (!active.load()) return;
    const auto screen = MyClientGame::JavaChatGui::TopScreen(client);
    const bool ready = jsonHidden.load() && chat.ConsumerAlive(GetCurrentProcessId()) && MyClientGame::JavaChatGui::HasLocalPlayer(client) &&
        (screen == "hud_screen" || screen.find("chat_screen") != std::string::npos);
    try { Publish(client, ready); } catch (...) { try { Publish(client, false); } catch (...) {} }
}
void Disable() {
    // Do not close the mapping concurrently with Tick.
    active.store(false);
}
} // namespace MyClientJavaChat
