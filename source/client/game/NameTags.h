#pragma once
// The name tags LevelRendererPlayer::extractNameTags builds (NameTagRenderObjectCollection), read and edited in place
// without the SDK's headers (unit 4d-1 of leaving LeviLamina). Nothing here adds, removes or frees a tag.
// tests/layout_check_name_tags.h checks every size and offset against the pinned SDK of each version.
#include "ClientInstance.h"

#include <cstddef>
#include <memory>
#include <string>
#include <variant>
#include <vector>

struct NameTagRenderObjectCollection;

namespace MyClientGame::NameTags {
#define MYCLIENT_NAMETAG_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_NAMETAG_LAYOUT

constexpr std::size_t kVersion = ClientLayout::VersionIndex;

// NameTagRenderObject: an entry of the list, read by offset.
struct Tag {
    alignas(8) std::byte raw[TagSize[kVersion]];
    template <class T>
    T& At(const unsigned (&offsets)[5]) { return *reinterpret_cast<T*>(raw + offsets[kVersion]); }
};
struct Color {   // mce::Color
    float r, g, b, a;
};
struct Position {   // glm::vec3
    float x, y, z;
};
// The game's LinearAllocator<T>: one shared_ptr to its arena. The list is only read and edited in place here, so the
// vector never asks it for memory (allocate has no body).
template <class T>
struct ArenaAllocator {
    using value_type = T;
    std::shared_ptr<void> data;
    ArenaAllocator() = default;
    template <class U>
    ArenaAllocator(const ArenaAllocator<U>& other) : data(other.data) {}
    T* allocate(std::size_t);
    void deallocate(T*, std::size_t) {}
    template <class U>
    bool operator==(const ArenaAllocator<U>& other) const { return data == other.data; }
};
using TagList = std::vector<Tag, ArenaAllocator<Tag>>;
// mCustomNameplaceMeshOrBackgroundSize: std::variant<std::shared_ptr<mce::Mesh>, int>
using MeshOrSize = std::variant<std::shared_ptr<void>, int>;

// NameTagRenderObjectCollection::mNameTags
inline TagList& TagsOf(NameTagRenderObjectCollection& collection)
{
    return *reinterpret_cast<TagList*>(reinterpret_cast<std::byte*>(&collection) + CollectionTags[kVersion]);
}
inline std::string& Text(Tag& tag) { return tag.At<std::string>(TagText); }
inline float& Scale(Tag& tag) { return tag.At<float>(TagScale); }
inline Color& TagColor(Tag& tag) { return tag.At<Color>(TagBackColor); }
inline Color& TextColor(Tag& tag) { return tag.At<Color>(TagTextColor); }
inline float LineHeight(Tag& tag) { return tag.At<float>(TagLineHeight); }
inline MeshOrSize& MeshOrBackgroundSize(Tag& tag) { return tag.At<MeshOrSize>(TagMeshOrSize); }
inline const Position& PositionOf(Tag& tag) { return tag.At<Position>(TagPosition); }

}  // namespace MyClientGame::NameTags
