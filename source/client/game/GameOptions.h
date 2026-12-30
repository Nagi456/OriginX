#pragma once

#include "ClientInstance.h"
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class IOptionRegistry;
class Option;
class IntOption;
class I18n;

namespace MyClientGame::GameOptions {
#define MYCLIENT_OPTION_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_OPTION_LAYOUT

inline int ViewDistance(const IOptionRegistry& options)
{
    return ClientLayout::Call<int>(options, ViewDistanceSlot);
}

inline std::string Language(const IOptionRegistry& options)
{
    return ClientLayout::Call<std::string>(options, LanguageSlot);
}

inline void SetLanguage(IOptionRegistry& options, const std::string& value)
{
    ClientLayout::Call<void, const std::string&>(options, SetLanguageSlot, value);
}

// The language of the game's texts. The option alone changes only what asks for it (the letters of the item counts): the
// game's own settings screen chooses the language here first, then writes the option (26.51.1: 0x4259130).
inline void ChooseLanguage(I18n& texts, const std::string& code)
{
    ClientLayout::Call<void, const std::string&>(texts, ChooseLanguageSlot, code);
}

inline int Perspective(const IOptionRegistry& options)
{
    return ClientLayout::Call<int>(options, PerspectiveSlot);
}

inline void SetHideGui(IOptionRegistry& options, bool value)
{
    ClientLayout::Call<void, bool>(options, SetHideGuiSlot, value);
}

inline bool RenderClouds(const IOptionRegistry& options)
{
    return ClientLayout::Call<bool>(options, RenderCloudsSlot);
}

inline void SetRenderClouds(IOptionRegistry& options, bool value)
{
    ClientLayout::Call<void, bool>(options, SetRenderCloudsSlot, value);
}

// Unit 4d-3: one setting found by its number, and loading a line of options.txt (taken by value, as the game's).
// tests/layout_check_late.h checks the shapes and fields below against the pinned SDK; tools/build_client.py the slots.
inline std::optional<Option*> Find(IOptionRegistry& options, int id)
{
    return ClientLayout::Call<std::optional<Option*>, int>(options, FindSlot, id);
}
inline void LoadFromString(IOptionRegistry& options, std::string line)
{
    ClientLayout::Call<void, std::string>(options, LoadFromStringSlot, std::move(line));
}

template <class T>
T& OptionField(const void* object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<T*>(const_cast<std::byte*>(static_cast<const std::byte*>(object)) + offsets[ClientLayout::VersionIndex]);
}
// Option::mImpl (a std::unique_ptr<Option::Impl>), and the Impl's mSaveTag and mLock (a std::unique_ptr).
inline const void* ImplOf(const Option& option) { return OptionField<const void*>(&option, OptionImpl); }
inline const std::string& SaveTag(const void* impl) { return OptionField<std::string>(impl, ImplSaveTag); }
inline bool HasLock(const void* impl) { return OptionField<const void*>(impl, ImplLock) != nullptr; }
// Option::load(std::string const&) (virtual)
inline void Load(Option& option, const std::string& value) { ClientLayout::Call<void, const std::string&>(option, OptionLoadSlot, value); }

// BoolOption (an Option, at offset 0): mValue.
inline bool BoolValueOf(const Option& option) { return OptionField<bool>(&option, BoolValue); }

// InputModeBoolOption (an Option, at offset 0): one on/off value per input device. In options.txt each has its own line,
// the setting's tag with the device's name behind it.
enum class Device : unsigned { Mouse = 1, Touch = 2, GamePad = 3 };   // InputMode
inline std::optional<bool> BoolValueOf(const Option& option, Device device)
{
    const auto& values = OptionField<std::unordered_map<Device, bool>>(&option, InputModeValues);
    const auto found = values.find(device);
    return found == values.end() ? std::nullopt : std::optional<bool>(found->second);
}
inline void Load(Option& option, const std::string& tagAndDevice, const std::string& value)
{
    std::map<std::string, std::string> line{{tagAndDevice, value}};
    ClientLayout::Call<void, std::map<std::string, std::string>&>(option, OptionLoadMapSlot, line);
}

// IntOption (an Option, at offset 0): VALUE_MAX, VALUE_MIN, mValue, mClampToRange, mPossibleValues.
inline Option& AsOption(IntOption& option) { return reinterpret_cast<Option&>(option); }
inline int Max(const IntOption& option) { return OptionField<int>(&option, IntMax); }
inline int Min(const IntOption& option) { return OptionField<int>(&option, IntMin); }
inline int Value(const IntOption& option) { return OptionField<int>(&option, IntValue); }
inline bool ClampToRange(const IntOption& option) { return OptionField<bool>(&option, IntClamp); }
inline const std::vector<int>& Choices(const IntOption& option) { return OptionField<std::vector<int>>(&option, IntChoices); }
}
