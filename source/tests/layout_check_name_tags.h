#pragma once
// Unit 4d-1 of leaving LeviLamina: client/game/NameTags.h against the pinned SDK of this version.
#include "../client/game/NameTags.h"

#include "mc/deps/minecraft_renderer/objects/NameTagRenderObject.h"
#include "mc/deps/minecraft_renderer/objects/NameTagRenderObjectCollection.h"

#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace NameTagsCheck {
namespace Own = MyClientGame::NameTags;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;
using Tag = NameTagRenderObject;
template <class Own, class Game>
constexpr bool Same = sizeof(Own) == sizeof(Game) && alignof(Own) == alignof(Game);

static_assert(Same<Own::Tag, Tag> && Own::TagSize[build] == sizeof(Tag));
static_assert(offsetof(NameTagRenderObjectCollection, mNameTags) == Own::CollectionTags[build]);
static_assert(std::is_same_v<std::remove_cvref_t<decltype(*std::declval<NameTagRenderObjectCollection&>().mNameTags)>,
                             std::vector<Tag, LinearAllocator<Tag>>>);
static_assert(Same<Own::TagList, std::vector<Tag, LinearAllocator<Tag>>>);
static_assert(Same<Own::ArenaAllocator<Own::Tag>, LinearAllocator<Tag>> && sizeof(LinearAllocator<Tag>) == sizeof(std::shared_ptr<void>));
static_assert(offsetof(Tag, mNameTag) == Own::TagText[build] && sizeof(Tag::mNameTag) == sizeof(std::string));
static_assert(offsetof(Tag, mTagColor) == Own::TagBackColor[build] && sizeof(Tag::mTagColor) == sizeof(Own::Color));
static_assert(offsetof(Tag, mTextColor) == Own::TagTextColor[build] && sizeof(Tag::mTextColor) == sizeof(Own::Color));
static_assert(offsetof(mce::Color, a) == offsetof(Own::Color, a) && sizeof(mce::Color) == sizeof(Own::Color));
static_assert(offsetof(Tag, mPos) == Own::TagPosition[build] && sizeof(Tag::mPos) == sizeof(Own::Position));
static_assert(offsetof(glm::vec3, x) == offsetof(Own::Position, x) && offsetof(glm::vec3, z) == offsetof(Own::Position, z));
static_assert(offsetof(Tag, mScale) == Own::TagScale[build] && sizeof(Tag::mScale) == sizeof(float));
static_assert(offsetof(Tag, mLineHeight) == Own::TagLineHeight[build] && sizeof(Tag::mLineHeight) == sizeof(float));
static_assert(offsetof(Tag, mCustomNameplaceMeshOrBackgroundSize) == Own::TagMeshOrSize[build]);
using GameMeshOrSize = std::variant<std::shared_ptr<mce::Mesh>, int>;
static_assert(std::is_same_v<std::remove_cvref_t<decltype(*std::declval<Tag&>().mCustomNameplaceMeshOrBackgroundSize)>, GameMeshOrSize>);
static_assert(Same<Own::MeshOrSize, GameMeshOrSize>);
}  // namespace NameTagsCheck
#pragma clang diagnostic pop
