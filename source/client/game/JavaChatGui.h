#pragma once

#include "ClientInstance.h"
#include "Inventory.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>

class ClientInstance;
class GuiData;
class LocalPlayer;

namespace MyClientGame::JavaChatGui {

#define MYCLIENT_GUI_LAYOUT(name, ...) inline constexpr std::size_t name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_GUI_LAYOUT

// The game owns GuiData. This return value only keeps its lifetime control
// block alive while reading the history, as the SDK's borrowed handle did.
struct GuiHandle {
    std::shared_ptr<void> control;
    GuiData* data;
};

inline GuiHandle Gui(ClientInstance& client)
{
    return ClientLayout::Call<GuiHandle>(client, ClientLayout::GuiData);
}

inline std::string TopScreen(const ClientInstance& client)
{
    return ClientLayout::Call<std::string>(client, ClientLayout::TopScreenName);
}

inline bool HasLocalPlayer(const ClientInstance& client)
{
    return ClientLayout::Call<LocalPlayer*>(client, ClientLayout::LocalPlayer) != nullptr;
}

class History {
    // MSVC release vector stores its begin, end and capacity pointers inline.
    // Copy the used pointers as bytes to avoid using vector methods of a
    // different element type than the game instantiated.
    struct Bounds { const unsigned char* begin; const unsigned char* end; };
    Bounds bounds{};

    static constexpr std::size_t stride = MessageSize[ClientLayout::VersionIndex];

public:
    explicit History(const GuiData& gui)
    {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&gui);
        std::memcpy(&bounds, bytes + Messages[ClientLayout::VersionIndex], sizeof(bounds));
    }

    std::size_t size() const
    {
        if (!bounds.begin || !bounds.end) return 0;
        const auto begin = reinterpret_cast<std::uintptr_t>(bounds.begin);
        const auto end = reinterpret_cast<std::uintptr_t>(bounds.end);
        return end >= begin && (end - begin) % stride == 0 ? (end - begin) / stride : 0;
    }

    const std::string& operator[](std::size_t index) const
    {
        const auto* message = bounds.begin + index * stride;
        const auto& filtered = *reinterpret_cast<const std::optional<std::string>*>(
            message + FilteredFullString[ClientLayout::VersionIndex]);
        return filtered ? *filtered : *reinterpret_cast<const std::string*>(
            message + FullString[ClientLayout::VersionIndex]);
    }
};

// GuiData's on-screen texts: the title message (title, subtitle, action bar), the tip and the popup.
struct ScreenTexts {
    const std::string* title;
    const std::string* subtitle;
    const std::string* actionBar;
    const std::string* tip;
    const std::string* popup;
};
inline ScreenTexts Texts(const GuiData& gui)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(&gui);
    const auto* message = bytes + TitleMessageField[ClientLayout::VersionIndex];
    const auto text = [](const unsigned char* at) { return reinterpret_cast<const std::string*>(at); };
    return {text(message + TitleText[ClientLayout::VersionIndex]), text(message + SubtitleText[ClientLayout::VersionIndex]),
            text(message + ActionBarText[ClientLayout::VersionIndex]), text(bytes + TipText[ClientLayout::VersionIndex]),
            text(bytes + PopupText[ClientLayout::VersionIndex])};
}

}

namespace MyClientGame {
// The game's GUI scale (screen pixels per GUI pixel) x100; 0 when it cannot be read or is out of range.
inline std::uint32_t GuiScale100(ClientInstance& client)
{
    const auto gui = JavaChatGui::Gui(client);
    const float scale = gui.data ? InventoryLayout::Scale(*gui.data) : 0.0f;
    return scale >= 1.0f && scale <= 10.0f ? static_cast<std::uint32_t>(scale * 100.0f + 0.5f) : 0;
}
}
